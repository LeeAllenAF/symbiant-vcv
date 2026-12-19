#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

// The small parts Vagary is built from, as they are in the Wander of Junk Synth.
namespace vagary {

inline float clampTo(float x, float lowest, float highest) noexcept { return std::min(std::max(x, lowest), highest); }

// How much of the way to go per sample, to be near the goal after `seconds`.
inline float stepFor(double seconds, double sampleRate) noexcept
{
    return static_cast<float>(1.0 - std::exp(-1.0 / (seconds * sampleRate)));
}

// Leaves anything up to +-knee untouched, then bends smoothly towards +-ceiling.
inline float softLimit(float x, float knee, float ceiling) noexcept
{
    const float size = std::abs(x);
    if (size <= knee)
        return x;
    const float room = ceiling - knee;
    return std::copysign(knee + room * std::tanh((size - knee) / room), x);
}

// Quick random numbers. Each one made has a row of numbers of its own, so that two copies of
// the effect do not do the same thing at the same time.
class Random
{
public:
    Random() noexcept
    {
        state_ = (made().fetch_add(1, std::memory_order_relaxed) + 1) * 0x9E3779B9u | 1u;
        for (int i = 0; i < 8; ++i)
            next();
    }

    float next() noexcept // 0 to just below 1
    {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return static_cast<float>(state_ >> 8) * (1.0f / 16777216.0f);
    }
    float bothWays() noexcept { return 2.0f * next() - 1.0f; } // -1 to just below 1

private:
    static std::atomic<std::uint32_t>& made() noexcept
    {
        static std::atomic<std::uint32_t> count { 0 };
        return count;
    }
    std::uint32_t state_;
};

// How loud the sound is: up at once, down at its own pace.
class LevelFollower
{
public:
    void prepare(double sampleRate) noexcept
    {
        rise_ = stepFor(0.003f, sampleRate);
        fall_ = stepFor(0.2f, sampleRate);
        reset();
    }
    void reset() noexcept { level_ = 0.0f; }

    void process(float left, float right) noexcept
    {
        const float peak = std::max(std::abs(left), std::abs(right));
        level_ += (peak > level_ ? rise_ : fall_) * (peak - level_);
    }

    // 0 is as good as silent, 1 is a chord played hard. Even steps in dB, as the ear has it.
    float loudness() const noexcept
    {
        const float quietDb = -50.0f, loudDb = -8.0f;
        return clampTo((20.0f * std::log10(level_ + 1.0e-6f) - quietDb) / (loudDb - quietDb), 0.0f, 1.0f);
    }

private:
    float rise_ = 1.0f, fall_ = 1.0f, level_ = 0.0f;
};

// A low-pass of 12 dB without resonance, that stays stable however fast its cutoff moves.
class LowPass
{
public:
    void setSampleRate(double sampleRate) noexcept { sampleRate_ = sampleRate; }
    void reset() noexcept { s1_ = s2_ = 0.0f; }

    // Moves to the new cutoff over `rampSamples` (0 = at once).
    void set(float cutoffHz, int rampSamples) noexcept
    {
        const double hz = std::min(std::max(static_cast<double>(cutoffHz), 10.0), 0.49 * sampleRate_);
        goal_ = static_cast<float>(std::tan(3.14159265358979323846 * hz / sampleRate_));
        rampLeft_ = goal_ == g_ ? 0 : rampSamples;
        if (rampLeft_ > 0)
            step_ = (goal_ - g_) / static_cast<float>(rampLeft_);
        else
            tune(goal_);
    }

    float process(float x) noexcept
    {
        if (rampLeft_ > 0)
            tune(--rampLeft_ == 0 ? goal_ : g_ + step_);
        const float v3 = x - s2_;
        const float band = a1_ * (s1_ + g_ * v3);
        const float low = s2_ + g_ * band;
        s1_ = softLimit(2.0f * band - s1_, 2.0f, 4.0f);
        s2_ = softLimit(2.0f * low - s2_, 2.0f, 4.0f);
        return low;
    }

private:
    void tune(float g) noexcept
    {
        const float flat = 1.41421f; // damping without a bump at the cutoff
        g_ = g;
        a1_ = 1.0f / (1.0f + g * (g + flat));
    }

    double sampleRate_ = 48000.0;
    float s1_ = 0.0f, s2_ = 0.0f;
    float g_ = 0.1f, a1_ = 1.0f, goal_ = 0.1f, step_ = 0.0f;
    int rampLeft_ = 0;
};

// Glides to its target, so that a turned knob makes no click.
class Smoothed
{
public:
    void prepare(double sampleRate) noexcept { step_ = stepFor(0.02, sampleRate); }
    void setTarget(float target) noexcept { target_ = target; }
    void snap() noexcept { value_ = target_; }
    float next() noexcept { return value_ += step_ * (target_ - value_); }

private:
    float value_ = 0.0f, target_ = 0.0f, step_ = 1.0f;
};

} // namespace vagary

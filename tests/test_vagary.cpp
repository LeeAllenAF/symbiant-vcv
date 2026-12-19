// What Vagary promises, checked without Rack: see "Testing" in the README.
// Built with ORIGINAL, it also checks that it sounds like the Wander of Junk Synth, sample for sample.
#include "../src/dsp/vagary.h"

#ifdef ORIGINAL
#include "dsp/wander.h"
#endif

#include <chrono>
#include <cstdio>
#include <vector>

using vagary::Vagary;

namespace {

int failures = 0;

void check(bool isRight, const char* what, double found = 0.0)
{
    std::printf("%s  %s (%g)\n", isRight ? "ok  " : "FAIL", what, found);
    failures += isRight ? 0 : 1;
}

const double kPi = 3.14159265358979323846;

float tone(double hz, int i, float level, double rate) { return level * static_cast<float>(std::sin(2.0 * kPi * hz * i / rate)); }

Vagary::Settings make(float rate, float depth, float smooth, float touch, float bloom, float width, float mix = 1.0f, float level = 0.0f)
{
    Vagary::Settings s;
    s.rateHz = rate;
    s.depth = depth;
    s.smooth = smooth;
    s.touch = touch;
    s.bloom = bloom;
    s.width = width;
    s.mix = mix;
    s.levelDb = level;
    return s;
}

struct Sound
{
    std::vector<float> left, right;
};

Sound through(const Vagary::Settings& settings, int samples, double hz, float level, double rate = 48000.0)
{
    Vagary w;
    w.set(settings);
    w.prepare(rate);
    Sound out;
    for (int i = 0; i < samples; ++i)
    {
        float l = tone(hz, i, level, rate), r = l;
        w.process(l, r);
        if (!std::isfinite(l) || !std::isfinite(r))
            check(false, "every sample is a number");
        out.left.push_back(l);
        out.right.push_back(r);
    }
    return out;
}

// The pitch from one rise through zero to the next, as a share of `hz`.
std::vector<double> pitches(const std::vector<float>& x, double hz, double rate)
{
    std::vector<double> all;
    double last = -1.0;
    for (int i = static_cast<int>(rate / 5); i < static_cast<int>(x.size()); ++i)
    {
        const double a = x[i - 1], b = x[i];
        if (a < 0.0 && b >= 0.0)
        {
            const double at = i - 1 + a / (a - b);
            if (last >= 0.0)
                all.push_back(rate / (at - last) / hz);
            last = at;
        }
    }
    return all;
}

double spreadOf(const std::vector<double>& x)
{
    double mean = 0.0, sum = 0.0;
    for (const double v : x)
        mean += v / x.size();
    for (const double v : x)
        sum += (v - mean) * (v - mean);
    return std::sqrt(sum / x.size());
}

double rms(const std::vector<float>& x, int from)
{
    double sum = 0.0;
    for (std::size_t i = from; i < x.size(); ++i)
        sum += static_cast<double>(x[i]) * x[i];
    return std::sqrt(sum / (x.size() - from));
}

} // namespace

int main()
{
#ifdef ORIGINAL
    {
        // The first of each gets the same row of random numbers.
        Vagary port;
        junk::dsp::Wander original;
        port.prepare(48000.0);
        original.prepare(48000.0);
        const float settings[][6] = { { 1.5f, 0.4f, 0.4f, 0.0f, 0.35f, 0.6f }, { 12.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f },
                                      { 0.1f, 1.0f, 1.0f, -1.0f, 0.0f, 0.0f }, { 5.0f, 0.7f, 0.2f, -0.4f, 0.8f, 0.3f } };
        double furthest = 0.0, loudest = 0.0;
        for (const auto& s : settings)
        {
            port.set(make(s[0], s[1], s[2], s[3], s[4], s[5]));
            port.reset();
            original.set({ s[0], s[1], s[2], s[3], s[4], s[5] });
            original.reset();
            for (int i = 0; i < 480000; ++i)
            {
                const float level = std::exp(-static_cast<float>(i % 24000) / 5000.0f); // plucked twice a second
                float l = tone(220.0, i, level, 48000.0), r = tone(331.0, i, level, 48000.0), l2 = l, r2 = r;
                port.process(l, r);
                original.process(l2, r2);
                furthest = std::max(furthest, static_cast<double>(std::max(std::abs(l - l2), std::abs(r - r2))));
                loudest = std::max(loudest, static_cast<double>(std::abs(l2)));
            }
        }
        check(loudest > 0.5, "the original makes a sound", loudest);
        check(furthest < 1.0e-5, "the port sounds like the original: furthest apart", furthest);
    }
#endif

    for (const double rate : { 44100.0, 48000.0, 96000.0 })
        for (const float smooth : { 0.0f, 0.3f, 0.6f })
        {
            const auto out = through(make(4.0f, 1.0f, smooth, 0.0f, 0.0f, 1.0f), static_cast<int>(rate * 10), 440.0, 0.5f, rate);
            const auto left = pitches(out.left, 440.0, rate);
            double highest = 0.0, lowest = 9.0;
            for (const double p : left)
            {
                highest = std::max(highest, p);
                lowest = std::min(lowest, p);
            }
            check(highest < 1.065 && lowest > 0.935, "strays by a semitone at most", highest);
            check(spreadOf(left) > 0.003, "and does stray", spreadOf(left));
        }

    const auto strays = [](float touch, float level) {
        const auto out = through(make(4.0f, 0.8f, 0.3f, touch, 0.0f, 0.0f), 288000, 440.0, level);
        check(out.left == out.right, "without width both sides are the same");
        return spreadOf(pitches(out.left, 440.0, 48000.0));
    };
    check(strays(1.0f, 0.5f) > 3.0 * strays(1.0f, 0.004f), "touch up: strays when loud");
    check(strays(-1.0f, 0.004f) > 3.0 * strays(-1.0f, 0.5f), "touch down: strays when quiet");

    const auto brightness = [](float bloom, float level) {
        return rms(through(make(1.0f, 0.0f, 0.3f, 0.0f, bloom, 0.0f), 48000, 3000.0, level).left, 24000) / (level * std::sqrt(0.5));
    };
    check(brightness(0.0f, 0.01f) > 0.9, "no bloom: quiet notes stay bright", brightness(0.0f, 0.01f));
    check(brightness(1.0f, 0.5f) > 0.7, "bloom: loud notes are bright", brightness(1.0f, 0.5f));
    check(brightness(1.0f, 0.01f) < 0.1, "bloom: quiet notes close", brightness(1.0f, 0.01f));

    {
        const auto out = through(make(12.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f), 48000, 440.0, 0.5f);
        double apart = 0.0;
        for (int i = 0; i < 48000; ++i)
            apart = std::max(apart, static_cast<double>(std::abs(out.left[i] - tone(440.0, i, 0.5f, 48000.0))));
        check(apart < 1.0e-6, "no mix: the plain sound, untouched", apart);
        const double loud = rms(through(make(1.0f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f, 0.0f, -20.0f), 48000, 440.0, 0.5f).left, 0) / (0.5 * std::sqrt(0.5));
        check(std::abs(loud - 0.1) < 0.001, "level: -20 dB is a tenth", loud);
    }

    {
        Vagary w[16];
        for (auto& one : w)
            one.prepare(48000.0);
        const auto began = std::chrono::steady_clock::now();
        float sum = 0.0f;
        for (int i = 0; i < 48000 * 4; ++i)
            for (auto& one : w)
            {
                if (i % Vagary::kLookEvery == 0)
                    one.set(make(1.5f, 0.4f, 0.4f + 0.1f * static_cast<float>(i % 32 == 0), 0.0f, 0.35f, 0.6f, 0.6f));
                float l = 0.1f * static_cast<float>(i % 100) / 100.0f, r = l;
                one.process(l, r);
                sum += l;
            }
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        check(took < 4.0 && std::isfinite(sum), "sixteen voices, every setting moving: percent of one core", 100.0 * took / 4.0);
    }

    std::printf(failures == 0 ? "\nAll is well.\n" : "\n%d failed.\n", failures);
    return failures == 0 ? 0 : 1;
}

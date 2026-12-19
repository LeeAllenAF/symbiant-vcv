#pragma once

#include "delay_line.h"
#include "parts.h"

#include <array>

namespace vagary {

// A pitch that never sits quite still. A short delay strays to places picked at random, after
// waits of random length, so unlike a chorus it never comes round again. How hard the notes are
// played decides how far it strays and how bright it sounds.
//
// Full scale is +-1, for both sides.
class Vagary
{
public:
    struct Settings
    {
        float rateHz = 1.5f;  // new places per second, on average
        float depth = 0.4f;   // 0..1; at most about a semitone, however the rest is set
        float smooth = 0.4f;  // 0 jumps to the next place, 1 drifts there so slowly that only the plain sound beside it shows it
        float touch = 0.0f;   // 1: strays when played loud; -1: steady when loud, and strays as the notes fade
        float bloom = 0.35f;  // how much the sound closes as the notes fade
        float width = 0.6f;   // 0: both sides stray together, 1: each on its own
        float mix = 0.6f;     // 0: only the plain sound, 1: only the strayed one
        float levelDb = 0.0f;
    };

    void prepare(double sampleRate); // allocates
    void reset() noexcept;
    void set(const Settings&) noexcept; // cheap enough for every look
    void process(float& left, float& right) noexcept;

    static const int kLookEvery = 16; // samples between two looks at where to go: no use in setting it more often

private:
    struct Side
    {
        DelayLine line;
        LowPass filter;
        float place = 0.0f;                // where it was sent, -1..1
        float waited = 0.0f, wait = 0.0f;  // in average waits
        float goal = 0.0f;                 // samples from the centre
        float first = 0.0f, second = 0.0f; // on its way there, without a corner, so the pitch does not jump
    };
    void look() noexcept; // now and then: where to go, and how bright

    double sampleRate_ = 48000.0;
    Settings settings_;
    Random random_;
    LevelFollower level_;
    std::array<Side, 2> sides_;
    Smoothed plain_, strayed_, out_;
    float glide_ = 0.001f, secondsToGetThere_ = 0.0f;
    float gain_ = 1.0f, gainGoal_ = 1.0f;
    int untilLook_ = 0;
    bool isFresh_ = true;
};

} // namespace vagary

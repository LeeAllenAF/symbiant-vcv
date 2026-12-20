// What EL13 hears, checked against sounds whose numbers are known. Without Rack: sh tests/run.sh
#include "../src/el13/Ears.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <thread>

using namespace el13;

namespace {

int failures = 0;

void check(bool isRight, const char* what, double a = 0.0, double b = 0.0)
{
    std::printf("%s  %s (%g, %g)\n", isRight ? "ok  " : "FAIL", what, a, b);
    failures += isRight ? 0 : 1;
}

bool near(double a, double b, double by) { return std::abs(a - b) <= by; }

Sound make(double seconds, const std::function<float(double)>& left, const std::function<float(double)>& right, double rate = 48000.0)
{
    Sound s;
    s.sampleRate = rate;
    for (int i = 0; i < seconds * rate; ++i)
    {
        s.left.push_back(left(i / rate));
        s.right.push_back(right(i / rate));
    }
    return s;
}

std::function<float(double)> sine(double hz, double db, double phase = 0.0)
{
    const double a = std::pow(10.0, db / 20.0);
    return [=](double t) { return static_cast<float>(a * std::sin(6.283185307179586 * hz * t + phase)); };
}

bool mentions(const Heard& h, const std::string& word)
{
    for (const auto& s : standsOut(h))
        if (s.find(word) != std::string::npos)
            return true;
    return false;
}

} // namespace

int main()
{
    const auto quiet = [](double) { return 0.0f; };

    // EBU Tech 3341: a stereo sine of 1 kHz with peaks at -23 dB is -23 LUFS, and -33 is -33, at every sample rate.
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
        for (const double db : { -23.0, -33.0 })
        {
            const Heard h = measure(make(20, sine(1000, db), sine(1000, db), rate));
            check(near(h.loudness, db, 0.1), "a known loudness", h.loudness, rate);
        }
    { // And its gate: the quiet parts around a loud one do not count.
        const auto f = [&](double t) { return (t < 10 || t > 70 ? sine(1000, -36) : sine(1000, -23))(t); };
        const Heard h = measure(make(80, f, f));
        check(near(h.loudness, -23.0, 0.1), "the gate leaves out what is far quieter", h.loudness);
        check(h.loudestAgo > 10.0 && h.loudestAgo < 70.0 && near(h.overTime.front(), -36.0, 0.3), "and it knows when it was loud", h.loudestAgo, h.overTime.front());
    }
    { // Between two samples a sine can be 3 dB higher than at them.
        const Heard h = measure(make(1, sine(12000, -6, 0.785398), sine(12000, -6, 0.785398)));
        check(near(h.peak[0], -9.0, 0.1) && near(h.truePeak, -6.0, 0.4), "the true peak lies between the samples", h.peak[0], h.truePeak);
    }
    {
        const Heard h = measure(make(2, [](double t) { return 0.2f + sine(220, -20)(t); }, sine(220, -20)));
        check(near(h.steadyVolts[0], 2.0, 0.01) && near(h.steadyVolts[1], 0.0, 0.01) && mentions(h, "constant voltage"), "a constant voltage is found", h.steadyVolts[0], h.steadyVolts[1]);
        check(near(h.rms[0], h.rms[1], 0.01), "and does not count as loudness", h.rms[0], h.rms[1]);
    }
    {
        const Heard same = measure(make(2, sine(100, -20), sine(100, -20))), against = measure(make(2, sine(100, -20), sine(100, -20, 3.14159265)));
        check(near(same.correlation, 1, 0.001) && near(same.monoLoss, 0, 0.01), "the same on both sides", same.correlation, same.monoLoss);
        check(near(against.correlation, -1, 0.001) && against.monoLoss > 40 && mentions(against, "in mono") && mentions(against, "lows"), "each against the other", against.correlation, against.monoLoss);
        const Heard left = measure(make(2, sine(500, -20), sine(500, -30)));
        check(mentions(left, "left side is 10.0 dB louder"), "one side louder", left.rms[0], left.rms[1]);
    }
    const double centres[kNumBands] = { 40, 100, 250, 600, 1600, 4000, 9000, 15000 };
    for (int b = 0; b < kNumBands; ++b)
    {
        const Heard h = measure(make(2, sine(centres[b], -20), sine(centres[b], -20)));
        check(h.share[b] > 0.98 && near(h.bands[b], -23.01, 0.2) && near(h.brightness, centres[b], 0.25 * centres[b] + 30), kBands[b].name, h.share[b], h.bands[b]);
    }
    for (const double hz : { 43.65, 110.0, 261.63, 880.0 })
    {
        const auto tone = [hz](double t) { // with overtones, the first of them louder than the note itself
            return 0.5f * sine(hz, -20)(t) + sine(2 * hz, -20)(t) + 0.5f * sine(3 * hz, -20)(t);
        };
        const Heard h = measure(make(2, tone, tone));
        check(std::abs(1200 * std::log2(h.pitch / hz)) < 8 && h.pitchShare > 0.9, "the pitch, also under louder overtones", h.pitch, hz);
    }
    {
        unsigned seed = 1;
        const auto noise = [&seed](double) {
            seed = seed * 1664525u + 1013904223u;
            return 0.1f * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
        };
        const Heard h = measure(make(2, noise, noise));
        check(h.pitch == 0.0, "noise has no pitch", h.pitch, h.pitchShare);
        check(near(h.correlation, 0, 0.05) && near(h.monoLoss, 3.0, 0.2), "and two noises have nothing to do with each other", h.correlation, h.monoLoss);
    }
    check(noteName(440) == "A4" && noteName(43.65) == "F1" && noteName(261.63) == "C4" && noteName(445) == "A4 +20 cents", "notes have their names");
    {
        const Heard h = measure(make(1, sine(100, 3), sine(100, 3)));
        check(h.clipped > 100 && mentions(h, "clips"), "clipping is noticed", h.clipped);
        check(measure(make(1, quiet, quiet)).isSilent && measure(Sound()).isSilent && mentions(measure(make(1, quiet, quiet)), "nothing is heard"), "silence, and nothing at all");
        const Heard shortest = measure(make(0.05, sine(1000, -20), sine(1000, -20)));
        check(near(shortest.loudness, -20, 1.5), "a twentieth of a second is enough for a number", shortest.loudness);
    }
    {
        Memory m;
        check(m.recall(1, 0).left.empty(), "before it is prepared it remembers nothing");
        m.hear(1, 1); // and takes no harm
        m.prepare(1000.0);
        for (int i = 0; i < 70000; ++i)
            m.hear(static_cast<float>(i), static_cast<float>(-i));
        const Sound s = m.recall(2, 3);
        check(s.left.size() == 2000 && s.left.front() == 65000.0f && s.left.back() == 66999.0f && s.right.back() == -66999.0f, "it recalls a stretch that has passed", s.left.front(), s.left.back());
        const Sound all = m.recall(100, 0);
        check(all.left.front() == 10500.0f && all.left.back() == 69999.0f && near(m.remembered(), 60, 0.01) && near(m.clock(), 70, 0.01), "at most the last minute", all.left.front(), all.left.back());
        check(m.recall(5, 100).left.empty(), "nothing from before that");

        std::atomic<bool> isEnding { false }; // recalling while it hears
        std::thread audio([&] {
            for (int i = 70000; !isEnding; ++i)
                m.hear(static_cast<float>(i), 0.0f);
        });
        for (int i = 0; i < 20; ++i)
            m.recall(1, 1);
        isEnding = true;
        audio.join();
        check(true, "recalling while it hears does no harm");
    }
    {
        const Sound minute = make(59, sine(220, -20), sine(221, -20));
        const auto began = std::chrono::steady_clock::now();
        measure(minute);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        check(took < 3.0, "a whole minute is measured in seconds", took);
    }
    std::printf(failures == 0 ? "\nThe ears are well.\n" : "\n%d failed.\n", failures);
    return failures == 0 ? 0 : 1;
}

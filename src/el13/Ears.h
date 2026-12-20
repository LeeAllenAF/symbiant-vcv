#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace el13 {

// Two sides of sound, where 1 is 10 V: what an audio interface takes as full scale.
struct Sound
{
    std::vector<float> left, right;
    double sampleRate = 48000.0;
    double seconds() const { return static_cast<double>(left.size()) / sampleRate; }
};

// Keeps the last minute of what it hears, in memory only.
class Memory
{
public:
    static const int kSeconds = 60;

    // Allocates, and forgets: only while no sound is made.
    void prepare(double sampleRate);

    // From the audio thread: no waiting, no memory. The only one that writes.
    void hear(float left, float right) noexcept
    {
        Tape* tape = playing_;
        if (!tape)
            return;
        const std::uint64_t n = tape->heard.load(std::memory_order_relaxed);
        const std::size_t at = static_cast<std::size_t>(n % tape->left.size());
        tape->left[at] = left;
        tape->right[at] = right;
        tape->heard.store(n + 1, std::memory_order_release);
    }

    // From any other thread: the last `seconds`, up to `ago` seconds before now. Shorter when there is not that much.
    Sound recall(double seconds, double ago) const;
    double remembered() const; // seconds
    double clock() const;      // seconds of sound heard since it was prepared: Rack can run slower than the time of day

private:
    struct Tape
    {
        std::vector<float> left, right;
        std::atomic<std::uint64_t> heard { 0 };
        double sampleRate = 48000.0;
    };
    std::shared_ptr<Tape> tape() const;

    mutable std::mutex mutex_; // never taken by the audio thread
    std::shared_ptr<Tape> tape_;
    Tape* playing_ = nullptr;
};

struct Band
{
    const char* name;
    double from, to; // Hz
};
const int kNumBands = 8;
extern const Band kBands[kNumBands];

// What can be measured in a stretch of sound. Levels are in dB below 10 V, the full scale of an audio interface.
struct Heard
{
    double seconds = 0.0;
    bool isSilent = true;       // nothing above -70 dB
    double loudness = -120.0;   // LUFS, as ITU-R BS.1770 says, with its gate
    double loudest = -120.0;    // LUFS, the loudest 3 s, or all of it when it is shorter
    double loudestAgo = 0.0;    // seconds before the end, its middle
    double rms[2] = { -120.0, -120.0 }, peak[2] = { -120.0, -120.0 }, truePeak = -120.0;
    double crest = 0.0;         // dB between the peak and the RMS of the louder side
    int clipped = 0;            // samples at or above full scale
    double steadyVolts[2] = { 0.0, 0.0 }; // constant voltage
    double bands[kNumBands];    // dB, of both sides together
    double share[kNumBands];    // of the whole energy, 0..1
    double brightness = 0.0;    // Hz: the centre of the spectrum's weight
    double correlation = 1.0, lowCorrelation = 1.0; // of the sides; low is below 150 Hz
    double monoLoss = 0.0;      // dB lost when both sides are added up
    double pitch = 0.0;         // Hz, 0 when there is no clear one
    double pitchShare = 0.0;    // of the moments looked at, how many agree on it
    std::vector<double> overTime; // LUFS of each second, from the first to the last
};

Heard measure(const Sound&);

// What stands out, in words, the worst first. Empty when nothing does.
std::vector<std::string> standsOut(const Heard&);

std::string noteName(double hz); // "A4", or "A4 +20 cents"

} // namespace el13

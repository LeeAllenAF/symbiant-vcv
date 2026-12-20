#include "Listen.h"
#include "Names.h"

namespace el13 {

namespace {

json_t* number(double v, int digits = 1)
{
    const double by = std::pow(10.0, digits);
    return json_real(std::round(v * by) / by);
}

json_t* pairOf(const double* two, int digits = 1)
{
    json_t* list = json_array();
    json_array_append_new(list, number(two[0], digits));
    json_array_append_new(list, number(two[1], digits));
    return list;
}

json_t* asJson(const Heard& h)
{
    json_t* j = json_object();
    json_object_set_new(j, "seconds", number(h.seconds, 2));
    json_t* out = json_array();
    for (auto& s : standsOut(h))
        json_array_append_new(out, json_string(s.c_str()));
    json_object_set_new(j, "stands_out", out);
    json_object_set_new(j, "silent", json_boolean(h.isSilent));
    json_object_set_new(j, "steady_volts", pairOf(h.steadyVolts, 2));
    if (h.isSilent)
        return j;
    json_object_set_new(j, "loudness_lufs", number(h.loudness));
    json_object_set_new(j, "loudest_lufs", number(h.loudest));
    json_object_set_new(j, "loudest_ago", number(h.loudestAgo));
    json_object_set_new(j, "rms_db", pairOf(h.rms));
    json_object_set_new(j, "peak_db", pairOf(h.peak));
    json_object_set_new(j, "true_peak_db", number(h.truePeak));
    json_object_set_new(j, "crest_db", number(h.crest));
    json_object_set_new(j, "clipped_samples", json_integer(h.clipped));
    json_t* bands = json_object();
    for (int b = 0; b < kNumBands; ++b)
        json_object_set_new(bands, kBands[b].name, json_pack("{s:o,s:o}", "db", number(h.bands[b]), "percent", number(100.0 * h.share[b])));
    json_object_set_new(j, "bands", bands);
    json_object_set_new(j, "brightness_hz", number(h.brightness, 0));
    json_object_set_new(j, "correlation", number(h.correlation, 2));
    json_object_set_new(j, "low_correlation", number(h.lowCorrelation, 2));
    json_object_set_new(j, "mono_loss_db", number(h.monoLoss));
    if (h.pitch > 0.0)
        json_object_set_new(j, "pitch", json_pack("{s:s,s:o,s:o}", "note", noteName(h.pitch).c_str(), "hz", number(h.pitch, 2), "agreeing", number(h.pitchShare, 2)));
    json_t* time = json_array();
    for (const double l : h.overTime)
        json_array_append_new(time, number(l));
    json_object_set_new(j, "lufs_each_second", time);
    return j;
}

// How `now` differs from `before`.
json_t* differences(const Heard& now, const Heard& before)
{
    json_t* bands = json_object();
    for (int b = 0; b < kNumBands; ++b)
        json_object_set_new(bands, kBands[b].name, number(now.bands[b] - before.bands[b]));
    return json_pack("{s:o,s:o,s:o,s:o,s:o,s:o,s:o}", "loudness_lu", number(now.loudness - before.loudness), "true_peak_db", number(now.truePeak - before.truePeak), "crest_db",
                     number(now.crest - before.crest), "bands_db", bands, "brightness_hz", number(now.brightness - before.brightness, 0), "correlation",
                     number(now.correlation - before.correlation, 2), "mono_loss_db", number(now.monoLoss - before.monoLoss));
}

double numberIn(json_t* arguments, const char* key, double standard, double from, double to)
{
    json_t* j = json_object_get(arguments, key);
    if (!j)
        return standard;
    const double v = json_number_value(j);
    if (!json_is_number(j) || v < from || v > to)
        throw Refused { "out-of-range", key, rack::string::f("takes a number from %g to %g", from, to) };
    return v;
}

} // namespace

Json Listener::listen(json_t* arguments, const Memory& memory, const std::function<bool()>& isEnding)
{
    only(arguments, "", { "seconds", "ago", "next", "keep", "against" });
    const double seconds = numberIn(arguments, "seconds", 8.0, 0.05, Memory::kSeconds), ago = numberIn(arguments, "ago", 0.0, 0.0, Memory::kSeconds);
    const std::string keep = textIn(arguments, "keep"), against = textIn(arguments, "against");
    Heard before;
    if (!against.empty())
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = kept_.find(against);
        if (it == kept_.end())
            throw Refused { "no-such-name", "against", "nothing was kept as \"" + against + "\"" };
        before = it->second;
    }
    if (json_is_true(json_object_get(arguments, "next")))
    {
        if (ago > 0.0)
            throw Refused { "bad-request", "ago", "next waits for new sound, so ago has no meaning with it" };
        // Waits for that much sound, not for that much time: without an audio device Rack runs slower.
        const double until = memory.clock() + seconds, patience = rack::system::getTime() + 4.0 * seconds + 5.0;
        while (memory.clock() < until)
        {
            if (rack::system::getTime() > patience)
                throw Refused { "no-sound-runs", "", "Rack's engine is hardly running: is an audio device chosen?" };
            if (isEnding())
                throw Refused { "closed", "", "EL13 is being removed" };
            rack::system::sleep(0.05);
        }
    }
    const Heard h = measure(memory.recall(seconds, ago));
    if (!keep.empty())
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (kept_.size() >= 64 && !kept_.count(keep))
            kept_.erase(kept_.begin());
        kept_[keep] = h;
    }
    Json j(asJson(h));
    if (!against.empty() && !h.isSilent && !before.isSilent)
        json_object_set_new(j.get(), "change", differences(h, before));
    return j;
}

} // namespace el13

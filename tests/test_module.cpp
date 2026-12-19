// Loads the finished plugin.dll as Rack does, without a window or sound, and tries every socket.
// Windows only: sh tests/run_module.sh
#include <rack.hpp>

#include <windows.h>

#include <cstdio>
#include <functional>
#include <vector>

using namespace rack;

enum { RATE, DEPTH, SMOOTH, TOUCH, BLOOM, WIDTH, MIX, LEVEL, LEFT, RIGHT };
const int kAmount = 8;

static int failures = 0;
static void check(bool isRight, const char* what, double a = 0.0, double b = 0.0)
{
    std::printf("%s  %s (%g, %g)\n", isRight ? "ok  " : "FAIL", what, a, b);
    failures += !isRight;
}

struct Sound
{
    std::vector<float> in, left, right;
};

struct Rig
{
    engine::Module* m;
    float rate = 48000.0f;
    explicit Rig(plugin::Model* model) : m(model->createModule())
    {
        set(MIX, 1.0f);
        set(BLOOM, 0.0f);
        plug(LEFT, 0.0f);
    }
    ~Rig() { delete m; }
    void set(int param, float value) { m->params[param].setValue(value); }
    void plug(int input, float volts, int channels = 1)
    {
        m->inputs[input].channels = channels;
        for (int c = 0; c < channels; ++c)
            m->inputs[input].voltages[c] = volts;
    }
    void cv(int setting, float volts)
    {
        set(kAmount + setting, 1.0f);
        plug(setting, volts);
    }
    Sound play(float seconds, float hz, float volts)
    {
        // Rack gives a plugged-in output its channels; here nothing is plugged in, so do that by hand.
        for (auto& out : m->outputs)
            out.channels = 1;
        Sound s;
        engine::Module::ProcessArgs args;
        args.sampleRate = rate;
        args.sampleTime = 1.0f / rate;
        for (int i = 0; i < seconds * rate; ++i)
        {
            const float x = volts * std::sin(2.0 * M_PI * hz * i / rate);
            m->inputs[LEFT].voltages[0] = x;
            m->process(args);
            s.in.push_back(x);
            s.left.push_back(m->outputs[0].getVoltage());
            s.right.push_back(m->outputs[1].getVoltage());
        }
        return s;
    }
};

static double spread(const std::vector<float>& x, double rate = 48000.0)
{
    std::vector<double> p;
    double last = -1.0, mean = 0.0, sum = 0.0;
    for (size_t i = 12000; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double at = i - 1 + x[i - 1] / (x[i - 1] - x[i]);
            if (last >= 0.0)
                p.push_back(rate / (at - last));
            last = at;
        }
    for (double v : p)
        mean += v / p.size();
    for (double v : p)
        sum += (v / mean - 1.0) * (v / mean - 1.0);
    return std::sqrt(sum / p.size());
}
static double rms(const std::vector<float>& x)
{
    double sum = 0.0;
    for (size_t i = x.size() / 2; i < x.size(); ++i)
        sum += x[i] * x[i];
    return std::sqrt(sum / (x.size() - x.size() / 2));
}
static double apart(const std::vector<float>& a, const std::vector<float>& b)
{
    double most = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        most = std::max(most, std::fabs((double)a[i] - b[i]));
    return most;
}

int main()
{
    HMODULE dll = LoadLibraryA("plugin.dll");
    if (!dll)
    {
        std::printf("plugin.dll does not load: error %lu\n", GetLastError());
        return 1;
    }
    auto init = reinterpret_cast<void (*)(plugin::Plugin*)>(reinterpret_cast<void*>(GetProcAddress(dll, "init")));
    plugin::Plugin plugin;
    init(&plugin);
    check(plugin.models.size() == 1 && plugin.models.front()->slug == "Wander", "the plugin has the module Wander");
    plugin::Model* model = plugin.models.front();

    // Plays the same thing with the amount at zero, and with it up.
    const auto both = [&](int setting, float volts, float seconds, float hz, float level, std::function<void(Rig&)> prepare, std::function<double(const Sound&)> measure) {
        double found[2];
        for (int i = 0; i < 2; ++i)
        {
            Rig r(model);
            prepare(r);
            r.cv(setting, volts);
            if (i == 0)
                r.set(kAmount + setting, 0.0f);
            found[i] = measure(r.play(seconds, hz, level));
        }
        return std::make_pair(found[0], found[1]);
    };
    const auto strays = [](const Sound& s) { return spread(s.left); };

    auto f = both(RATE, 5.0f, 10.0f, 440.0f, 5.0f, [](Rig& r) { r.set(RATE, -2.0f); r.set(DEPTH, 1.0f); r.set(SMOOTH, 0.0f); }, strays);
    check(f.second > 2.0 * f.first, "rate CV: more new places", f.first, f.second);
    f = both(DEPTH, 10.0f, 5.0f, 440.0f, 5.0f, [](Rig& r) { r.set(DEPTH, 0.0f); }, strays);
    check(f.first < 1.0e-4 && f.second > 0.003, "depth CV: strays", f.first, f.second);
    f = both(SMOOTH, 10.0f, 10.0f, 440.0f, 5.0f, [](Rig& r) { r.set(SMOOTH, 0.2f); r.set(DEPTH, 1.0f); r.set(RATE, 2.0f); }, strays);
    check(f.second < 0.5 * f.first, "smooth CV: drifts slower", f.first, f.second);
    f = both(TOUCH, 5.0f, 8.0f, 440.0f, 0.02f, [](Rig& r) { r.set(DEPTH, 1.0f); r.set(RATE, 2.0f); }, strays);
    check(f.second < 0.3 * f.first, "touch CV: quiet notes keep still", f.first, f.second);
    f = both(BLOOM, 10.0f, 1.0f, 3000.0f, 0.05f, [](Rig& r) { r.set(DEPTH, 0.0f); }, [](const Sound& s) { return rms(s.left); });
    check(f.second < 0.1 * f.first, "bloom CV: quiet notes close", f.first, f.second);
    f = both(WIDTH, 10.0f, 3.0f, 440.0f, 5.0f, [](Rig& r) { r.set(WIDTH, 0.0f); r.set(DEPTH, 1.0f); }, [](const Sound& s) { return apart(s.left, s.right); });
    check(f.first == 0.0 && f.second > 0.5, "width CV: the sides part", f.first, f.second);
    f = both(MIX, 10.0f, 1.0f, 440.0f, 5.0f, [](Rig& r) { r.set(MIX, 0.0f); }, [](const Sound& s) { return apart(s.left, s.in); });
    check(f.first < 1.0e-5 && f.second > 1.0, "mix CV: from the plain sound to the strayed", f.first, f.second);
    f = both(LEVEL, -2.0f, 1.0f, 440.0f, 5.0f, [](Rig& r) { r.set(MIX, 0.0f); }, [](const Sound& s) { return 20.0 * std::log10(rms(s.left) / rms(s.in)); });
    check(std::fabs(f.first) < 0.01 && std::fabs(f.second + 10.4) < 0.05, "level CV: -2 V is -10.4 dB", f.first, f.second);

    {
        Rig r(model);
        const int channels = 16;
        r.m->inputs[LEFT].channels = channels;
        engine::Module::ProcessArgs args;
        args.sampleRate = 48000.0f;
        for (auto& out : r.m->outputs)
            out.channels = 1;
        r.set(DEPTH, 1.0f);
        double most = 0.0;
        bool isFinite = true;
        for (int i = 0; i < 96000; ++i)
        {
            for (int c = 0; c < channels; ++c)
                r.m->inputs[LEFT].voltages[c] = i % 5000 == 0 && c == 3 ? NAN : 5.0 * std::sin(2.0 * M_PI * 440.0 * i / 48000.0);
            r.m->process(args);
            most = std::max(most, std::fabs((double)r.m->outputs[0].voltages[0] - r.m->outputs[0].voltages[15]));
            for (int c = 0; c < channels; ++c)
                isFinite = isFinite && std::isfinite(r.m->outputs[0].voltages[c]) && std::isfinite(r.m->outputs[1].voltages[c]);
        }
        check(r.m->outputs[0].channels == 16 && r.m->outputs[1].channels == 16, "sixteen channels in, sixteen out");
        check(most > 0.5, "each channel strays by itself", most);
        check(isFinite, "a broken number going in does not come out");
    }
    for (float rate : { 44100.0f, 96000.0f, 192000.0f })
    {
        Rig r(model);
        engine::Module::SampleRateChangeEvent e;
        e.sampleRate = r.rate = rate;
        e.sampleTime = 1.0f / rate;
        r.m->onSampleRateChange(e);
        r.set(DEPTH, 0.0f);
        const auto s = r.play(1.0f, 440.0f, 5.0f);
        check(std::fabs(rms(s.left) / rms(s.in) - 1.0) < 0.02, "another sample rate: as loud as before", rate, rms(s.left) / rms(s.in));
    }

    std::printf(failures ? "\n%d failed.\n" : "\nAll is well.\n", failures);
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), failures ? 1 : 0); // Rack's library expects a whole Rack to clean up after
}

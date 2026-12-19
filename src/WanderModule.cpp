#include "plugin.hpp"

#include "dsp/wander.h"

#include <array>

using namespace rack;

namespace {

// The eight settings, in the order of the panel: the top row from the left, then the bottom row.
enum Setting { RATE, DEPTH, SMOOTH, TOUCH, BLOOM, WIDTH, MIX, LEVEL, NUM_SETTINGS };

// Rack saves knobs and cables by these numbers: add at the end only.
const int kFirstAmount = NUM_SETTINGS;
const int kNumParams = 2 * NUM_SETTINGS;
enum Input { LEFT_INPUT = NUM_SETTINGS, RIGHT_INPUT, NUM_INPUTS }; // the CV inputs come first
enum Output { LEFT_OUTPUT, RIGHT_OUTPUT, NUM_OUTPUTS };

struct Range
{
    const char* name;
    float lowest, highest, initial;
    float perVolt; // how far one volt goes, with its amount fully up
};

// Rate is kept in octaves (2 to this is Hz), so a volt doubles it. For the others, 10 V is the whole way.
const Range kRanges[NUM_SETTINGS] = {
    { "Rate", -3.3219281f, 3.5849625f, 0.5849625f, 1.0f }, // 0.1 to 12 Hz, 1.5 Hz
    { "Depth", 0.0f, 1.0f, 0.4f, 0.1f },
    { "Smooth", 0.0f, 1.0f, 0.4f, 0.1f },
    { "Touch", -1.0f, 1.0f, 0.0f, 0.2f },
    { "Bloom", 0.0f, 1.0f, 0.35f, 0.1f },
    { "Width", 0.0f, 1.0f, 0.6f, 0.1f },
    { "Mix", 0.0f, 1.0f, 0.6f, 0.1f },
    { "Level", -40.0f, 12.0f, 0.0f, 5.2f },
};

const float kFullScale = 5.0f; // volts: what an ordinary oscillator gives

float finiteOrZero(float x) { return std::isfinite(x) ? x : 0.0f; }

} // namespace

struct WanderModule : Module
{
    std::array<wander::Wander, PORT_MAX_CHANNELS> voices; // each channel of a cable strays by itself
    int playing = 0;
    int untilSet = 0;

    WanderModule()
    {
        config(kNumParams, NUM_INPUTS, NUM_OUTPUTS, 0);
        for (int i = 0; i < NUM_SETTINGS; ++i)
        {
            const Range& r = kRanges[i];
            if (i == RATE)
                configParam(i, r.lowest, r.highest, r.initial, r.name, " Hz", 2.0f);
            else if (i == LEVEL)
                configParam(i, r.lowest, r.highest, r.initial, r.name, " dB");
            else
                configParam(i, r.lowest, r.highest, r.initial, r.name, "%", 0.0f, 100.0f);
            configParam(kFirstAmount + i, -1.0f, 1.0f, 0.0f, std::string(r.name) + " CV", "%", 0.0f, 100.0f);
            configInput(i, std::string(r.name) + " CV");
        }
        getParamQuantity(RATE)->description = "New places per second, on average";
        getParamQuantity(DEPTH)->description = "How far the pitch strays, at most about a semitone";
        getParamQuantity(SMOOTH)->description = "Down it jumps to a new pitch, up it drifts there";
        getParamQuantity(TOUCH)->description = "Up it strays when played loud, down it strays as the notes fade";
        getParamQuantity(BLOOM)->description = "How much the sound closes as the notes fade";
        getParamQuantity(WIDTH)->description = "Down both sides stray together, up each on its own";
        getParamQuantity(MIX)->description = "Fully up: unsteady tape. Less: a chorus that never repeats";
        configInput(LEFT_INPUT, "Left / mono");
        configInput(RIGHT_INPUT, "Right")->description = "Left, when nothing is plugged in";
        configOutput(LEFT_OUTPUT, "Left");
        configOutput(RIGHT_OUTPUT, "Right");
        configBypass(LEFT_INPUT, LEFT_OUTPUT);
        configBypass(RIGHT_INPUT, RIGHT_OUTPUT);
        prepare(48000.0f);
    }

    // Rack makes no sound while it calls this, so the voices may allocate.
    void onSampleRateChange(const SampleRateChangeEvent& e) override { prepare(e.sampleRate); }

    void onReset(const ResetEvent& e) override
    {
        Module::onReset(e);
        playing = 0; // process() starts each voice again
        untilSet = 0;
    }

    void prepare(float sampleRate)
    {
        for (auto& voice : voices)
            voice.prepare(sampleRate);
        playing = 0;
        untilSet = 0;
    }

    float valueOf(int setting, int channel)
    {
        const Range& r = kRanges[setting];
        float value = params[setting].getValue();
        if (inputs[setting].isConnected())
            value += params[kFirstAmount + setting].getValue() * r.perVolt * finiteOrZero(inputs[setting].getPolyVoltage(channel));
        return clamp(value, r.lowest, r.highest);
    }

    wander::Wander::Settings settingsOf(int channel)
    {
        wander::Wander::Settings s;
        s.rateHz = std::pow(2.0f, valueOf(RATE, channel));
        s.depth = valueOf(DEPTH, channel);
        s.smooth = valueOf(SMOOTH, channel);
        s.touch = valueOf(TOUCH, channel);
        s.bloom = valueOf(BLOOM, channel);
        s.width = valueOf(WIDTH, channel);
        s.mix = valueOf(MIX, channel);
        s.levelDb = valueOf(LEVEL, channel);
        return s;
    }

    void process(const ProcessArgs&) override
    {
        const int channels = std::max(1, std::max(inputs[LEFT_INPUT].getChannels(), inputs[RIGHT_INPUT].getChannels()));
        const bool isSetting = --untilSet <= 0;
        if (isSetting)
            untilSet = wander::Wander::kLookEvery;
        outputs[LEFT_OUTPUT].setChannels(channels);
        outputs[RIGHT_OUTPUT].setChannels(channels);

        const bool hasRight = inputs[RIGHT_INPUT].isConnected();
        for (int c = 0; c < channels; ++c)
        {
            const bool isNew = c >= playing;
            if (isSetting || isNew)
                voices[c].set(settingsOf(c));
            if (isNew)
                voices[c].reset();
            float left = finiteOrZero(inputs[LEFT_INPUT].getPolyVoltage(c)) / kFullScale;
            float right = hasRight ? finiteOrZero(inputs[RIGHT_INPUT].getPolyVoltage(c)) / kFullScale : left;
            voices[c].process(left, right);
            outputs[LEFT_OUTPUT].setVoltage(kFullScale * left, c);
            outputs[RIGHT_OUTPUT].setVoltage(kFullScale * right, c);
        }
        playing = channels;
    }

    void processBypass(const ProcessArgs& args) override
    {
        Module::processBypass(args);
        if (!inputs[RIGHT_INPUT].isConnected()) // a mono sound stays on both sides
        {
            const int channels = inputs[LEFT_INPUT].getChannels();
            outputs[RIGHT_OUTPUT].setChannels(channels);
            outputs[RIGHT_OUTPUT].writeVoltages(inputs[LEFT_INPUT].getVoltages());
        }
        playing = 0; // what the voices still hold is old by the time they play again
    }
};

struct WanderWidget : ModuleWidget
{
    explicit WanderWidget(WanderModule* module)
    {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Wander.svg")));

        addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
        addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
        addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
        addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

        // In mm, as scripts/make_panel.py draws them.
        const float columns[4] = { 9.48f, 23.48f, 37.48f, 51.48f };
        for (int i = 0; i < NUM_SETTINGS; ++i)
        {
            const float x = columns[i % 4], top = i < 4 ? 20.0f : 59.5f;
            addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(x, top + 8.5f)), module, i));
            addParam(createParamCentered<Trimpot>(mm2px(Vec(x, top + 19.0f)), module, kFirstAmount + i));
            addInput(createInputCentered<PJ301MPort>(mm2px(Vec(x, top + 28.5f)), module, i));
        }
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(columns[0], 109.5f)), module, LEFT_INPUT));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(columns[1], 109.5f)), module, RIGHT_INPUT));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(columns[2], 109.5f)), module, LEFT_OUTPUT));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(columns[3], 109.5f)), module, RIGHT_OUTPUT));
    }
};

Model* modelWander = createModel<WanderModule, WanderWidget>("Wander");

#pragma once

#include <rack.hpp>

// The parts of EL13's panel that are light on glass. Their words are drawn here, not on the panel.
namespace el13 {

const NVGcolor kIvory = nvgRGB(0xf4, 0xf2, 0xed), kQuiet = nvgRGB(0x8a, 0x86, 0x9c), kEdge = nvgRGB(0x4a, 0x46, 0x60), kGlass = nvgRGB(0x04, 0x04, 0x09),
               kViolet = nvgRGB(0x85, 0x47, 0xf5), kLilac = nvgRGB(0xa8, 0x7c, 0xff), kBlue = nvgRGB(0x36, 0xd9, 0xff), kInk = nvgRGB(0x0d, 0x0d, 0x15);

inline bool useFont(NVGcontext* vg, const char* file)
{
    const std::shared_ptr<rack::window::Font> font = APP->window->loadFont(rack::asset::system(std::string("res/fonts/") + file));
    if (font)
        nvgFontFaceId(vg, font->handle);
    return font != nullptr;
}

inline void pill(NVGcontext* vg, float x, float y, float w, float h, float round, NVGcolor fill, NVGcolor edge)
{
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, round);
    nvgFillColor(vg, fill);
    nvgFill(vg);
    nvgStrokeColor(vg, edge);
    nvgStrokeWidth(vg, 1.0f);
    nvgStroke(vg);
}

inline void middle(NVGcontext* vg, float x, float y, float size, NVGcolor colour, const std::string& text)
{
    nvgFontSize(vg, size);
    nvgTextLetterSpacing(vg, 0.6f);
    nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
    nvgFillColor(vg, colour);
    nvgText(vg, x, y, text.c_str(), nullptr);
    nvgTextLetterSpacing(vg, 0.0f);
}

// Three words side by side, of which one is lit. A click chooses the word it lands on.
struct Choice : rack::app::ParamWidget
{
    std::vector<std::string> words;

    int chosen()
    {
        rack::engine::ParamQuantity* q = getParamQuantity();
        return q ? (int) std::round(q->getValue()) : 1;
    }

    void onButton(const ButtonEvent& e) override
    {
        ParamWidget::onButton(e);
        rack::engine::ParamQuantity* q = getParamQuantity();
        if (!q || e.action != GLFW_PRESS || e.button != GLFW_MOUSE_BUTTON_LEFT)
            return;
        const int word = rack::math::clamp((int) (e.pos.x / box.size.x * words.size()), 0, (int) words.size() - 1), before = chosen();
        if (word != before)
        {
            q->setValue(word);
            auto* h = new rack::history::ParamChange;
            h->name = "change EL13's mode";
            h->moduleId = module->id;
            h->paramId = paramId;
            h->oldValue = before;
            h->newValue = word;
            APP->history->push(h);
        }
        e.consume(this);
    }

    void draw(const DrawArgs& args) override { pill(args.vg, 0, 0, box.size.x, box.size.y, 5.0f, kGlass, kEdge); }

    void drawLayer(const DrawArgs& args, int layer) override
    {
        if (layer == 1 && useFont(args.vg, "Nunito-Bold.ttf"))
        {
            const float each = box.size.x / words.size();
            const int lit = chosen();
            pill(args.vg, lit * each + 2.0f, 2.0f, each - 4.0f, box.size.y - 4.0f, 4.0f, kBlue, kBlue);
            for (int i = 0; i < (int) words.size(); ++i)
                middle(args.vg, (i + 0.5f) * each, 0.5f * box.size.y + 0.5f, 10.0f, i == lit ? kInk : kQuiet, words[i]);
        }
        ParamWidget::drawLayer(args, layer);
    }
};

// A key with a word on it. It glows while it is asked for.
struct Key : rack::app::Switch
{
    std::string word;
    NVGcolor glow = kViolet;
    float size = 12.0f;
    bool isLit = true, isFilled = true; // filled with light, or only its edge and its word

    Key() { momentary = true; }

    bool isDown()
    {
        rack::engine::ParamQuantity* q = getParamQuantity();
        return q && q->getValue() > 0.5f;
    }

    void draw(const DrawArgs& args) override { pill(args.vg, 0, 0, box.size.x, box.size.y, 5.0f, isDown() ? kEdge : kGlass, kEdge); }

    void drawLayer(const DrawArgs& args, int layer) override
    {
        if (layer == 1 && useFont(args.vg, "Nunito-Bold.ttf"))
        {
            if (isLit)
                pill(args.vg, 0, 0, box.size.x, box.size.y, 5.0f, isFilled || isDown() ? glow : kGlass, glow);
            middle(args.vg, 0.5f * box.size.x, 0.5f * box.size.y + 0.5f, size, isLit ? kIvory : kQuiet, word);
        }
        Switch::drawLayer(args, layer);
    }
};

// A few lines of light on black glass: who is here, and what is going on. In the browser it shows an example.
struct Display : rack::widget::Widget
{
    std::string who = "waiting for an agent", title = "\"a soft pad\"", about = "4 new modules, 5 cables", names = "VCO, VCF, ADSR, Vagary", ask = "YES or NO?";

    void write(const DrawArgs& args, float y, std::string s, float size, NVGcolor colour)
    {
        const float room = box.size.x - 14.0f;
        nvgFontSize(args.vg, size);
        nvgFillColor(args.vg, colour);
        if (nvgTextBounds(args.vg, 0, 0, s.c_str(), nullptr, nullptr) > room) // as much as fits
        {
            do
            {
                while (s.size() > 1 && (s.back() & 0xC0) == 0x80) // a whole letter, however many bytes it has
                    s.pop_back();
                s.pop_back();
            } while (!s.empty() && nvgTextBounds(args.vg, 0, 0, (s + "..").c_str(), nullptr, nullptr) > room);
            s += "..";
        }
        nvgText(args.vg, 7.0f, y, s.c_str(), nullptr);
    }

    void drawLayer(const DrawArgs& args, int layer) override
    {
        if (layer == 1 && useFont(args.vg, "ShareTechMono-Regular.ttf"))
        {
            nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
            write(args, 15.0f, who, 10.5f, kBlue);
            write(args, 35.0f, title, 13.0f, kIvory);
            write(args, 49.0f, about, 10.5f, title.empty() ? kQuiet : kIvory);
            write(args, 62.0f, names, 10.5f, kQuiet);
            write(args, 81.0f, ask, 12.0f, kLilac);
        }
        Widget::drawLayer(args, layer);
    }
};

} // namespace el13

#pragma once

#include "Chat.h"
#include "Controls.h"

// The talk on the panel: what was said, a field to type in, and a grip that makes room for both.
namespace el13 {

const int kLeastChat = 12, kMostChat = 60, kUsualChat = 24; // in HP

// What was said, the newest at the foot. The wheel goes back.
struct Transcript : rack::widget::OpaqueWidget
{
    Chat* chat = nullptr;
    std::vector<Chat::Line> lines;
    int seen = -1;
    float back = 0.0f;   // how far the wheel has gone back
    bool isMore = false; // above what is shown

    void step() override
    {
        if (chat && chat->version() != seen)
        {
            seen = chat->version();
            lines = chat->lines();
            back = 0.0f;
        }
        OpaqueWidget::step();
    }

    void onHoverScroll(const HoverScrollEvent& e) override
    {
        if (e.scrollDelta.y < 0.0f || isMore)
            back = std::max(0.0f, back + e.scrollDelta.y);
        e.consume(this);
    }

    void drawLayer(const DrawArgs& args, int layer) override
    {
        if (layer == 1 && useFont(args.vg, "DejaVuSans.ttf"))
        {
            NVGcontext* vg = args.vg;
            const float room = box.size.x - 4.0f, name = 12.0f, gap = 9.0f;
            nvgSave(vg);
            nvgIntersectScissor(vg, 0.0f, 0.0f, box.size.x, box.size.y);
            nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
            nvgTextLineHeight(vg, 1.25f);
            if (lines.empty())
            {
                nvgFontSize(vg, 12.0f);
                nvgFillColor(vg, kQuiet);
                nvgTextBox(vg, 2.0f, 2.0f, room, "Say what you want to try, and press Enter. What you have selected in the patch is what \"this\" means.", nullptr);
            }
            float y = box.size.y + back;
            int i = (int) lines.size() - 1;
            for (; i >= 0 && y > 0.0f; --i)
            {
                const Chat::Line& line = lines[i];
                const std::string text = line.isOpen ? line.text + " .." : line.text;
                float bounds[4];
                nvgFontSize(vg, 12.0f);
                nvgTextBoxBounds(vg, 2.0f, 0.0f, room, text.c_str(), nullptr, bounds);
                y -= name + bounds[3] - bounds[1] + gap;
                if (y > box.size.y)
                    continue;
                nvgFontSize(vg, 9.0f);
                nvgFillColor(vg, line.isPlayer ? kBlue : kLilac);
                nvgText(vg, 2.0f, y, line.isPlayer ? "YOU" : "EL13", nullptr);
                nvgFontSize(vg, 12.0f);
                nvgFillColor(vg, kIvory);
                nvgTextBox(vg, 2.0f, y + name, room, text.c_str(), nullptr);
            }
            isMore = i >= 0 || y < 0.0f;
            nvgRestore(vg);
        }
        OpaqueWidget::drawLayer(args, layer);
    }
};

// Where the player types. Enter sends it. Long text goes on in the next line, and the field grows with it, up to
// eight lines; beyond that it follows the caret.
struct Say : rack::app::LedDisplayTextField
{
    struct Row
    {
        int start, end, next; // in bytes of the text
    };

    std::function<void(const std::string&)> send;
    std::vector<Row> rows; // as they were drawn last
    int top = 0;           // the first row that is shown
    float tall = 0.0f;     // how high it wants to be
    const float kPad = 5.0f, kLine = 15.0f, kSize = 12.0f;
    const int kLeastRows = 2, kMostRows = 8;

    Say()
    {
        fontPath = rack::asset::system("res/fonts/DejaVuSans.ttf");
        multiline = false;
        tall = kLeastRows * kLine + 2.0f * kPad;
    }

    void onAction(const ActionEvent&) override
    {
        const std::string said = rack::string::trim(getText());
        if (!said.empty() && send)
            send(said);
        setText("");
    }

    bool isMine() { return APP->event->getSelectedWidget() == this; }

    bool write(NVGcontext* vg) // as it is written here: false without the font
    {
        if (!useFont(vg, "DejaVuSans.ttf"))
            return false;
        nvgFontSize(vg, kSize);
        nvgTextLetterSpacing(vg, 0.0f);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        return true;
    }

    void breakRows(NVGcontext* vg)
    {
        rows.clear();
        const char *all = text.c_str(), *from = all, *end = all + text.size();
        NVGtextRow some[8];
        while (from < end)
        {
            const int n = nvgTextBreakLines(vg, from, end, box.size.x - 2.0f * kPad, some, 8);
            if (n <= 0)
                break;
            for (int i = 0; i < n; ++i)
                if (some[i].end > some[i].start || some[i].start == all || some[i].start[-1] == '\n') // an empty row only where a line is empty
                    rows.push_back({ (int) (some[i].start - all), (int) (some[i].end - all), (int) (some[i].next - all) });
            from = some[n - 1].next;
            while (from < end && *from == ' ' && from[-1] != '\n') // the next row begins with its first word
                ++from;
        }
        if (rows.empty() || (!text.empty() && text.back() == '\n'))
            rows.push_back({ (int) text.size(), (int) text.size(), (int) text.size() });
    }

    int rowOf(int at) // the row in which a place of the text stands
    {
        int row = 0;
        for (int i = 1; i < (int) rows.size() && rows[i].start <= at; ++i)
            row = i;
        return row;
    }

    float xOf(NVGcontext* vg, int row, int at) // how far into its row
    {
        const int to = rack::math::clamp(at, rows[row].start, rows[row].next);
        return to > rows[row].start ? nvgTextBounds(vg, 0.0f, 0.0f, text.c_str() + rows[row].start, text.c_str() + to, nullptr) : 0.0f;
    }

    void draw(const DrawArgs& args) override { pill(args.vg, 0, 0, box.size.x, box.size.y, 4.0f, kGlass, isMine() ? kViolet : kEdge); }

    void drawLayer(const DrawArgs& args, int layer) override
    {
        NVGcontext* vg = args.vg;
        if (layer != 1 || !write(vg))
            return;
        nvgSave(vg);
        nvgIntersectScissor(vg, 0.0f, 0.0f, box.size.x, box.size.y);
        if (text.empty() && !isMine())
        {
            nvgFillColor(vg, kQuiet);
            nvgText(vg, kPad, kPad, "Say something to EL13", nullptr);
        }
        breakRows(vg);
        const int count = (int) rows.size(), caret = rowOf(cursor), shown = std::min(count, kMostRows);
        tall = std::max(shown, kLeastRows) * kLine + 2.0f * kPad;
        top = rack::math::clamp(top, std::max(0, caret - kMostRows + 1), std::min(caret, count - shown));
        const int from = std::min(cursor, selection), to = std::max(cursor, selection);
        for (int i = top; i < count && i < top + kMostRows; ++i)
        {
            const float y = kPad + (i - top) * kLine;
            if (isMine() && from < to && from < rows[i].next && to > rows[i].start) // what is selected
            {
                const float left = xOf(vg, i, from), right = to >= rows[i].next && i + 1 < count ? box.size.x - 2.0f * kPad : xOf(vg, i, to);
                nvgBeginPath(vg);
                nvgRect(vg, kPad + left, y, right - left, kLine);
                nvgFillColor(vg, nvgTransRGBA(kViolet, 150));
                nvgFill(vg);
            }
            if (rows[i].end > rows[i].start)
            {
                nvgFillColor(vg, kIvory);
                nvgText(vg, kPad, y + 1.0f, text.c_str() + rows[i].start, text.c_str() + rows[i].end);
            }
        }
        if (isMine())
        {
            nvgBeginPath(vg);
            nvgRect(vg, kPad + xOf(vg, caret, cursor), kPad + (caret - top) * kLine, 1.0f, kLine);
            nvgFillColor(vg, kBlue);
            nvgFill(vg);
        }
        nvgRestore(vg);
    }

    int getTextPosition(rack::math::Vec at) override // where in the text a click lands
    {
        NVGcontext* vg = APP->window->vg;
        if (rows.empty())
            return 0;
        nvgSave(vg);
        nvgResetTransform(vg);
        nvgScale(vg, getAbsoluteZoom(), getAbsoluteZoom()); // letters are as wide as they are drawn, which differs a little with the zoom
        int place = (int) text.size();
        if (write(vg))
        {
            const int row = rack::math::clamp(top + (int) std::floor((at.y - kPad) / kLine), 0, (int) rows.size() - 1);
            place = rows[row].start;
            for (int next = place; next < rows[row].end; place = next)
            {
                next = place + 1;
                while (next < rows[row].end && (text[next] & 0xC0) == 0x80) // a whole letter
                    ++next;
                if (kPad + 0.5f * (xOf(vg, row, place) + xOf(vg, row, next)) > at.x)
                    break;
            }
        }
        nvgRestore(vg);
        return place;
    }
};

// The right edge of the module. Drawn out, it makes room for the talk; pushed back, it puts it away.
struct Grip : rack::widget::OpaqueWidget
{
    std::function<int()> wide;
    std::function<void(int)> setWide;
    float startX = 0.0f;
    int startWide = 0;

    void onDragStart(const DragStartEvent& e) override
    {
        if (e.button != GLFW_MOUSE_BUTTON_LEFT)
            return;
        startX = APP->scene->rack->getMousePos().x;
        startWide = wide();
    }

    void onDragMove(const DragMoveEvent& e) override
    {
        if (e.button != GLFW_MOUSE_BUTTON_LEFT)
            return;
        int hp = startWide + (int) std::round((APP->scene->rack->getMousePos().x - startX) / rack::app::RACK_GRID_WIDTH);
        hp = hp < kLeastChat / 2 ? 0 : rack::math::clamp(hp, kLeastChat, kMostChat);
        if (hp != wide())
            setWide(hp);
    }

    void draw(const DrawArgs& args) override
    {
        for (const float x : { 2.5f, 4.5f })
        {
            nvgBeginPath(args.vg);
            nvgMoveTo(args.vg, x, 0.5f * box.size.y - 12.0f);
            nvgLineTo(args.vg, x, 0.5f * box.size.y + 12.0f);
            nvgStrokeColor(args.vg, kQuiet);
            nvgStrokeWidth(args.vg, 1.0f);
            nvgStroke(args.vg);
        }
    }
};

struct ChatPane : rack::widget::Widget
{
    Transcript* transcript;
    Say* say;
    std::string status;

    ChatPane()
    {
        transcript = new Transcript;
        addChild(transcript);
        say = new Say;
        addChild(say);
    }

    void fit()
    {
        const float edge = 6.0f, grip = 8.0f, ends = 15.0f, sayHigh = say->tall, statusHigh = 16.0f, wide = box.size.x - 2.0f * edge - grip;
        say->box = rack::math::Rect(edge, box.size.y - ends - sayHigh, wide, sayHigh);
        transcript->box = rack::math::Rect(edge, ends, wide, say->box.pos.y - statusHigh - ends);
    }

    void step() override
    {
        if (say->tall != say->box.size.y) // it has grown, or shrunk
            fit();
        Widget::step();
    }

    void draw(const DrawArgs& args) override
    {
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0.0f, 0.0f, box.size.x, box.size.y);
        nvgFillColor(args.vg, kInk);
        nvgFill(args.vg);
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0.5f, 0.5f, box.size.x - 1.0f, box.size.y - 1.0f);
        nvgStrokeColor(args.vg, kEdge);
        nvgStrokeWidth(args.vg, 1.0f);
        nvgStroke(args.vg);
        Widget::draw(args);
    }

    void drawLayer(const DrawArgs& args, int layer) override
    {
        if (layer == 1 && !status.empty() && useFont(args.vg, "ShareTechMono-Regular.ttf"))
        {
            nvgFontSize(args.vg, 10.5f);
            nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
            nvgFillColor(args.vg, kBlue);
            nvgText(args.vg, say->box.pos.x + 2.0f, say->box.pos.y - 5.0f, status.c_str(), nullptr);
        }
        Widget::drawLayer(args, layer);
    }
};

} // namespace el13

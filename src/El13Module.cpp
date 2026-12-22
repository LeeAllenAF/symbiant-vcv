// EL13: the panel, and who may do what. See docs/el13.md.
#include "plugin.hpp"

#include "el13/ChatPane.h"
#include "el13/Controls.h"
#include "el13/Guide.h"
#include "el13/Hands.h"
#include "el13/Listen.h"
#include "el13/Mcp.h"
#include "el13/Names.h"

#include <cstdlib>

using namespace rack;

namespace {

enum Mode { LISTEN, SUGGEST, BUILD };
enum ParamId { MODE_PARAM, YES_PARAM, NO_PARAM, BACK_PARAM, NUM_PARAMS };
enum InputId { LEFT_INPUT, RIGHT_INPUT, NUM_INPUTS };

const int kPort = 5813;

int portToUse() // a trial uses another, beside the player's own Rack
{
    const char* wanted = std::getenv("EL13_PORT");
    return wanted ? std::atoi(wanted) : kPort;
}

} // namespace

struct El13Module : Module
{
    std::set<int64_t> handsOff;
    bool isOpen = true; // whether it answers agents
    int wide = 0;       // how many HP the talk takes, beside the panel, while a companion is known
    el13::Memory memory;
    std::atomic<bool> isPlugged { false };

    El13Module()
    {
        config(NUM_PARAMS, NUM_INPUTS, 0, 0);
        configSwitch(MODE_PARAM, 0.0f, 2.0f, 1.0f, "Mode", { "Listen: it only looks", "Suggest: it asks first", "Build: it goes ahead" });
        configButton(YES_PARAM, "Yes, do it");
        configButton(NO_PARAM, "No");
        configButton(BACK_PARAM, "Take back its last piece of work");
        getParamQuantity(MODE_PARAM)->randomizeEnabled = false;
        configInput(LEFT_INPUT, "Ears, left / mono");
        configInput(RIGHT_INPUT, "Ears, right")->description = "Left, when nothing is plugged in";
    }

    // Rack makes no sound while it calls this, so the memory may be made anew.
    void onSampleRateChange(const SampleRateChangeEvent& e) override { memory.prepare(e.sampleRate); }

    void process(const ProcessArgs&) override
    {
        const bool hasRight = inputs[RIGHT_INPUT].isConnected();
        const float left = 0.1f * inputs[LEFT_INPUT].getVoltageSum(), right = hasRight ? 0.1f * inputs[RIGHT_INPUT].getVoltageSum() : left;
        memory.hear(std::isfinite(left) ? left : 0.0f, std::isfinite(right) ? right : 0.0f);
        isPlugged = hasRight || inputs[LEFT_INPUT].isConnected();
    }

    json_t* dataToJson() override
    {
        json_t* marked = json_array();
        for (const int64_t id : handsOff)
            json_array_append_new(marked, json_integer(id));
        return json_pack("{s:b,s:o,s:i}", "open", isOpen ? 1 : 0, "handsOff", marked, "chat", wide);
    }

    void dataFromJson(json_t* root) override
    {
        if (json_t* open = json_object_get(root, "open"))
            isOpen = json_is_true(open);
        const int chat = (int) json_integer_value(json_object_get(root, "chat"));
        wide = chat < el13::kLeastChat ? 0 : std::min(chat, el13::kMostChat);
        handsOff.clear();
        std::size_t i;
        json_t* id;
        json_array_foreach(json_object_get(root, "handsOff"), i, id)
            handsOff.insert(json_integer_value(id));
    }
};

struct El13Widget : ModuleWidget
{
    struct Suggestion // a plan that the player has been asked about
    {
        int number;
        el13::Json request;
        std::string title;
        el13::Hands::Outline outline;
    };

    el13::Display* display;
    el13::Key *yesKey, *noKey, *backKey;
    el13::ChatPane* pane;
    el13::Grip* grip;
    float panelWide = 0.0f;
    el13::Desk desk;
    el13::Chat chat;
    el13::Server server;
    el13::Hands hands;
    el13::Listener listener;
    std::atomic<bool> isEnding { false };
    std::unique_ptr<Suggestion> asked;
    std::map<int, el13::Json> decided; // what became of each plan
    int lastNumber = 0;
    std::string said, client; // the last thing that happened, and who is here
    double lastHeard = -1000.0, lastTry = -1000.0;
    bool isPressed[NUM_PARAMS] = {};
    bool isTaken = false; // something else has the port

    explicit El13Widget(El13Module* module)
    {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/EL13.svg")));
        for (const float x : { RACK_GRID_WIDTH, box.size.x - 2 * RACK_GRID_WIDTH })
            for (const float y : { 0.0f, RACK_GRID_HEIGHT - RACK_GRID_WIDTH })
                addChild(createWidget<ScrewBlack>(Vec(x, y)));

        // In mm, as scripts/make_panel.py draws them.
        display = createWidget<el13::Display>(mm2px(Vec(4.0f, 17.0f)));
        display->box.size = mm2px(Vec(52.96f, 30.0f));
        addChild(display);
        auto* mode = createParam<el13::Choice>(mm2px(Vec(4.0f, 55.5f)), module, MODE_PARAM);
        mode->box.size = mm2px(Vec(52.96f, 8.0f));
        mode->words = { "LISTEN", "SUGGEST", "BUILD" };
        addParam(mode);
        const auto key = [=](int param, const char* word, Vec at, Vec size, NVGcolor glow, float letters) {
            auto* k = createParam<el13::Key>(mm2px(at), module, param);
            k->box.size = mm2px(size);
            k->word = word;
            k->glow = glow;
            k->size = letters;
            addParam(k);
            return k;
        };
        yesKey = key(YES_PARAM, "YES", Vec(4.0f, 67.5f), Vec(32.0f, 13.0f), el13::kViolet, 20.0f);
        noKey = key(NO_PARAM, "NO", Vec(38.96f, 67.5f), Vec(18.0f, 13.0f), el13::kIvory, 14.0f);
        noKey->isFilled = false;
        backKey = key(BACK_PARAM, "TAKE BACK", Vec(4.0f, 84.0f), Vec(52.96f, 7.0f), el13::kEdge, 10.5f);
        backKey->isFilled = false;
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(37.48f, 104.0f)), module, LEFT_INPUT));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(50.48f, 104.0f)), module, RIGHT_INPUT));

        panelWide = box.size.x;
        pane = new el13::ChatPane;
        pane->transcript->chat = &chat;
        pane->say->send = [this](const std::string& text) { typed(text); };
        addChild(pane);
        grip = new el13::Grip;
        grip->wide = [this] { return this->module ? mine()->wide : 0; };
        grip->setWide = [this](int hp) { setWide(hp); };
        addChild(grip);
        place();
    }

    ~El13Widget() override
    {
        isEnding = true;
        desk.close(); // lets go of who waits, before the connections are closed
        chat.close();
        server.stop();
    }

    El13Module* mine() { return static_cast<El13Module*>(module); }
    int mode() { return (int) std::round(module->params[MODE_PARAM].getValue()); }

    // -- for agents, on the thread of a connection: everything that touches the patch goes over the desk --

    el13::Json run(const std::string& name, json_t* arguments)
    {
        if (name == "look")
            return onDesk([=] { return look(arguments); });
        if (name == "find_modules")
            return onDesk([=] { return hands.findModules(arguments); });
        if (name == "describe_module")
            return onDesk([=] { return hands.describe(arguments); });
        if (name == "guide")
            return el13::guide(arguments, asset::plugin(pluginInstance, "guide"));
        if (name == "listen")
        {
            onDesk([] { return json_null(); }); // the display says who is here
            if (!mine()->isPlugged)
                throw el13::Refused { "not-plugged", "", "nothing is plugged into EL13's inputs, so it hears nothing. apply can plug the mix in: to " + el13::idText(module->id) + ".Ears, left / mono and .Ears, right" };
            return listener.listen(arguments, mine()->memory, [this] { return isEnding.load(); });
        }
        if (name == "apply")
            return onDesk([=] { return suggestOrDo(arguments); });
        if (name == "take_back")
            return onDesk([=] {
                mayChange();
                const std::string title = hands.takeBack();
                said = "took back \"" + title + "\"";
                return json_pack("{s:s}", "took_back", title.c_str());
            });
        if (name == "decision")
        {
            const int number = (int) json_integer_value(json_object_get(arguments, "plan"));
            const double until = system::getTime() + std::min<double>(50.0, json_number_value(json_object_get(arguments, "seconds")));
            for (;;)
            {
                el13::Json j = onDesk([=] { return decisionOn(number); });
                const char* state = json_string_value(json_object_get(j.get(), "state"));
                if (std::string(state ? state : "") != "waiting" || system::getTime() >= until)
                    return j;
                system::sleep(0.2);
            }
        }
#ifdef EL13_TRIAL
        if (name == "press")
            return onDesk([=] { return press(arguments); });
#endif
        throw el13::Refused { "no-tool", "", "There is no tool " + name + ". There is: look, find_modules, describe_module, apply, listen, guide, decision, take_back" };
    }

    el13::Json onDesk(el13::Desk::Work work)
    {
        return desk.ask([=] {
            lastHeard = system::getTime();
            return work();
        });
    }

    // For the companion that holds the talk with the AI: it asks what the player typed, and brings what EL13 says.
    el13::Response talk(const el13::Request& request)
    {
        el13::Response r;
        el13::Json body(json_loads(request.body.empty() ? "{}" : request.body.c_str(), 0, nullptr));
        const bool isNext = request.path == "/chat/next";
        if (request.method != "POST" || !json_is_object(body.get()) || (!isNext && request.path != "/chat/say"))
        {
            r.status = request.method != "POST" ? 405 : body ? 404 : 400;
            r.body = "{\"error\": {\"code\": \"http\", \"message\": \"POST /chat/next or /chat/say, with a JSON object\"}}";
            return r;
        }
        el13::Json all(json_object());
        if (isNext)
        {
            json_t* after = json_object_get(body.get(), "after");
            json_t* seconds = json_object_get(body.get(), "seconds");
            json_t* messages = json_array();
            for (const el13::Chat::Typed& t : chat.next(json_is_integer(after) ? (int) json_integer_value(after) : -1,
                                                        seconds ? std::max(0.0, std::min(50.0, json_number_value(seconds))) : 25.0))
            {
                json_t* selected = json_array();
                for (const std::string& s : t.selected)
                    json_array_append_new(selected, json_string(s.c_str()));
                json_array_append_new(messages, json_pack("{s:i,s:s,s:o}", "id", t.id, "text", t.text.c_str(), "selected", selected));
            }
            json_object_set_new(all.get(), "messages", messages);
        }
        else
            chat.say(el13::textIn(body.get(), "text"), json_is_true(json_object_get(body.get(), "more")), el13::textIn(body.get(), "doing"));
        char* raw = json_dumps(all.get(), JSON_COMPACT);
        r.body = raw ? raw : "{}";
        free(raw);
        return r;
    }

    // -- in Rack's window --

    void typed(const std::string& text)
    {
        std::vector<std::string> selected;
        for (ModuleWidget* mw : APP->scene->rack->getSelected())
            if (mw != this && mw->module && mw->model)
                selected.push_back(el13::idText(mw->module->id) + " " + mw->model->name);
        chat.type(text, selected);
    }

    // Without a companion there is no one to talk to, so the talk and its grip are not shown until one has asked.
    int shown() { return module && chat.wasHeard() ? mine()->wide : 0; }

    // The talk stands to the right of the panel, as wide as the player has drawn it.
    void place()
    {
        const int hp = shown();
        grip->visible = module && chat.wasHeard();
        box.size.x = panelWide + hp * RACK_GRID_WIDTH;
        pane->visible = hp > 0;
        pane->box = math::Rect(panelWide, 0.0f, hp * RACK_GRID_WIDTH, box.size.y);
        pane->fit();
        grip->box = math::Rect(box.size.x - 7.0f, RACK_GRID_WIDTH, 7.0f, box.size.y - 2 * RACK_GRID_WIDTH);
    }

    bool setWide(int hp) // false when there is no room
    {
        const int before = mine()->wide;
        mine()->wide = hp;
        place();
        if (hp > before && !APP->scene->rack->requestModulePos(this, box.pos))
        {
            mine()->wide = before;
            place();
            return false;
        }
        return true;
    }

    json_t* look(json_t* arguments)
    {
        static const char* const names[] = { "listen", "suggest", "build" };
        json_t* j = hands.look(arguments);
        json_object_set_new(j, "mode", json_string(names[mode()]));
        if (asked)
            json_object_set_new(j, "plan_waiting", json_pack("{s:i,s:s}", "plan", asked->number, "title", asked->title.c_str()));
        return j;
    }

    void mayChange()
    {
        if (mode() == LISTEN)
            throw el13::Refused { "only-listening", "", "the switch on the panel is on Listen: nothing may be changed. Only the person can turn it" };
    }

    json_t* suggestOrDo(json_t* request)
    {
        mayChange();
        if (mode() == BUILD)
        {
            json_t* j = hands.apply(request);
            said = "did \"" + hands.lastTitle() + "\"";
            return j;
        }
        const el13::Hands::Outline outline = hands.check(request);
        const std::string title = json_string_value(json_object_get(request, "title"));
        if (asked)
            decide("replaced");
        asked.reset(new Suggestion { ++lastNumber, el13::Json(json_deep_copy(request)), title, outline });
        return json_pack("{s:s,s:i,s:s,s:s}", "state", "waiting", "plan", lastNumber, "would_do", outline.summary.c_str(), "note",
                         "The person sees this on the panel and answers with YES or NO. Call decision to learn which.");
    }

    void decide(const char* state, json_t* more = nullptr)
    {
        json_t* j = more ? more : json_object();
        json_object_set_new(j, "state", json_string(state));
        json_object_set_new(j, "plan", json_integer(asked->number));
        decided[asked->number] = el13::Json(j);
        if (decided.size() > 64)
            decided.erase(decided.begin());
        asked.reset();
    }

    json_t* decisionOn(int number)
    {
        if (asked && asked->number == number)
            return json_pack("{s:s,s:i}", "state", "waiting", "plan", number);
        const auto it = decided.find(number);
        if (it == decided.end())
            throw el13::Refused { "no-such-plan", "plan", "there is no plan " + std::to_string(number) };
        return json_deep_copy(it->second.get());
    }

    void yes()
    {
        if (!asked)
            return;
        try
        {
            json_t* did = hands.apply(asked->request.get()); // checked again: the patch may have changed since
            said = "did \"" + asked->title + "\"";
            decide("accepted", did);
        }
        catch (const el13::Refused& r)
        {
            said = "could not: " + r.why;
            decide("failed", json_pack("{s:s,s:s}", "where", r.where.c_str(), "message", r.why.c_str()));
        }
    }

    void no()
    {
        if (!asked)
            return;
        said = "left out \"" + asked->title + "\"";
        decide("declined");
    }

    void back()
    {
        try
        {
            said = "took back \"" + hands.takeBack() + "\"";
        }
        catch (const el13::Refused&) // nothing left
        {
        }
    }

#ifdef EL13_TRIAL // only in the build that tests/run_el13.sh makes: the player's fingers
    json_t* press(json_t* arguments)
    {
        const std::string button = el13::textIn(arguments, "button");
        const float value = json_number_value(json_object_get(arguments, "value"));
        if (button == "yes")
            yes();
        else if (button == "no")
            no();
        else if (button == "back")
            back();
        else if (button == "mode")
            module->params[MODE_PARAM].setValue(value);
        else if (button == "undo")
        {
            const std::string name = APP->history->getUndoName();
            APP->history->undo();
            return json_pack("{s:s}", "undone", name.c_str());
        }
        else if (button == "redo")
            APP->history->redo();
        else if (button == "player turns")
            APP->engine->setParamValue(el13::moduleIn(el13::textIn(arguments, "module"), "")->module, json_integer_value(json_object_get(arguments, "knob")), value);
        else if (button == "player adds") // through hands that EL13 does not remember
        {
            el13::Hands player;
            el13::Json request(json_pack("{s:s,s:[{s:s,s:s,s:s}],s:[{s:s,s:s,s:s}]}", "title", "mine", "modules", "as", "s", "plugin", "Fundamental", "model", "Scope", "cables",
                                         "from", (el13::textIn(arguments, "to") + ".Sine").c_str(), "to", "s.Ch 2", "kind", "audio"));
            return player.apply(request.get());
        }
        else if (button == "drafts") // into the field, without sending
        {
            pane->say->setText(el13::textIn(arguments, "text"));
            APP->event->setSelectedWidget(pane->say);
            NVGcontext* vg = APP->window->vg; // drawn here and thrown away: the trial's window may not be drawn at all
            DrawArgs args;
            args.vg = vg;
            args.clipBox = pane->say->box.zeroPos();
            nvgBeginFrame(vg, pane->say->box.size.x, pane->say->box.size.y, 1.0f);
            pane->say->drawLayer(args, 1);
            const int clicked = pane->say->getTextPosition(Vec(pane->say->box.size.x - 8.0f, pane->say->tall - 8.0f)); // the end of the last line shown
            nvgCancelFrame(vg);
            return json_pack("{s:i,s:i}", "top", pane->say->top, "clicked", clicked);
        }
        else if (button == "field")
            return json_pack("{s:i,s:f,s:f,s:f}", "rows", (int) pane->say->rows.size(), "tall", pane->say->box.size.y, "talk", pane->transcript->box.size.y, "wide",
                             box.size.x / RACK_GRID_WIDTH);
        else if (button == "types")
            typed(el13::textIn(arguments, "text"));
        else if (button == "widen")
        {
            const bool fits = setWide((int) value);
            return json_pack("{s:b,s:f}", "fits", fits ? 1 : 0, "wide", box.size.x / RACK_GRID_WIDTH);
        }
        else if (button == "chat")
        {
            json_t* lines = json_array();
            for (const el13::Chat::Line& l : chat.lines())
                json_array_append_new(lines, json_pack("{s:s,s:s,s:b}", "who", l.isPlayer ? "you" : "el13", "text", l.text.c_str(), "open", l.isOpen ? 1 : 0));
            return json_pack("{s:o,s:s,s:s}", "lines", lines, "doing", chat.doing().c_str(), "status", talkNow().c_str());
        }
        else if (button == "quit")
            APP->window->close();
        return json_object();
    }
#endif

    void openOrClose()
    {
        if (!mine()->isOpen)
            return server.stop();
        if (server.isRunning() || system::getTime() - lastTry < 3.0)
            return;
        lastTry = system::getTime();
        isTaken = !server.start(portToUse(), [this](const el13::Request& request) {
            try
            {
                if (request.path.compare(0, 6, "/chat/") == 0)
                    return talk(request);
                return el13::answer(request, [this](const std::string& name, json_t* arguments) { return run(name, arguments); },
                                    [this](const std::string& name) { onDesk([=] { client = name; return json_null(); }); });
            }
            catch (const el13::Refused& r) // a greeting while Rack is busy
            {
                el13::Response response;
                response.status = 503;
                response.body = "{\"error\": {\"code\": \"" + r.code + "\"}}";
                return response;
            }
        });
    }

    void step() override
    {
        ModuleWidget::step();
        if (!module)
            return;
        hands.self = module->id;
        hands.handsOff = mine()->handsOff;
        if (box.size.x != panelWide + shown() * RACK_GRID_WIDTH || grip->visible != chat.wasHeard()) // a companion has come, or an undo
        {
            const float before = box.size.x;
            place();
            if (box.size.x > before && !APP->scene->rack->requestModulePos(this, box.pos)) // something stands there by now
            {
                mine()->wide = 0;
                place();
            }
        }
        openOrClose();
        desk.work();
        for (const int p : { YES_PARAM, NO_PARAM, BACK_PARAM })
        {
            const bool isDown = module->params[p].getValue() > 0.5f;
            if (isDown && !isPressed[p])
                p == YES_PARAM ? yes() : p == NO_PARAM ? no() : back();
            isPressed[p] = isDown;
        }
        if (mode() != SUGGEST)
            no(); // a question that was open is not open any more
        show();
    }

    std::string talkNow() // what the talk is waiting for
    {
        const std::string doing = chat.doing();
        return !chat.isHeard()  ? (chat.isWaiting() ? "no companion is running: start el13-vcv" : "no companion")
             : !doing.empty()   ? doing
             : chat.isWaiting() ? "thinking" : "";
    }

    void show()
    {
        const bool isHere = system::getTime() - lastHeard < 30.0;
        display->who = !mine()->isOpen ? "closed to agents" : isTaken ? "port " + std::to_string(portToUse()) + " is taken"
                     : isHere          ? (client.empty() ? "an agent" : client) + " is here"
                                       : "waiting for an agent";
        display->title = asked ? "\"" + asked->title + "\"" : "";
        display->about = asked ? asked->outline.summary : said;
        display->names = asked ? asked->outline.names : "";
        display->ask = asked ? "YES or NO?" : "";
        yesKey->isLit = noKey->isLit = asked != nullptr;
        backKey->isLit = !hands.lastTitle().empty();
        pane->status = talkNow();
    }

    void appendContextMenu(ui::Menu* menu) override
    {
        El13Module* m = mine();
        const bool isNone = !APP->scene->rack->hasSelection();
        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuLabel(std::to_string(m->handsOff.size()) + " modules are hands off"));
        menu->addChild(createMenuItem("Hands off the selected modules", "", [=] {
            for (ModuleWidget* mw : APP->scene->rack->getSelected())
                m->handsOff.insert(mw->module->id);
        }, isNone));
        menu->addChild(createMenuItem("Allow the selected modules again", "", [=] {
            for (ModuleWidget* mw : APP->scene->rack->getSelected())
                m->handsOff.erase(mw->module->id);
        }, isNone));
        menu->addChild(createMenuItem("Allow all again", "", [=] { m->handsOff.clear(); }, m->handsOff.empty()));
        menu->addChild(new ui::MenuSeparator);
        if (chat.wasHeard())
            menu->addChild(createMenuItem(m->wide ? "Put the talk away" : "Open the talk", "", [=] { setWide(m->wide ? 0 : el13::kUsualChat); }));
        menu->addChild(createBoolPtrMenuItem("Answer agents on this computer", "", &m->isOpen));
        const std::string command = "claude mcp add --transport http el13 http://127.0.0.1:" + std::to_string(portToUse()) + "/mcp";
        menu->addChild(createMenuItem("Copy the command that connects Claude Code", "", [=] { glfwSetClipboardString(APP->window->win, command.c_str()); }));
    }
};

Model* modelEl13 = createModel<El13Module, El13Widget>("EL13");

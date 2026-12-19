// EL13: the panel, and who may do what. See docs/el13.md.
#include "plugin.hpp"

#include "el13/Hands.h"
#include "el13/Mcp.h"
#include "el13/Names.h"

#include <cstdlib>

using namespace rack;

namespace {

enum Mode { LISTEN, SUGGEST, BUILD };
enum ParamId { MODE_PARAM, YES_PARAM, NO_PARAM, BACK_PARAM, NUM_PARAMS };
enum LightId { YES_LIGHT, NO_LIGHT, BACK_LIGHT, NUM_LIGHTS };

const int kPort = 5813;

int portToUse() // a trial uses another, beside the player's own Rack
{
    const char* wanted = std::getenv("EL13_PORT");
    return wanted ? std::atoi(wanted) : kPort;
}

const NVGcolor kIvory = nvgRGB(0xf4, 0xf2, 0xed), kQuiet = nvgRGB(0x8a, 0x86, 0x9c), kViolet = nvgRGB(0xa8, 0x7c, 0xff), kBlue = nvgRGB(0x36, 0xd9, 0xff);

} // namespace

struct El13Module : Module
{
    std::set<int64_t> handsOff;
    bool isOpen = true; // whether it answers agents

    El13Module()
    {
        config(NUM_PARAMS, 0, 0, NUM_LIGHTS);
        configSwitch(MODE_PARAM, 0.0f, 2.0f, 1.0f, "Mode", { "Listen: it only looks", "Suggest: it asks first", "Build: it goes ahead" });
        configButton(YES_PARAM, "Yes, do it");
        configButton(NO_PARAM, "No");
        configButton(BACK_PARAM, "Take back its last piece of work");
        getParamQuantity(MODE_PARAM)->randomizeEnabled = false;
    }

    json_t* dataToJson() override
    {
        json_t* marked = json_array();
        for (const int64_t id : handsOff)
            json_array_append_new(marked, json_integer(id));
        return json_pack("{s:b,s:o}", "open", isOpen ? 1 : 0, "handsOff", marked);
    }

    void dataFromJson(json_t* root) override
    {
        if (json_t* open = json_object_get(root, "open"))
            isOpen = json_is_true(open);
        handsOff.clear();
        std::size_t i;
        json_t* id;
        json_array_foreach(json_object_get(root, "handsOff"), i, id)
            handsOff.insert(json_integer_value(id));
    }
};

// A few lines of light on black glass: the mode, who is here, and what is going on. In the browser it shows an example.
struct El13Display : widget::Widget
{
    std::string mode = "SUGGEST", who = "waiting for an agent", title = "\"a soft pad\"", about = "4 new modules, 5 cables", ask = "YES or NO?";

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
        if (layer == 1)
            if (std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf")))
            {
                nvgSave(args.vg);
                nvgFontFaceId(args.vg, font->handle);
                nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
                write(args, 16.0f, mode, 12.0f, kBlue);
                write(args, 30.0f, who, 10.5f, kQuiet);
                write(args, 52.0f, title, 13.0f, kIvory);
                write(args, 67.0f, about, 10.5f, title.empty() ? kQuiet : kIvory);
                write(args, 88.0f, ask, 12.0f, kViolet);
                nvgRestore(args.vg);
            }
        Widget::drawLayer(args, layer);
    }
};

struct El13Widget : ModuleWidget
{
    struct Suggestion // a plan that the player has been asked about
    {
        int number;
        el13::Json request;
        std::string title, about;
    };

    El13Display* display;
    el13::Desk desk;
    el13::Server server;
    el13::Hands hands;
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
        display = createWidget<El13Display>(mm2px(Vec(4.0f, 18.0f)));
        display->box.size = mm2px(Vec(52.96f, 33.0f));
        addChild(display);
        addParam(createParamCentered<CKSSThreeHorizontal>(mm2px(Vec(30.48f, 64.0f)), module, MODE_PARAM));
        addParam(createLightParamCentered<VCVLightBezel<BlueLight>>(mm2px(Vec(17.0f, 82.0f)), module, YES_PARAM, YES_LIGHT));
        addParam(createLightParamCentered<VCVLightBezel<BlueLight>>(mm2px(Vec(43.96f, 82.0f)), module, NO_PARAM, NO_LIGHT));
        addParam(createLightParamCentered<VCVLightBezel<BlueLight>>(mm2px(Vec(30.48f, 101.0f)), module, BACK_PARAM, BACK_LIGHT));
    }

    ~El13Widget() override
    {
        desk.close(); // lets go of who waits, before the connections are closed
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
        throw el13::Refused { "no-tool", "", "There is no tool " + name + ". There is: look, find_modules, describe_module, apply, decision, take_back" };
    }

    el13::Json onDesk(el13::Desk::Work work)
    {
        return desk.ask([=] {
            lastHeard = system::getTime();
            return work();
        });
    }

    // -- in Rack's window --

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
        const std::string about = hands.check(request), title = json_string_value(json_object_get(request, "title"));
        if (asked)
            decide("replaced");
        asked.reset(new Suggestion { ++lastNumber, el13::Json(json_deep_copy(request)), title, about });
        return json_pack("{s:s,s:i,s:s,s:s}", "state", "waiting", "plan", lastNumber, "would_do", about.c_str(), "note",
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

    void show()
    {
        static const char* const names[] = { "LISTEN", "SUGGEST", "BUILD" };
        const bool isHere = system::getTime() - lastHeard < 30.0;
        display->mode = names[mode()];
        display->who = !mine()->isOpen ? "closed to agents" : isTaken ? "port " + std::to_string(portToUse()) + " is taken"
                     : isHere          ? (client.empty() ? "an agent" : client) + " is here"
                                       : "waiting for an agent";
        display->title = asked ? "\"" + asked->title + "\"" : "";
        display->about = asked ? asked->about : said;
        display->ask = asked ? "YES or NO?" : "";
        module->lights[YES_LIGHT].setBrightness(asked ? 1.0f : 0.0f);
        module->lights[NO_LIGHT].setBrightness(asked ? 1.0f : 0.0f);
        module->lights[BACK_LIGHT].setBrightness(hands.lastTitle().empty() ? 0.0f : 0.35f);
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
        menu->addChild(createBoolPtrMenuItem("Answer agents on this computer", "", &m->isOpen));
        const std::string command = "claude mcp add --transport http el13 http://127.0.0.1:" + std::to_string(portToUse()) + "/mcp";
        menu->addChild(createMenuItem("Copy the command that connects Claude Code", "", [=] { glfwSetClipboardString(APP->window->win, command.c_str()); }));
    }
};

Model* modelEl13 = createModel<El13Module, El13Widget>("EL13");

// A rough prototype, to find out whether a whole idea can be placed neatly and undone in one step.
// It reads requests from el13/request.json in Rack's user folder and answers in el13/answer.json.
// The real one speaks HTTP: see docs/el13.md.
#include "plugin.hpp"

#include <algorithm>
#include <map>

using namespace rack;

namespace {

const float kRowHeight = RACK_GRID_HEIGHT;
const float kWidestRow = 140 * RACK_GRID_WIDTH;

NVGcolor colourOf(const std::string& kind)
{
    static const std::map<std::string, const char*> all = { { "audio", "#f3374b" }, { "timing", "#ffb437" }, { "pitch", "#00b56e" },
                                                            { "control", "#3695ef" }, { "send", "#8b4ade" } };
    const auto it = all.find(kind);
    return color::fromHexString(it == all.end() ? "#ffffff" : it->second);
}

struct Refused
{
    std::string where, why;
};

std::string textOf(json_t* object, const char* key)
{
    const char* s = json_string_value(json_object_get(object, key));
    return s ? s : "";
}

// Finds a knob or a socket by its name, whole and without regard to case; a number is taken as its id.
template <typename Info>
int find(const std::vector<Info*>& all, const std::string& name, const std::string& where)
{
    if (!name.empty() && std::all_of(name.begin(), name.end(), ::isdigit))
    {
        const int id = std::atoi(name.c_str());
        if (id < (int) all.size())
            return id;
    }
    std::string names;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (!all[i])
            continue;
        if (string::lowercase(all[i]->name) == string::lowercase(name))
            return (int) i;
        names += (names.empty() ? "" : ", ") + all[i]->name;
    }
    throw Refused { where, "no \"" + name + "\" here. There is: " + names };
}

struct Made
{
    std::string as;
    Module* module;
    int layer;
    ModuleWidget* widget; // only once the whole idea is known to be right
};

struct Wire
{
    Module *from, *to;
    int output, input;
    std::string kind;
};

// The modules of one idea until they are in the rack. Any that never got there are deleted. They have no widget until
// then: Rack stops when a widget is deleted whose module is not in the engine.
struct Idea
{
    std::vector<Made> made;
    std::vector<Wire> wires;
    bool isPlaced = false;
    ~Idea()
    {
        if (!isPlaced)
            for (auto& m : made)
                delete m.module;
    }
    Made* named(const std::string& as)
    {
        for (auto& m : made)
            if (m.as == as)
                return &m;
        return nullptr;
    }
};

} // namespace

struct El13Module : Module
{
    std::vector<int64_t> lastIdea;
    El13Module() { config(0, 0, 0, 0); }
};

struct El13Widget : ModuleWidget
{
    int untilLook = 0;

    explicit El13Widget(El13Module* module)
    {
        setModule(module);
        box.size = Vec(8 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT);
    }

    void draw(const DrawArgs& args) override
    {
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0, 0, box.size.x, box.size.y);
        nvgFillColor(args.vg, nvgRGB(0x08, 0x08, 0x0d));
        nvgFill(args.vg);
        ModuleWidget::draw(args);
    }

    void step() override
    {
        ModuleWidget::step();
        if (!module || ++untilLook < 6)
            return;
        untilLook = 0;
        const std::string folder = asset::user("el13"), request = folder + "/request.json";
        if (!system::isFile(request))
            return;
        json_error_t error;
        json_t* root = json_load_file(request.c_str(), 0, &error);
        system::remove(request);
        json_t* answer = json_object();
        try
        {
            if (!root)
                throw Refused { "", std::string("not JSON: ") + error.text };
            handle(root, answer);
            json_object_set_new(answer, "ok", json_true());
        }
        catch (const Refused& r)
        {
            json_object_set_new(answer, "ok", json_false());
            json_object_set_new(answer, "where", json_string(r.where.c_str()));
            json_object_set_new(answer, "why", json_string(r.why.c_str()));
        }
        json_decref(root);
        json_dump_file(answer, (folder + "/answer.tmp").c_str(), JSON_INDENT(1));
        json_decref(answer);
        system::rename(folder + "/answer.tmp", folder + "/answer.json");
    }

    void handle(json_t* root, json_t* answer)
    {
        const std::string what = textOf(root, "do");
        if (what == "build")
            build(root, answer);
        else if (what == "take back")
            takeBack();
        else if (what == "undo")
            APP->history->undo();
        else if (what == "redo")
            APP->history->redo();
        else if (what == "look")
            look(answer);
        else if (what == "quit")
            APP->window->close();
        else
            throw Refused { "do", "unknown: " + what };
    }

    void build(json_t* root, json_t* answer)
    {
        Idea idea;
        std::size_t i;
        json_t* item;

        // Everything is made and checked outside the rack first, so that a mistake changes nothing.
        json_array_foreach(json_object_get(root, "modules"), i, item)
        {
            const std::string where = "modules[" + std::to_string(i) + "]";
            plugin::Model* model = plugin::getModel(textOf(item, "plugin"), textOf(item, "model"));
            if (!model)
                throw Refused { where, "no module " + textOf(item, "plugin") + "/" + textOf(item, "model") };
            if (textOf(item, "as").empty() || idea.named(textOf(item, "as")))
                throw Refused { where + ".as", "needs a name of its own" };
            Module* m = model->createModule();
            idea.made.push_back({ textOf(item, "as"), m, 0, nullptr });
            const char* name;
            json_t* value;
            json_object_foreach(json_object_get(item, "params"), name, value)
            {
                const int id = find(m->paramQuantities, name, where + ".params");
                ParamQuantity* q = m->paramQuantities[id];
                const float v = json_number_value(value);
                if (!json_is_number(value) || v < q->getMinValue() || v > q->getMaxValue())
                    throw Refused { where + ".params." + name, "takes a number from " + std::to_string(q->getMinValue()) + " to " + std::to_string(q->getMaxValue()) };
                m->params[id].setValue(v);
            }
        }
        json_array_foreach(json_object_get(root, "cables"), i, item)
        {
            const std::string where = "cables[" + std::to_string(i) + "]";
            Wire w;
            std::string socket;
            w.from = end(idea, textOf(item, "from"), where + ".from", socket);
            w.output = find(w.from->outputInfos, socket, where + ".from");
            w.to = end(idea, textOf(item, "to"), where + ".to", socket);
            w.input = find(w.to->inputInfos, socket, where + ".to");
            w.kind = textOf(item, "kind");
            idea.wires.push_back(w);
        }
        idea.isPlaced = true; // from here on nothing can be refused
        for (auto& m : idea.made)
            m.widget = m.module->model->createModuleWidget(m.module);
        arrange(idea);

        auto* step = new history::ComplexAction;
        step->name = "EL13: " + textOf(root, "title");
        auto* mine = static_cast<El13Module*>(module);
        const bool isMine = textOf(root, "by") != "player"; // the trial plays the player too
        if (isMine)
            mine->lastIdea.clear();
        json_t* ids = json_object();
        for (auto& m : idea.made)
        {
            APP->engine->addModule(m.widget->module);
            const Vec pos = m.widget->box.pos;
            APP->scene->rack->addModule(m.widget);
            APP->scene->rack->setModulePosForce(m.widget, pos);
            auto* h = new history::ModuleAdd;
            h->setModule(m.widget);
            step->push(h);
            if (isMine)
                mine->lastIdea.push_back(m.widget->module->id);
            json_object_set_new(ids, m.as.c_str(), json_integer(m.widget->module->id));
        }
        for (auto& w : idea.wires)
        {
            auto* cable = new engine::Cable;
            cable->outputModule = w.from;
            cable->outputId = w.output;
            cable->inputModule = w.to;
            cable->inputId = w.input;
            APP->engine->addCable(cable);
            auto* cw = new CableWidget;
            cw->color = colourOf(w.kind);
            cw->setCable(cable);
            APP->scene->rack->addCable(cw);
            auto* h = new history::CableAdd;
            h->setCable(cw);
            step->push(h);
        }
        APP->history->push(step);
        json_object_set_new(answer, "ids", ids);
    }

    // "osc.Sine", or "#123.Sine" for a module that is in the rack already.
    Module* end(Idea& idea, const std::string& text, const std::string& where, std::string& socket)
    {
        const std::size_t dot = text.find('.');
        if (dot == std::string::npos)
            throw Refused { where, "write it as module.socket" };
        const std::string who = text.substr(0, dot);
        socket = text.substr(dot + 1);
        if (who[0] == '#')
        {
            if (ModuleWidget* mw = APP->scene->rack->getModule(std::strtoll(who.c_str() + 1, nullptr, 10)))
                return mw->module;
        }
        else if (Made* m = idea.named(who))
            return m->module;
        throw Refused { where, "no module " + who };
    }

    // In the order of the signal, from the left, in rows below everything that is there.
    void arrange(Idea& idea)
    {
        const auto layerOf = [&](Module* wanted) -> int* {
            for (auto& m : idea.made)
                if (m.module == wanted)
                    return &m.layer;
            return nullptr;
        };
        for (std::size_t round = 0; round < idea.made.size(); ++round) // a loop of cables stops here too
            for (auto& w : idea.wires)
            {
                int *from = layerOf(w.from), *to = layerOf(w.to);
                if (from && to && from != to && *to <= *from && *from + 1 < (int) idea.made.size())
                    *to = *from + 1;
            }
        std::stable_sort(idea.made.begin(), idea.made.end(), [](const Made& a, const Made& b) { return a.layer < b.layer; });

        float left = INFINITY, bottom = -INFINITY;
        for (ModuleWidget* mw : APP->scene->rack->getModules())
        {
            left = std::min(left, mw->box.pos.x);
            bottom = std::max(bottom, mw->box.pos.y + kRowHeight);
        }
        Vec at(left, bottom);
        for (auto& m : idea.made)
        {
            if (at.x > left && at.x + m.widget->box.size.x > left + kWidestRow)
                at = Vec(left, at.y + kRowHeight);
            m.widget->box.pos = at;
            at.x += m.widget->box.size.x;
        }
    }

    // Removes the last idea and whatever is plugged into it, and leaves everything else. It can be undone like any change.
    void takeBack()
    {
        auto* mine = static_cast<El13Module*>(module);
        auto* step = new history::ComplexAction;
        step->name = "EL13: take back";
        for (const int64_t id : mine->lastIdea)
        {
            ModuleWidget* mw = APP->scene->rack->getModule(id);
            if (!mw)
                continue; // the player has removed it
            for (CableWidget* cw : APP->scene->rack->getCompleteCables())
                if (cw->getCable()->inputModule->id == id || cw->getCable()->outputModule->id == id)
                {
                    auto* h = new history::CableRemove;
                    h->setCable(cw);
                    step->push(h);
                    APP->scene->rack->removeCable(cw);
                    delete cw;
                }
            auto* h = new history::ModuleRemove;
            h->setModule(mw);
            step->push(h);
            APP->scene->rack->removeModule(mw);
            delete mw;
        }
        mine->lastIdea.clear();
        if (step->isEmpty())
        {
            delete step;
            throw Refused { "", "nothing to take back" };
        }
        APP->history->push(step);
    }

    void look(json_t* answer)
    {
        json_t* modules = json_array();
        for (ModuleWidget* mw : APP->scene->rack->getModules())
        {
            json_t* params = json_array();
            for (auto& p : mw->module->params)
                json_array_append_new(params, json_real(p.getValue()));
            json_array_append_new(modules, json_pack("{s:I,s:s,s:f,s:f,s:f,s:b,s:o}", "id", (json_int_t) mw->module->id, "model", mw->model->slug.c_str(),
                                                    "hp", (mw->box.pos.x - RACK_OFFSET.x) / RACK_GRID_WIDTH, "row", (mw->box.pos.y - RACK_OFFSET.y) / kRowHeight,
                                                    "wide", mw->box.size.x / RACK_GRID_WIDTH, "selected", APP->scene->rack->isSelected(mw), "params", params));
        }
        json_t* cables = json_array();
        for (CableWidget* cw : APP->scene->rack->getCompleteCables())
        {
            engine::Cable* c = cw->getCable();
            json_array_append_new(cables, json_pack("{s:I,s:I,s:i,s:I,s:i,s:s}", "id", (json_int_t) c->id, "from", (json_int_t) c->outputModule->id, "output", c->outputId,
                                                    "to", (json_int_t) c->inputModule->id, "input", c->inputId, "colour", color::toHexString(cw->color).c_str()));
        }
        json_object_set_new(answer, "modules", modules);
        json_object_set_new(answer, "cables", cables);
        json_object_set_new(answer, "undo", json_string(APP->history->canUndo() ? APP->history->getUndoName().c_str() : ""));
        json_object_set_new(answer, "redo", json_string(APP->history->canRedo() ? APP->history->getRedoName().c_str() : ""));
    }
};

Model* modelEl13 = createModel<El13Module, El13Widget>("EL13");

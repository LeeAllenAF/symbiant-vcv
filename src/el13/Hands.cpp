#include "Hands.h"
#include "Names.h"

using namespace rack;

namespace el13 {

namespace {

const float kWidestRow = 140 * RACK_GRID_WIDTH;
const std::size_t kMostPieces = 32;

std::string at(const std::string& where, std::size_t i) { return where + "[" + std::to_string(i) + "]"; }

float knobValue(json_t* value, ParamQuantity* q, const std::string& where)
{
    const float v = json_number_value(value);
    if (!json_is_number(value) || v < q->getMinValue() || v > q->getMaxValue())
        throw Refused { "out-of-range", where, string::f("takes a number from %g to %g", q->getMinValue(), q->getMaxValue()) };
    return q->snapEnabled ? std::round(v) : v;
}

std::vector<CableWidget*> cablesInto(Module* m, int input)
{
    std::vector<CableWidget*> all;
    for (CableWidget* cw : APP->scene->rack->getCompleteCables())
        if (cw->getCable()->inputModule == m && cw->getCable()->inputId == input)
            all.push_back(cw);
    return all;
}

bool isExpander(ModuleWidget* mw)
{
    static const int tag = tag::findId("Expander");
    const auto& tags = mw->model->tagIds;
    return std::find(tags.begin(), tags.end(), tag) != tags.end();
}

// Rack finds out anew who stands beside whom.
void settle(ModuleWidget* mw) { APP->scene->rack->requestModulePos(mw, mw->box.pos); }

// Each of these does one thing to the patch, and notes it in a step of Rack's undo.
void pull(history::ComplexAction* step, CableWidget* cw)
{
    auto* h = new history::CableRemove;
    h->setCable(cw);
    step->push(h);
    APP->scene->rack->removeCable(cw);
    delete cw;
}

void takeOut(history::ComplexAction* step, ModuleWidget* mw) // its cables first
{
    auto* h = new history::ModuleRemove;
    h->setModule(mw);
    step->push(h);
    APP->scene->rack->removeModule(mw);
    delete mw;
}

void turn(history::ComplexAction* step, Module* m, int param, float value)
{
    auto* h = new history::ParamChange;
    h->moduleId = m->id;
    h->paramId = param;
    h->oldValue = APP->engine->getParamValue(m, param);
    h->newValue = value;
    step->push(h);
    APP->engine->setParamValue(m, param, value);
}

void bypass(history::ComplexAction* step, Module* m, bool on)
{
    auto* h = new history::ModuleBypass;
    h->moduleId = m->id;
    h->bypassed = on;
    step->push(h);
    APP->engine->bypassModule(m, on);
}

void move(history::ComplexAction* step, ModuleWidget* mw, Vec to)
{
    auto* h = new history::ModuleMove;
    h->moduleId = mw->module->id;
    h->oldPos = mw->box.pos;
    h->newPos = to;
    step->push(h);
    mw->box.pos = to;
}

void restate(history::ComplexAction* step, Module* m, json_t* data) // the knobs stay as they are
{
    auto* h = new history::ModuleChange;
    h->moduleId = m->id;
    h->oldModuleJ = APP->engine->moduleToJson(m);
    h->newModuleJ = json_deep_copy(h->oldModuleJ);
    json_object_set(h->newModuleJ, "data", data);
    step->push(h);
    APP->engine->moduleFromJson(m, h->newModuleJ);
}

} // namespace

// A request, read and found to be right. New modules have no widget until everything is known to be right: Rack stops when a
// widget is deleted whose module is not in the engine.
struct Hands::Plan
{
    struct New
    {
        std::string as;
        Module* module;
        ModuleWidget* widget;
    };
    struct Wire
    {
        Module *from, *to;
        int output, input;
        std::string kind;
    };
    struct Turn
    {
        Module* module;
        int param;
        float value;
    };
    std::string title;
    std::vector<New> added;
    std::vector<Wire> wires;
    std::vector<Turn> turns;
    std::vector<std::pair<Module*, json_t*>> states; // borrowed from the request
    std::vector<CableWidget*> unplug;
    std::vector<ModuleWidget*> remove, tidy;
    std::vector<std::pair<Module*, bool>> bypass;
    std::map<ModuleWidget*, Vec> places;
    bool isInRack = false;

    ~Plan()
    {
        if (!isInRack)
            for (auto& n : added)
                delete n.module;
    }
    bool takesOut(Module* m) const
    {
        return std::any_of(remove.begin(), remove.end(), [m](ModuleWidget* w) { return w->module == m; });
    }
    bool unplugs(CableWidget* cw) const { return std::find(unplug.begin(), unplug.end(), cw) != unplug.end(); }
    void pullOut(CableWidget* cw)
    {
        if (!unplugs(cw))
            unplug.push_back(cw);
    }
    std::string summary() const
    {
        std::string s;
        const auto say = [&s](std::size_t n, const char* one, const char* many) {
            if (n)
                s += (s.empty() ? "" : ", ") + std::to_string(n) + " " + (n == 1 ? one : many);
        };
        say(added.size(), "new module", "new modules");
        say(wires.size(), "cable", "cables");
        say(turns.size(), "knob", "knobs");
        say(states.size(), "inner setting", "inner settings");
        say(unplug.size(), "cable out", "cables out");
        say(remove.size(), "module out", "modules out");
        say(bypass.size(), "bypass", "bypasses");
        say(tidy.size(), "module tidied", "modules tidied");
        return s;
    }
};

void Hands::read(Plan& plan, json_t* request) const
{
    only(request, "", { "title", "modules", "cables", "set", "state", "unplug", "remove", "bypass", "tidy" });
    plan.title = textIn(request, "title");
    if (plan.title.empty())
        throw Refused { "bad-request", "title", "say in a few words what this is" };

    const auto mayTouch = [this](ModuleWidget* mw, const std::string& where) {
        if (mw->module->id == self)
            throw Refused { "hands-off", where, "this is EL13 itself" };
        if (handsOff.count(mw->module->id))
            throw Refused { "hands-off", where, "the person has marked " + mw->model->getFullName() + " " + idText(mw->module->id) + " as hands off" };
        return mw;
    };

    std::size_t i;
    json_t* item;
    json_array_foreach(listIn(request, "remove"), i, item)
    {
        const std::string who = json_is_string(item) ? json_string_value(item) : "";
        ModuleWidget* mw = mayTouch(moduleIn(who, at("remove", i)), at("remove", i));
        if (!plan.takesOut(mw->module))
            plan.remove.push_back(mw);
    }
    const auto inPatch = [&](const std::string& who, const std::string& where) {
        ModuleWidget* mw = moduleIn(who, where);
        if (plan.takesOut(mw->module))
            throw Refused { "bad-request", where, "this request removes " + who };
        return mw;
    };
    const auto eachKnob = [](json_t* knobs, Module* m, const std::string& where, const std::function<void(int, float)>& use) {
        const char* name;
        json_t* value;
        json_object_foreach(knobs, name, value)
        {
            const int id = find(m->paramQuantities, name, where, "knob");
            use(id, knobValue(value, m->paramQuantities[id], where + "." + name));
        }
    };

    json_array_foreach(listIn(request, "modules"), i, item)
    {
        const std::string where = at("modules", i), as = textIn(item, "as");
        only(item, where, { "as", "plugin", "model", "set", "state" });
        if (as.empty() || as.find_first_of("#.") != std::string::npos
            || std::any_of(plan.added.begin(), plan.added.end(), [&](const Plan::New& n) { return n.as == as; }))
            throw Refused { "bad-request", where + ".as", "needs a name of its own, without # or a dot" };
        Module* m = modelIn(item, where)->createModule();
        plan.added.push_back({ as, m, nullptr });
        if (json_t* state = json_object_get(item, "state"))
            m->dataFromJson(state);
        eachKnob(json_object_get(item, "set"), m, where + ".set", [m](int id, float v) { m->params[id].setValue(v); });
    }
    json_array_foreach(listIn(request, "set"), i, item)
    {
        const std::string where = at("set", i);
        only(item, where, { "module", "knobs" });
        Module* m = mayTouch(inPatch(textIn(item, "module"), where + ".module"), where)->module;
        eachKnob(json_object_get(item, "knobs"), m, where + ".knobs", [&plan, m](int id, float v) { plan.turns.push_back({ m, id, v }); });
    }
    json_array_foreach(listIn(request, "state"), i, item)
    {
        const std::string where = at("state", i);
        only(item, where, { "module", "state" });
        Module* m = mayTouch(inPatch(textIn(item, "module"), where + ".module"), where)->module;
        if (!json_is_object(json_object_get(item, "state")))
            throw Refused { "bad-request", where + ".state", "this is an object, as look shows it" };
        plan.states.push_back({ m, json_object_get(item, "state") });
    }
    json_array_foreach(listIn(request, "bypass"), i, item)
    {
        const std::string where = at("bypass", i);
        only(item, where, { "module", "on" });
        Module* m = mayTouch(inPatch(textIn(item, "module"), where + ".module"), where)->module;
        if (!json_is_boolean(json_object_get(item, "on")))
            throw Refused { "bad-request", where + ".on", "true or false" };
        if (m->isBypassed() != json_is_true(json_object_get(item, "on")))
            plan.bypass.push_back({ m, json_is_true(json_object_get(item, "on")) });
    }

    const auto end = [&](const std::string& whole, const std::string& where, std::string& socket) -> Module* {
        const std::size_t dot = whole.find('.');
        if (dot == std::string::npos)
            throw Refused { "bad-request", where, "write it as module.socket, such as osc.Sine or #12.Left" };
        const std::string who = whole.substr(0, dot);
        socket = whole.substr(dot + 1);
        for (auto& n : plan.added)
            if (n.as == who)
                return n.module;
        return inPatch(who, where)->module;
    };
    const auto isNew = [&plan](Module* m) {
        return std::any_of(plan.added.begin(), plan.added.end(), [m](const Plan::New& n) { return n.module == m; });
    };
    json_array_foreach(listIn(request, "unplug"), i, item)
    {
        const std::string where = at("unplug", i);
        only(item, where, { "to", "from" });
        std::string socket;
        Module* to = end(textIn(item, "to"), where + ".to", socket);
        const int input = find(to->inputInfos, socket, where + ".to", "input");
        if (!isNew(to))
            mayTouch(APP->scene->rack->getModule(to->id), where + ".to");
        Module* from = nullptr;
        int output = -1;
        if (json_object_get(item, "from"))
        {
            from = end(textIn(item, "from"), where + ".from", socket);
            output = find(from->outputInfos, socket, where + ".from", "output");
        }
        bool isFound = false;
        for (CableWidget* cw : cablesInto(to, input))
            if (!from || (cw->getCable()->outputModule == from && cw->getCable()->outputId == output))
            {
                plan.pullOut(cw);
                isFound = true;
            }
        if (!isFound)
            throw Refused { "no-such-cable", where, "nothing like that is plugged in there" };
    }
    for (ModuleWidget* mw : plan.remove)
        for (CableWidget* cw : APP->scene->rack->getCompleteCables())
            if (cw->getCable()->inputModule == mw->module || cw->getCable()->outputModule == mw->module)
                plan.pullOut(cw);
    json_array_foreach(listIn(request, "cables"), i, item)
    {
        const std::string where = at("cables", i);
        only(item, where, { "from", "to", "kind", "if_taken" });
        Plan::Wire w;
        std::string socket;
        w.from = end(textIn(item, "from"), where + ".from", socket);
        w.output = find(w.from->outputInfos, socket, where + ".from", "output");
        w.to = end(textIn(item, "to"), where + ".to", socket);
        w.input = find(w.to->inputInfos, socket, where + ".to", "input");
        w.kind = textIn(item, "kind");
        if (!colours().count(w.kind))
            throw Refused { "bad-request", where + ".kind", "one of audio, timing, pitch, control, send" };
        if (!isNew(w.to) && w.to->id != self) // its own inputs are its ears
            mayTouch(APP->scene->rack->getModule(w.to->id), where + ".to"); // listening to what is hands off is fine, feeding it is not
        const std::string ifTaken = textIn(item, "if_taken");
        if (!ifTaken.empty() && ifTaken != "refuse" && ifTaken != "replace" && ifTaken != "add")
            throw Refused { "bad-request", where + ".if_taken", "one of refuse, replace, add" };
        if (ifTaken != "add")
        {
            if (std::any_of(plan.wires.begin(), plan.wires.end(), [&](const Plan::Wire& o) { return o.to == w.to && o.input == w.input; }))
                throw Refused { "taken", where + ".to", "this request plugs two cables in here. Say if_taken: add if you mean it" };
            for (CableWidget* cw : cablesInto(w.to, w.input))
                if (!plan.unplugs(cw))
                {
                    if (ifTaken != "replace")
                        throw Refused { "taken", where + ".to", "a cable is plugged in here already. Say if_taken: replace, or add to have both" };
                    plan.pullOut(cw);
                }
        }
        plan.wires.push_back(w);
    }
    json_array_foreach(listIn(request, "tidy"), i, item)
    {
        const std::string who = json_is_string(item) ? json_string_value(item) : "";
        const auto add = [&plan](ModuleWidget* mw) {
            if (std::find(plan.tidy.begin(), plan.tidy.end(), mw) == plan.tidy.end())
                plan.tidy.push_back(mw);
        };
        if (who != "all")
            add(mayTouch(inPatch(who, at("tidy", i)), at("tidy", i)));
        else
            for (ModuleWidget* mw : APP->scene->rack->getModules())
                if (mw->module->id != self && !handsOff.count(mw->module->id) && !plan.takesOut(mw->module))
                    add(mw);
    }
    if (plan.summary().empty())
        throw Refused { "empty", "", "this would change nothing" };
}

Hands::Outline Hands::check(json_t* request) const
{
    Plan plan;
    read(plan, request);
    Outline o { plan.summary(), "" };
    for (auto& n : plan.added)
        o.names += (o.names.empty() ? "" : ", ") + n.module->model->name;
    return o;
}

// Places modules in the order of the signal, from the left, in rows that are free. Expanders stay with what they expand.
void Hands::arrange(Plan& plan) const
{
    std::sort(plan.tidy.begin(), plan.tidy.end(), [](ModuleWidget* a, ModuleWidget* b) {
        return a->box.pos.y != b->box.pos.y ? a->box.pos.y < b->box.pos.y : a->box.pos.x < b->box.pos.x;
    });
    std::vector<ModuleWidget*> all = plan.tidy;
    for (auto& n : plan.added)
        all.push_back(n.widget);
    if (all.empty())
        return;

    struct Unit // what moves as one
    {
        std::vector<ModuleWidget*> widgets;
        float width = 0.0f;
        int layer = 0;
        bool isOpen = false, isClosed = false, isFed = false; // while the signal is followed
        std::vector<int> next;
    };
    std::vector<Unit> units;
    std::map<Module*, int> unitOf;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        ModuleWidget *mw = all[i], *last = i > 0 && i < plan.tidy.size() ? all[i - 1] : nullptr;
        const bool isGlued = last && last->box.getTopRight().minus(mw->box.pos).norm() < 1.0f && last->model->plugin == mw->model->plugin
                          && (isExpander(mw) || isExpander(last));
        if (!isGlued)
            units.push_back(Unit());
        units.back().widgets.push_back(mw);
        units.back().width += mw->box.size.x;
        unitOf[mw->module] = (int) units.size() - 1;
    }
    const auto join = [&](Module* from, Module* to) {
        const auto a = unitOf.find(from), b = unitOf.find(to);
        if (a == unitOf.end() || b == unitOf.end() || a->second == b->second)
            return;
        units[a->second].next.push_back(b->second);
        units[b->second].isFed = true;
    };
    for (CableWidget* cw : APP->scene->rack->getCompleteCables())
        if (!plan.unplugs(cw))
            join(cw->getCable()->outputModule, cw->getCable()->inputModule);
    for (auto& w : plan.wires)
        join(w.from, w.to);

    // The longest way from a source says how far right a unit stands. A cable that leads back to where the signal came from,
    // as an effect's return does, does not count.
    std::vector<int> order; // the last first
    std::vector<std::pair<int, int>> forward;
    std::function<void(int)> follow = [&](int u) {
        units[u].isOpen = true;
        for (const int v : units[u].next)
        {
            if (units[v].isOpen)
                continue;
            forward.push_back({ u, v });
            if (!units[v].isClosed)
                follow(v);
        }
        units[u].isOpen = false;
        units[u].isClosed = true;
        order.push_back(u);
    };
    for (const bool onlySources : { true, false })
        for (int u = 0; u < (int) units.size(); ++u)
            if (!units[u].isClosed && !(onlySources && units[u].isFed))
                follow(u);
    for (auto u = order.rbegin(); u != order.rend(); ++u)
        for (auto& f : forward)
            if (f.first == *u)
                units[f.second].layer = std::max(units[f.second].layer, units[*u].layer + 1);
    std::stable_sort(units.begin(), units.end(), [](const Unit& a, const Unit& b) { return a.layer < b.layer; });

    float left = INFINITY, top = INFINITY, below = -INFINITY;
    for (ModuleWidget* mw : APP->scene->rack->getModules())
    {
        if (plan.takesOut(mw->module))
            continue;
        left = std::min(left, mw->box.pos.x);
        top = std::min(top, mw->box.pos.y);
        if (std::find(all.begin(), all.end(), mw) == all.end())
            below = std::max(below, mw->box.pos.y + RACK_GRID_HEIGHT);
    }
    const Vec start(left, std::isinf(below) ? top : below);
    Vec place = start;
    for (auto& u : units)
    {
        if (place.x > start.x && place.x + u.width > start.x + kWidestRow)
            place = Vec(start.x, place.y + RACK_GRID_HEIGHT);
        for (ModuleWidget* mw : u.widgets)
        {
            plan.places[mw] = place;
            place.x += mw->box.size.x;
        }
    }
}

json_t* Hands::apply(json_t* request)
{
    Plan plan;
    read(plan, request);
    plan.isInRack = true; // from here on nothing can be refused
    for (auto& n : plan.added)
        n.widget = n.module->model->createModuleWidget(n.module);
    arrange(plan);
    const std::string summary = plan.summary();

    Piece piece;
    piece.title = plan.title;
    auto* step = new history::ComplexAction;
    step->name = "EL13: " + plan.title;
    const auto note = [&piece](Done::Kind kind, int64_t id) -> Done& {
        piece.done.push_back(Done());
        piece.done.back().kind = kind;
        piece.done.back().id = id;
        return piece.done.back();
    };

    for (CableWidget* cw : plan.unplug)
    {
        auto* again = new history::CableAdd;
        again->setCable(cw);
        note(Done::unplugged, cw->getCable()->id).again.reset(again);
        pull(step, cw);
    }
    for (ModuleWidget* mw : plan.remove)
    {
        auto* again = new history::ModuleAdd;
        again->setModule(mw);
        note(Done::removed, mw->module->id).again.reset(again);
        takeOut(step, mw);
    }
    for (auto& t : plan.turns)
    {
        Done& d = note(Done::turned, t.module->id);
        d.param = t.param;
        d.before = APP->engine->getParamValue(t.module, t.param);
        d.after = t.value;
        turn(step, t.module, t.param, t.value);
    }
    for (auto& s : plan.states)
    {
        Json whole(APP->engine->moduleToJson(s.first));
        json_t* data = json_object_get(whole.get(), "data");
        note(Done::stated, s.first->id).state = std::shared_ptr<json_t>(data ? json_deep_copy(data) : json_object(), [](json_t* j) { json_decref(j); });
        Json changed(data ? json_deep_copy(data) : json_object());
        json_object_update(changed.get(), s.second);
        restate(step, s.first, changed.get());
    }
    for (auto& b : plan.bypass)
    {
        note(Done::bypassed, b.first->id).after = b.second;
        bypass(step, b.first, b.second);
    }
    for (ModuleWidget* mw : plan.tidy)
    {
        const Vec to = plan.places[mw];
        if (to == mw->box.pos)
            continue;
        Done& d = note(Done::moved, mw->module->id);
        d.from = mw->box.pos;
        d.to = to;
        move(step, mw, to);
    }
    json_t* ids = json_object();
    for (auto& n : plan.added)
    {
        APP->engine->addModule(n.module);
        APP->scene->rack->addModule(n.widget);
        n.widget->box.pos = plan.places[n.widget];
        auto* h = new history::ModuleAdd;
        h->setModule(n.widget);
        step->push(h);
        note(Done::added, n.module->id);
        json_object_set_new(ids, n.as.c_str(), json_string(idText(n.module->id).c_str()));
    }
    for (auto& p : plan.places)
        settle(p.first);
    for (auto& w : plan.wires)
    {
        auto* cable = new engine::Cable;
        cable->outputModule = w.from;
        cable->outputId = w.output;
        cable->inputModule = w.to;
        cable->inputId = w.input;
        APP->engine->addCable(cable);
        auto* cw = new CableWidget;
        cw->color = color::fromHexString(colours().at(w.kind));
        cw->setCable(cable);
        APP->scene->rack->addCable(cw);
        auto* h = new history::CableAdd;
        h->setCable(cw);
        step->push(h);
        note(Done::plugged, cable->id);
    }
    if (step->isEmpty())
        delete step;
    else
        APP->history->push(step);
    pieces_.push_back(std::move(piece));
    if (pieces_.size() > kMostPieces)
        pieces_.pop_front();
    return json_pack("{s:s,s:s,s:o}", "state", "done", "did", summary.c_str(), "ids", ids);
}

std::string Hands::takeBack()
{
    if (pieces_.empty())
        throw Refused { "empty", "", "there is nothing of EL13's to take back" };
    const Piece piece = std::move(pieces_.back());
    pieces_.pop_back();
    app::RackWidget* rack = APP->scene->rack;
    auto* step = new history::ComplexAction;
    step->name = "EL13: take back " + piece.title;
    std::vector<ModuleWidget*> moved;

    // Backwards. Whatever the player has changed or removed since is left as it is.
    for (auto it = piece.done.rbegin(); it != piece.done.rend(); ++it)
    {
        const Done& d = *it;
        if (d.kind == Done::plugged)
        {
            if (CableWidget* cw = rack->getCable(d.id))
                pull(step, cw);
            continue;
        }
        if (d.kind == Done::unplugged)
        {
            auto* cable = static_cast<history::CableAdd*>(d.again.get());
            ModuleWidget* to = rack->getModule(cable->inputModuleId);
            if (!to || !rack->getModule(cable->outputModuleId) || rack->getCable(d.id) || !cablesInto(to->module, cable->inputId).empty())
                continue;
            cable->redo();
            if (CableWidget* cw = rack->getCable(d.id))
            {
                auto* h = new history::CableAdd;
                h->setCable(cw);
                step->push(h);
            }
            continue;
        }
        ModuleWidget* mw = rack->getModule(d.id);
        if (d.kind == Done::removed)
        {
            if (mw)
                continue;
            d.again->redo();
            if (ModuleWidget* back = rack->getModule(d.id))
            {
                auto* h = new history::ModuleAdd;
                h->setModule(back);
                step->push(h);
            }
            continue;
        }
        if (!mw)
            continue;
        if (d.kind == Done::added)
        {
            for (CableWidget* cw : rack->getCompleteCables())
                if (cw->getCable()->inputModule == mw->module || cw->getCable()->outputModule == mw->module)
                    pull(step, cw);
            takeOut(step, mw);
        }
        else if (d.kind == Done::moved && mw->box.pos == d.to)
        {
            move(step, mw, d.from);
            moved.push_back(mw);
        }
        else if (d.kind == Done::bypassed && mw->module->isBypassed() == (d.after != 0.0f))
            bypass(step, mw->module, d.after == 0.0f);
        else if (d.kind == Done::stated)
            restate(step, mw->module, d.state.get());
        else if (d.kind == Done::turned && std::fabs(APP->engine->getParamValue(mw->module, d.param) - d.after) < 1.0e-6f)
            turn(step, mw->module, d.param, d.before);
    }
    for (ModuleWidget* mw : moved)
        settle(mw);
    if (step->isEmpty())
        delete step;
    else
        APP->history->push(step);
    return piece.title;
}

} // namespace el13

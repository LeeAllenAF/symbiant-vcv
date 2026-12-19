// What EL13 can say about the patch and about the modules that are installed.
#include "Hands.h"
#include "Names.h"

#include <patch.hpp>

using namespace rack;

namespace el13 {

namespace {

json_t* knobAsJson(ParamQuantity* q)
{
    json_t* j = json_pack("{s:f,s:f,s:f,s:f,s:s}", "value", q->getValue(), "min", q->getMinValue(), "max", q->getMaxValue(), "default", q->getDefaultValue(), "shows",
                          string::trim(q->getDisplayValueString() + q->getUnit()).c_str());
    if (auto* s = dynamic_cast<SwitchQuantity*>(q))
    {
        json_t* labels = json_array();
        for (auto& l : s->labels)
            json_array_append_new(labels, json_string(l.c_str()));
        json_object_set_new(j, "choices", labels);
    }
    const std::string about = q->getDescription();
    if (!about.empty())
        json_object_set_new(j, "about", json_string(about.c_str()));
    return j;
}

void describeInto(json_t* j, Module* m)
{
    json_t *knobs = json_object(), *inputs = json_array(), *outputs = json_array();
    for (int i = 0; i < (int) m->paramQuantities.size(); ++i)
        if (m->paramQuantities[i])
            json_object_set_new(knobs, nameOf(m->paramQuantities, i).c_str(), knobAsJson(m->paramQuantities[i]));
    for (int i = 0; i < (int) m->inputInfos.size(); ++i)
        json_array_append_new(inputs, json_string(nameOf(m->inputInfos, i).c_str()));
    for (int i = 0; i < (int) m->outputInfos.size(); ++i)
        json_array_append_new(outputs, json_string(nameOf(m->outputInfos, i).c_str()));
    json_object_set_new(j, "knobs", knobs);
    json_object_set_new(j, "inputs", inputs);
    json_object_set_new(j, "outputs", outputs);
}

} // namespace

json_t* Hands::look(json_t* arguments) const
{
    only(arguments, "", { "modules", "state" });
    json_t* wanted = listIn(arguments, "modules");
    const bool withState = json_is_true(json_object_get(arguments, "state"));
    std::set<int64_t> ids;
    bool wantsSelected = false;
    std::size_t i;
    json_t* item;
    json_array_foreach(wanted, i, item)
    {
        const std::string who = json_is_string(item) ? json_string_value(item) : "";
        if (who == "selected")
            wantsSelected = true;
        else
            ids.insert(moduleIn(who, "modules[" + std::to_string(i) + "]")->module->id);
    }
    app::RackWidget* rack = APP->scene->rack;
    const auto isWanted = [&](int64_t id) { return !wanted || ids.count(id) || (wantsSelected && rack->isSelected(rack->getModule(id))); };

    json_t *modules = json_array(), *cables = json_array();
    for (ModuleWidget* mw : rack->getModules())
    {
        Module* m = mw->module;
        if (!m || !isWanted(m->id))
            continue;
        json_t* j = json_pack("{s:s,s:s,s:s,s:s,s:f,s:f,s:f}", "id", idText(m->id).c_str(), "name", mw->model->getFullName().c_str(), "plugin",
                              mw->model->plugin->slug.c_str(), "model", mw->model->slug.c_str(), "hp", (mw->box.pos.x - RACK_OFFSET.x) / RACK_GRID_WIDTH, "row",
                              (mw->box.pos.y - RACK_OFFSET.y) / RACK_GRID_HEIGHT, "wide", mw->box.size.x / RACK_GRID_WIDTH);
        if (rack->isSelected(mw))
            json_object_set_new(j, "selected", json_true());
        if (m->id == self || handsOff.count(m->id))
            json_object_set_new(j, "hands_off", json_true());
        if (m->isBypassed())
            json_object_set_new(j, "bypassed", json_true());
        if (wanted)
            describeInto(j, m);
        if (withState)
        {
            Json whole(APP->engine->moduleToJson(m));
            if (json_t* data = json_object_get(whole.get(), "data"))
                json_object_set(j, "state", data);
        }
        json_array_append_new(modules, j);
    }
    for (CableWidget* cw : rack->getCompleteCables())
    {
        engine::Cable* c = cw->getCable();
        if (!isWanted(c->inputModule->id) && !isWanted(c->outputModule->id))
            continue;
        json_t* j = json_pack("{s:s,s:s}", "from", (idText(c->outputModule->id) + "." + nameOf(c->outputModule->outputInfos, c->outputId)).c_str(), "to",
                              (idText(c->inputModule->id) + "." + nameOf(c->inputModule->inputInfos, c->inputId)).c_str());
        const std::string colour = color::toHexString(cw->color).substr(0, 7);
        for (auto& k : colours())
            if (colour == k.second)
                json_object_set_new(j, "kind", json_string(k.first.c_str()));
        json_object_set_new(j, "colour", json_string(colour.c_str()));
        json_array_append_new(cables, j);
    }
    return json_pack("{s:s,s:o,s:o}", "patch", APP->patch->path.empty() ? "not saved yet" : system::getFilename(APP->patch->path).c_str(), "modules", modules, "cables", cables);
}

json_t* Hands::findModules(json_t* arguments) const
{
    only(arguments, "", { "words", "limit" });
    std::vector<std::string> words;
    for (auto& w : string::split(string::lowercase(textIn(arguments, "words")), " "))
        if (!w.empty())
            words.push_back(w);
    if (words.empty())
        throw Refused { "bad-request", "words", "say what to look for" };
    json_t* most = json_object_get(arguments, "limit");
    const std::size_t limit = json_is_integer(most) ? std::max<json_int_t>(1, json_integer_value(most)) : 25;

    using Found = std::pair<int, plugin::Model*>;
    std::vector<Found> found;
    for (plugin::Plugin* p : plugin::plugins)
        for (plugin::Model* m : p->models)
        {
            if (m->hidden)
                continue;
            const std::string name = string::lowercase(m->name + " " + p->brand + " " + p->name);
            std::string rest = string::lowercase(m->description);
            for (const int t : m->tagIds)
                rest += " " + string::lowercase(tag::getTag(t));
            int score = 0; // how many of the words, then where
            for (auto& w : words)
            {
                const bool inName = name.find(w) != std::string::npos, inRest = rest.find(w) != std::string::npos;
                score += (inName || inRest ? 100 : 0) + (inName ? 3 : 0) + (inRest ? 2 : 0);
            }
            if (score)
                found.push_back({ score, m });
        }
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.first > b.first; });
    json_t* list = json_array();
    for (std::size_t i = 0; i < std::min(limit, found.size()); ++i)
    {
        plugin::Model* m = found[i].second;
        json_t* tags = json_array();
        for (const int t : m->tagIds)
            json_array_append_new(tags, json_string(tag::getTag(t).c_str()));
        json_array_append_new(list, json_pack("{s:s,s:s,s:s,s:s,s:o}", "plugin", m->plugin->slug.c_str(), "model", m->slug.c_str(), "name", m->getFullName().c_str(), "about",
                                              m->description.c_str(), "tags", tags));
    }
    return json_pack("{s:i,s:o}", "found", (int) found.size(), "modules", list);
}

json_t* Hands::describe(json_t* arguments) const
{
    only(arguments, "", { "plugin", "model" });
    plugin::Model* model = modelIn(arguments, "");
    std::unique_ptr<Module> m(model->createModule());
    json_t* j = json_pack("{s:s,s:s,s:s,s:s,s:s}", "plugin", model->plugin->slug.c_str(), "model", model->slug.c_str(), "name", model->getFullName().c_str(), "about",
                          model->description.c_str(), "manual", model->getManualUrl().c_str());
    describeInto(j, m.get());
    return j;
}

} // namespace el13

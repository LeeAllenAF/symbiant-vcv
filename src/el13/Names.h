#pragma once

#include "Desk.h"

#include <rack.hpp>
#include <tag.hpp>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <map>

// How a request names things, and what it is told when a name is wrong.
namespace el13 {

// What a cable carries, and the colour that says so.
inline const std::map<std::string, const char*>& colours()
{
    static const std::map<std::string, const char*> all = { { "audio", "#f3374b" }, { "timing", "#ffb437" }, { "pitch", "#00b56e" },
                                                            { "control", "#3695ef" }, { "send", "#8b4ade" } };
    return all;
}

inline std::string textIn(json_t* object, const char* key)
{
    const char* s = json_string_value(json_object_get(object, key));
    return s ? s : "";
}

inline std::string idText(int64_t id) { return "#" + std::to_string(id); }

// Refuses what nobody reads, so that a misspelt word is not quietly ignored. Nothing at all is an empty object.
inline void only(json_t* object, const std::string& where, std::initializer_list<const char*> known)
{
    if (!object)
        return;
    if (!json_is_object(object))
        throw Refused { "bad-request", where, "this is an object" };
    const char* key;
    json_t* value;
    json_object_foreach(object, key, value)
    {
        std::string names;
        bool isKnown = false;
        for (const char* k : known)
        {
            isKnown = isKnown || std::string(k) == key;
            names += (names.empty() ? "" : ", ") + std::string(k);
        }
        if (!isKnown)
            throw Refused { "bad-request", where, "\"" + std::string(key) + "\" is not known here. There is: " + names };
    }
}

inline json_t* listIn(json_t* object, const char* key)
{
    json_t* list = json_object_get(object, key);
    if (list && !json_is_array(list))
        throw Refused { "bad-request", key, "this is a list" };
    return list;
}

// A knob or a socket is called by its name; "name 2" is the second of the same name; one without a name goes by its number.
template <typename Info>
std::string nameOf(const std::vector<Info*>& all, int id)
{
    const std::string name = all[id] ? all[id]->name : "";
    if (name.empty())
        return std::to_string(id);
    int before = 0;
    for (int i = 0; i < id; ++i)
        if (all[i] && rack::string::lowercase(all[i]->name) == rack::string::lowercase(name))
            ++before;
    return before ? name + " " + std::to_string(before + 1) : name;
}

template <typename Info>
int find(const std::vector<Info*>& all, const std::string& name, const std::string& where, const char* what)
{
    std::string names;
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const std::string n = nameOf(all, i);
        if (rack::string::lowercase(n) == rack::string::lowercase(name))
            return i;
        if (names.size() < 600)
            names += (names.empty() ? "" : ", ") + n;
    }
    throw Refused { "no-such-name", where, std::string("there is no ") + what + " \"" + name + "\". There is: " + names };
}

inline rack::app::ModuleWidget* moduleIn(const std::string& who, const std::string& where)
{
    if (who.size() > 1 && who[0] == '#')
        if (rack::app::ModuleWidget* mw = APP->scene->rack->getModule(std::strtoll(who.c_str() + 1, nullptr, 10)))
            return mw;
    throw Refused { "no-such-module", where, "there is no module \"" + who + "\" in the patch. look lists them" };
}

inline rack::plugin::Model* modelIn(json_t* j, const std::string& where)
{
    rack::plugin::Model* model = rack::plugin::getModel(textIn(j, "plugin"), textIn(j, "model"));
    if (!model)
        throw Refused { "no-such-module", where, "no module " + textIn(j, "plugin") + "/" + textIn(j, "model") + " is installed. find_modules searches them" };
    return model;
}

} // namespace el13

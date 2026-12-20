#pragma once

#include "Desk.h"

#include <rack.hpp>

#include <deque>
#include <set>

namespace el13 {

// Reads and changes the patch. Only from Rack's window, as Rack asks of everything that does.
class Hands
{
public:
    int64_t self = -1;          // EL13's own module: never touched
    std::set<int64_t> handsOff; // what the player has marked

    json_t* look(json_t* arguments) const;
    json_t* findModules(json_t* arguments) const;
    json_t* describe(json_t* arguments) const;

    struct Outline
    {
        std::string summary, names; // "2 new modules, 3 cables", "VCO, VCF"
    };
    // Checks a whole request and says what it would do. Changes nothing.
    Outline check(json_t* request) const;
    // Checks it again, and then does all of it, as one step of Rack's undo. Gives the ids of the new modules.
    json_t* apply(json_t* request);
    // Undoes the last thing apply did, but not what the player has changed since. Gives its title.
    std::string takeBack();
    std::string lastTitle() const { return pieces_.empty() ? "" : pieces_.back().title; }

private:
    // One thing that was done, with what it takes to undo it.
    struct Done
    {
        enum Kind { added, plugged, unplugged, removed, turned, stated, bypassed, moved } kind = added;
        int64_t id = -1;                // of the module, or of the cable
        int param = 0;                  // turned
        float before = 0.0f, after = 0.0f;
        rack::math::Vec from, to;       // moved
        std::shared_ptr<json_t> state;  // stated: what it was
        std::shared_ptr<rack::history::Action> again; // removed, unplugged: puts it back
    };
    struct Piece
    {
        std::string title;
        std::vector<Done> done;
    };
    struct Plan;
    void read(Plan&, json_t* request) const;
    void arrange(Plan&) const;

    std::deque<Piece> pieces_;
};

} // namespace el13

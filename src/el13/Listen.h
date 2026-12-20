#pragma once

#include "Desk.h"
#include "Ears.h"

#include <map>

namespace el13 {

// The tool "listen": measures what the memory holds, or waits for new sound, and compares. From any thread but the window's.
class Listener
{
public:
    // `isEnding` says that waiting should stop.
    Json listen(json_t* arguments, const Memory&, const std::function<bool()>& isEnding);

private:
    std::mutex mutex_;
    std::map<std::string, Heard> kept_;
};

} // namespace el13

#pragma once

#include "Desk.h"

namespace el13 {

// The pages EL13 brings along: all of them, those with certain words in them, or one. From any thread.
Json guide(json_t* arguments, const std::string& folder);

} // namespace el13

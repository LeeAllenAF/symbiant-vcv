#pragma once

#include "Desk.h"
#include "Server.h"

namespace el13 {

// The tools, described for an agent: a JSON array of name, title, description, inputSchema and annotations.
extern const char* const kTools;
extern const char* const kInstructions;

// Runs a tool. Gives a new reference, or throws Refused.
using RunTool = std::function<Json(const std::string& name, json_t* arguments)>;
using Greeted = std::function<void(const std::string& client)>;

// Answers MCP at POST /mcp, in both of its eras, and the same tools as plain HTTP at POST /tool/<name>.
Response answer(const Request&, const RunTool&, const Greeted&);

} // namespace el13

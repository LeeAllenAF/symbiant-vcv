#include "Mcp.h"

#include <cstring>

namespace el13 {

const char* const kInstructions =
    "EL13 is a module in the person's VCV Rack patch, and your hands there. Call look first: it lists the modules, the cables, what the "
    "person has selected (which is what they mean by \"this\"), and the mode. Modules in the patch are written #id; a socket is "
    "#id.Name. Put a whole idea into one apply: it is checked first, then all of it happens or nothing, as one step of Rack's undo. "
    "In the mode suggest, apply only shows your plan: the person accepts or declines it on the panel, and decision waits for that. Only "
    "they can change the mode. listen measures what is plugged into EL13's two inputs, also what has just passed; plug their mix in with "
    "apply if nothing is. guide has pages on patching in Rack and on music: read its page rack/working-together before you suggest "
    "anything, and rack/patching before you build. Offer small pieces and say what you did; never replace their work unasked, and never "
    "claim that it sounds good: you measure, and their ears decide.";

const char* const kTools = R"JSON([
{"name": "look", "title": "Look at the patch",
 "description": "Without arguments: every module (id, name, place, whether it is selected or may not be touched), every cable, the mode, and the plan that waits. With modules: also all knobs with their values and ranges, and all sockets, of those.",
 "inputSchema": {"type": "object", "additionalProperties": false, "properties": {
   "modules": {"type": "array", "items": {"type": "string"}, "description": "Such as [\"#12\", \"#15\"], or [\"selected\"]"},
   "state": {"type": "boolean", "description": "Also the modules' saved state, which holds what is neither a knob nor a cable"}}},
 "annotations": {"readOnlyHint": true, "openWorldHint": false}},
{"name": "find_modules", "title": "Find modules to use",
 "description": "Searches the modules the person has installed by words in their names, descriptions and tags.",
 "inputSchema": {"type": "object", "additionalProperties": false, "required": ["words"], "properties": {
   "words": {"type": "string", "description": "Such as \"low-pass filter\" or \"drum sampler\""},
   "limit": {"type": "integer", "minimum": 1, "maximum": 100}}},
 "annotations": {"readOnlyHint": true, "openWorldHint": false}},
{"name": "describe_module", "title": "Describe a module",
 "description": "The knobs (with ranges and what they start at) and sockets of a module that is installed, without adding it. Look here before you use one in apply.",
 "inputSchema": {"type": "object", "additionalProperties": false, "required": ["plugin", "model"], "properties": {"plugin": {"type": "string"}, "model": {"type": "string"}}},
 "annotations": {"readOnlyHint": true, "openWorldHint": false}},
{"name": "apply", "title": "Change the patch",
 "description": "One whole idea: modules, cables, knobs. It is checked first; then all of it happens, or nothing. New modules stand in a free row in the order of the signal, unless next_to says otherwise.",
 "inputSchema": {"type": "object", "additionalProperties": false, "required": ["title"], "properties": {
   "title": {"type": "string", "description": "A few words for the person: \"a soft pad\""},
   "modules": {"type": "array", "description": "New modules", "items": {"type": "object", "additionalProperties": false, "required": ["as", "plugin", "model"], "properties": {
     "as": {"type": "string", "description": "A name of your own for this request, such as osc"}, "plugin": {"type": "string"}, "model": {"type": "string"},
     "set": {"type": "object", "description": "Knobs by name, in their own range", "additionalProperties": {"type": "number"}},
     "state": {"type": "object", "description": "Parts of the saved state, as look shows it"}}}},
   "cables": {"type": "array", "items": {"type": "object", "additionalProperties": false, "required": ["from", "to", "kind"], "properties": {
     "from": {"type": "string", "description": "An output, such as osc.Sine or #12.Left"}, "to": {"type": "string", "description": "An input"},
     "kind": {"enum": ["audio", "timing", "pitch", "control", "send"], "description": "What it carries, which gives its colour"},
     "if_taken": {"enum": ["refuse", "replace", "add"], "description": "When something is plugged in there already. refuse unless said"}}}},
   "set": {"type": "array", "description": "Knobs of modules in the patch", "items": {"type": "object", "additionalProperties": false, "required": ["module", "knobs"], "properties": {
     "module": {"type": "string"}, "knobs": {"type": "object", "additionalProperties": {"type": "number"}}}}},
   "state": {"type": "array", "description": "Parts of the saved state of modules in the patch", "items": {"type": "object", "additionalProperties": false, "required": ["module", "state"], "properties": {
     "module": {"type": "string"}, "state": {"type": "object"}}}},
   "unplug": {"type": "array", "items": {"type": "object", "additionalProperties": false, "required": ["to"], "properties": {
     "to": {"type": "string", "description": "The input"}, "from": {"type": "string", "description": "Only the cable from this output"}}}},
   "remove": {"type": "array", "description": "Modules to take out", "items": {"type": "string"}},
   "bypass": {"type": "array", "items": {"type": "object", "additionalProperties": false, "required": ["module", "on"], "properties": {"module": {"type": "string"}, "on": {"type": "boolean"}}}},
   "tidy": {"type": "array", "description": "Modules in the patch to put in the order of the signal, or [\"all\"]. Expanders stay beside what they expand", "items": {"type": "string"}}}},
 "annotations": {"readOnlyHint": false, "destructiveHint": true, "openWorldHint": false}},
{"name": "listen", "title": "Listen",
 "description": "Measures the sound at EL13's inputs: loudness, peaks, constant voltage, eight bands, brightness, width, the pitch of a single voice, and what stands out. Looks back over the last minute, or waits for new sound with next. keep remembers the result under a name; against says what has changed since one that was kept. Use whole bars: a bar of 4/4 is 240 / tempo seconds.",
 "inputSchema": {"type": "object", "additionalProperties": false, "properties": {
   "seconds": {"type": "number", "minimum": 0.05, "maximum": 60, "description": "How long a stretch. 8 unless said"},
   "ago": {"type": "number", "minimum": 0, "maximum": 60, "description": "How many seconds ago it ended. 0 unless said"},
   "next": {"type": "boolean", "description": "Wait for the next seconds instead of looking back: after a change"},
   "keep": {"type": "string", "description": "A name, such as before"}, "against": {"type": "string", "description": "The name of one that was kept"}}},
 "annotations": {"readOnlyHint": true, "openWorldHint": false}},
{"name": "guide", "title": "Read about patching and music",
 "description": "Pages on working with the person, voltages, patching and listening in Rack, and on theory, writing, sound design, mixing, mastering, genres and performance. Without arguments: the list. With words: the pages that fit best. With page: that page.",
 "inputSchema": {"type": "object", "additionalProperties": false, "properties": {"words": {"type": "string"}, "page": {"type": "string"}}},
 "annotations": {"readOnlyHint": true, "openWorldHint": false}},
{"name": "decision", "title": "Wait for the person",
 "description": "What became of a plan in the mode suggest: waiting, accepted (with the ids of the new modules), declined, replaced or failed. Waits up to the given seconds for the person.",
 "inputSchema": {"type": "object", "additionalProperties": false, "required": ["plan"], "properties": {
   "plan": {"type": "integer"}, "seconds": {"type": "integer", "minimum": 0, "maximum": 50}}},
 "annotations": {"readOnlyHint": true, "openWorldHint": false}},
{"name": "take_back", "title": "Take back your last piece of work",
 "description": "Undoes the last thing apply did and keeps what the person changed since. Call again for the one before.",
 "inputSchema": {"type": "object", "additionalProperties": false, "properties": {}},
 "annotations": {"readOnlyHint": false, "destructiveHint": true, "openWorldHint": false}}
])JSON";

namespace {

const char* const kModern = "2026-07-28";
const char* const kLegacy[] = { "2025-11-25", "2025-06-18", "2025-03-26" };
const char* const kMetaVersion = "io.modelcontextprotocol/protocolVersion";

std::string text(json_t* j)
{
    const char* s = json_string_value(j);
    return s ? s : "";
}

std::string written(json_t* j)
{
    char* raw = json_dumps(j, JSON_COMPACT | JSON_REAL_PRECISION(7));
    const std::string s = raw ? raw : "null";
    free(raw);
    return s;
}

bool isLegacy(const std::string& version)
{
    for (const char* v : kLegacy)
        if (version == v)
            return true;
    return false;
}

json_t* versions(bool modernToo)
{
    json_t* list = json_array();
    if (modernToo)
        json_array_append_new(list, json_string(kModern));
    for (const char* v : kLegacy)
        json_array_append_new(list, json_string(v));
    return list;
}

json_t* serverInfo() { return json_pack("{s:s,s:s,s:s}", "name", "EL13", "title", "EL13 in VCV Rack", "version", "1"); }
json_t* capabilities() { return json_pack("{s:{s:b}}", "tools", "listChanged", 0); }
json_t* refusedAsJson(const Refused& r) { return json_pack("{s:{s:s,s:s,s:s}}", "error", "code", r.code.c_str(), "where", r.where.c_str(), "message", r.why.c_str()); }

Response failure(int status, json_t* id, int code, const std::string& message, json_t* data = nullptr)
{
    Json all(json_pack("{s:s,s:O,s:{s:i,s:s}}", "jsonrpc", "2.0", "id", id ? id : json_null(), "error", "code", code, "message", message.c_str()));
    if (data)
        json_object_set_new(json_object_get(all.get(), "error"), "data", data);
    Response r;
    r.status = status;
    r.body = written(all.get());
    return r;
}

Response mcp(const Request& request, const RunTool& run, const Greeted& greeted)
{
    json_error_t error;
    Json message(json_loads(request.body.c_str(), 0, &error));
    if (!message)
        return failure(400, nullptr, -32700, std::string("The body is not JSON: ") + error.text);
    if (!json_is_object(message.get()) || text(json_object_get(message.get(), "jsonrpc")) != "2.0")
        return failure(400, nullptr, -32600, "A message is one JSON-RPC 2.0 object.");
    Response accepted;
    accepted.status = 202;
    const std::string method = text(json_object_get(message.get(), "method"));
    json_t* id = json_object_get(message.get(), "id");
    if (method.empty())
        return json_object_get(message.get(), "result") || json_object_get(message.get(), "error") ? accepted : failure(400, id, -32600, "A request needs a method.");
    if (!id)
        return accepted; // a notification
    if (!json_is_string(id) && !json_is_integer(id))
        return failure(400, nullptr, -32600, "A request's id is text or a whole number.");
    json_t* params = json_object_get(message.get(), "params"); // all of jansson's getters take a null

    // A modern request carries its version with it; `initialize` opens a session of the older kind.
    json_t* asked = json_object_get(json_object_get(params, "_meta"), kMetaVersion);
    const bool isModern = method != "initialize" && asked;
    const std::string header = request.header("mcp-protocol-version");
    if (isModern)
    {
        if (header != text(asked))
            return failure(400, id, -32020, "The MCP-Protocol-Version header does not match the request's version.");
        if (text(asked) != kModern)
            return failure(400, id, -32022, "Unsupported protocol version", json_pack("{s:o,s:O}", "supported", versions(true), "requested", asked));
        if (request.header("mcp-method") != method)
            return failure(400, id, -32020, "The Mcp-Method header does not match the method.");
        if (method == "tools/call" && request.header("mcp-name") != text(json_object_get(params, "name")))
            return failure(400, id, -32020, "The Mcp-Name header does not match the tool's name.");
    }
    else if (!header.empty() && method != "initialize" && !isLegacy(header))
        return failure(400, id, -32022, "Unsupported protocol version", json_pack("{s:o,s:s}", "supported", versions(false), "requested", header.c_str()));

    Json result;
    if (method == "initialize")
    {
        const std::string version = text(json_object_get(params, "protocolVersion"));
        json_t* client = json_object_get(params, "clientInfo");
        greeted(text(json_object_get(client, "title")).empty() ? text(json_object_get(client, "name")) : text(json_object_get(client, "title")));
        result.reset(json_pack("{s:s,s:o,s:o,s:s}", "protocolVersion", isLegacy(version) ? version.c_str() : kLegacy[0], "capabilities", capabilities(), "serverInfo",
                               serverInfo(), "instructions", kInstructions));
    }
    else if (method == "server/discover")
        result.reset(json_pack("{s:o,s:o,s:s}", "supportedVersions", versions(true), "capabilities", capabilities(), "instructions", kInstructions));
    else if (method == "ping")
        result.reset(json_object());
    else if (method == "tools/list")
        result.reset(json_pack("{s:o}", "tools", json_loads(kTools, 0, &error)));
    else if (method == "tools/call")
    {
        Json reply;
        bool isError = false;
        try
        {
            reply = run(text(json_object_get(params, "name")), json_object_get(params, "arguments"));
        }
        catch (const Refused& r)
        {
            if (r.code == "no-tool")
                return failure(200, id, -32602, r.why);
            reply.reset(refusedAsJson(r));
            isError = true;
        }
        result.reset(json_pack("{s:[{s:s,s:s}],s:b}", "content", "type", "text", "text", written(reply.get()).c_str(), "isError", isError ? 1 : 0));
    }
    else
        return failure(isModern ? 404 : 200, id, -32601, "There is no method " + method + " here.");

    if (isModern)
    {
        json_object_set_new(result.get(), "resultType", json_string("complete"));
        json_object_set_new(result.get(), "_meta", json_pack("{s:o}", "io.modelcontextprotocol/serverInfo", serverInfo()));
    }
    Json all(json_pack("{s:s,s:O,s:O}", "jsonrpc", "2.0", "id", id, "result", result.get()));
    Response r;
    r.body = written(all.get());
    return r;
}

} // namespace

Response answer(const Request& request, const RunTool& run, const Greeted& greeted)
{
    Response r;
    if (request.path == "/mcp")
    {
        if (request.method == "POST")
            return mcp(request, run, greeted);
        r.status = 405;
        return r;
    }
    const std::string tools = "/tool/";
    if (request.method == "POST" && request.path.compare(0, tools.size(), tools) == 0)
    {
        Json arguments(json_loads(request.body.empty() ? "{}" : request.body.c_str(), 0, nullptr));
        try
        {
            if (!arguments)
                throw Refused { "bad-request", "", "The body is not JSON" };
            r.body = written(run(request.path.substr(tools.size()), arguments.get()).get());
        }
        catch (const Refused& refused)
        {
            Json error(refusedAsJson(refused));
            r.status = refused.code == "no-tool" ? 404 : 400;
            r.body = written(error.get());
        }
        return r;
    }
    if (request.method == "GET" && request.path == "/")
    {
        r.type = "text/plain; charset=utf-8";
        r.body = std::string("EL13, in VCV Rack\n\nFor Claude Code: claude mcp add --transport http el13 http://127.0.0.1:<port>/mcp\nFor scripts: POST /tool/<name> with JSON\nFor the companion that holds the talk on the panel: POST /chat/next and /chat/say, see docs/el13.md\n\n")
               + kInstructions + "\n\n" + kTools + "\n";
        return r;
    }
    r.status = 404;
    r.body = "{\"error\": {\"code\": \"http\", \"message\": \"see GET /\"}}";
    return r;
}

} // namespace el13

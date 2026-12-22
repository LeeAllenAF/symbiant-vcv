"""Tries EL13 in a Rack of its own, with no sound: a temporary folder, and a patch without audio or MIDI.

    sh tests/run_el13.sh <temporary folder>

Needs the trial build, in which a request can press the buttons on the panel. The plugin that people get has no such request.
Close your own Rack first: Windows runs only one.
"""
import http.client
import json
import os
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
USER = Path(sys.argv[1]).resolve()
RACK = os.environ.get("RACK", "C:/Program Files/VCV/Rack2Free")
PORT = 5899
plugins = USER / "plugins-win-x64"
for old in (plugins / "Symbiant", USER / "autosave"):
    shutil.rmtree(old, ignore_errors=True)
plugins.mkdir(parents=True, exist_ok=True)
(USER / "log.txt").unlink(missing_ok=True)  # or Rack asks about the last crash, and waits
shutil.copytree(HERE / "build/trial/Symbiant", plugins / "Symbiant")
if not (plugins / "Fundamental").exists():
    shutil.copytree(Path(os.environ["LOCALAPPDATA"]) / "Rack2/plugins-win-x64/Fundamental", plugins / "Fundamental")


def module(id, plugin, model, hp, **more):
    return {"id": id, "plugin": plugin, "model": model, "version": "2.0.0", "params": [], "pos": [hp, 0], **more}


F = "Fundamental"
patch = {"version": "2.6.6", "modules": [
    module(1, "Symbiant", "EL13", 0, params=[{"id": 0, "value": 2.0}], data={"open": True, "handsOff": [4]}),
    module(2, F, "VCO", 20, params=[{"id": 2, "value": 7.0}]), module(3, F, "Scope", 40), module(4, F, "ADSR", 60), module(5, F, "SEQ3", 80)],
    "cables": [{"id": 9, "outputModuleId": 2, "outputId": 0, "inputModuleId": 3, "inputId": 0, "color": "#ffffff"}]}
(USER / "try.vcv").write_text(json.dumps(patch))

failures, times = 0, []


def check(is_right, what, found=""):
    global failures
    failures += not is_right
    print("ok  " if is_right else "FAIL", what, found, flush=True)


def send(method, path, body=None, headers=None):
    c = http.client.HTTPConnection("127.0.0.1", PORT, timeout=70)
    try:
        c.request(method, path, body, {"Content-Type": "application/json", **(headers or {})})
        r = c.getresponse()
        return r.status, r.read().decode()
    finally:
        c.close()


def ask(tool, **arguments):
    began = time.time()
    body = send("POST", "/tool/" + tool, json.dumps(arguments))[1]
    times.append(time.time() - began)
    return json.loads(body)


def press(button, **more):
    return ask("press", button=button, **more)


def code(answer):
    return answer.get("error", {}).get("code")


def now():
    """The patch as it is: modules by id with all they hold, and cables."""
    a = ask("look")
    modules = {}
    for m in ask("look", modules=[m["id"] for m in a["modules"] if m["id"] != "#1"], state=True)["modules"]:
        m.pop("selected", None)
        m["knobs"] = {k: round(v["value"], 5) for k, v in m["knobs"].items()}
        modules[m["id"]] = m
    return {"modules": modules, "cables": sorted(json.dumps(c, sort_keys=True) for c in a["cables"])}


def wires(*all):
    return [dict(zip(("from", "to", "kind", "if_taken"), c)) for c in all]


def new(name, model, plugin=F, **knobs):
    return {"as": name, "plugin": plugin, "model": model, "set": {k.replace("_", " "): v for k, v in knobs.items()}}


VOICE = dict(title="a soft voice",
             modules=[new("out", "Scope"), new("amp", "VCA-1"), new("env", "ADSR", Attack=0.1, Release=0.7), new("tone", "VCF", cutoff_frequency=0.6),
                      new("osc", "VCO", Frequency=-12), new("seq", "SEQ3"), new("move", "Vagary", "Symbiant", Depth=0.5)],
             cables=wires(("seq.CV 1", "osc.1V/octave pitch", "pitch"), ("seq.Trigger", "env.Gate", "timing"), ("osc.Triangle", "tone.Audio", "audio"),
                          ("tone.Lowpass filter", "amp.Channel", "audio"), ("env.Envelope", "amp.CV", "control"), ("amp.Channel", "move.Left / mono", "audio"),
                          ("move.Left", "out.Ch 1", "audio")))

rack = subprocess.Popen([RACK + "/Rack.exe", "-u", str(USER), str(USER / "try.vcv")], cwd=USER, env=dict(os.environ, EL13_PORT=str(PORT)),
                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    for _ in range(200):
        try:
            send("GET", "/")
            break
        except OSError:
            time.sleep(0.1)
    start = now()
    check(len(start["modules"]) == 4 and len(start["cables"]) == 1, "EL13 answers, and sees the patch")

    print("\n-- who may ask --")
    check(send("POST", "/tool/look", "{}", {"Origin": "https://example.com"})[0] == 403, "a web page is turned away")
    check(send("POST", "/tool/look", "{}", {"Host": "example.com:5899"})[0] == 403, "and one that pretends to be this computer")
    check(send("GET", "/nothing")[0] == 404 and send("GET", "/mcp")[0] == 405, "wrong addresses are answered so")
    check(send("POST", "/tool/look", "{not json")[0] == 400 and ask("look")["mode"] == "build", "broken JSON does no harm")

    print("\n-- as Claude speaks --")

    def rpc(method, params=None, **headers):
        status, body = send("POST", "/mcp", json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": params or {}}), {k.replace("_", "-"): v for k, v in headers.items()})
        return status, json.loads(body)

    hello = rpc("initialize", {"protocolVersion": "2025-06-18", "clientInfo": {"name": "trial"}, "capabilities": {}})[1]["result"]
    check(hello["protocolVersion"] == "2025-06-18" and "look first" in hello["instructions"], "it greets the older kind")
    check(send("POST", "/mcp", json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}))[0] == 202, "a notification is accepted")
    tools = rpc("tools/list")[1]["result"]["tools"]
    check([t["name"] for t in tools] == ["look", "find_modules", "describe_module", "apply", "listen", "guide", "decision", "take_back"], "eight tools are listed")
    called = rpc("tools/call", {"name": "find_modules", "arguments": {"words": "worn tape chorus"}})[1]["result"]
    check(not called["isError"] and json.loads(called["content"][0]["text"])["modules"][0]["model"] == "Vagary", "a tool is called: the worn tape chorus it finds is Vagary")
    check(rpc("tools/call", {"name": "apply", "arguments": {"title": "x"}})[1]["result"]["isError"], "a refusal is an error the agent can read")
    newest = "2026-07-28"
    meta = {"_meta": {"io.modelcontextprotocol/protocolVersion": newest, "io.modelcontextprotocol/clientCapabilities": {}}}
    status, body = rpc("tools/list", meta, MCP_Protocol_Version=newest, Mcp_Method="tools/list")
    check(status == 200 and body["result"]["resultType"] == "complete", "it speaks the newer kind too")
    check(rpc("tools/list", meta, MCP_Protocol_Version=newest, Mcp_Method="ping")[0] == 400, "and notices headers that do not match")

    print("\n-- what is refused changes nothing --")
    for what, wanted, request in (
            ("a knob that is not there", "no-such-name", dict(VOICE, modules=VOICE["modules"][:-1] + [new("move", "Vagary", "Symbiant", Wobble=1)])),
            ("a value out of range", "out-of-range", dict(VOICE, modules=VOICE["modules"][:-1] + [new("move", "Vagary", "Symbiant", Depth=5)])),
            ("a socket that is not there", "no-such-name", dict(VOICE, cables=VOICE["cables"] + wires(("osc.Sine", "out.Nowhere", "audio")))),
            ("a module nobody has", "no-such-module", dict(VOICE, modules=VOICE["modules"] + [new("x", "Nothing", "Nobody")])),
            ("a misspelt word", "bad-request", dict(VOICE, cabels=[])),
            ("a knob of what is hands off", "hands-off", dict(title="x", set=[{"module": "#4", "knobs": {"Attack": 0.1}}])),
            ("a cable into what is hands off", "hands-off", dict(title="x", cables=wires(("#2.Square", "#4.Gate", "timing")))),
            ("taking out what is hands off", "hands-off", dict(title="x", remove=["#4"])),
            ("turning EL13's own switch", "hands-off", dict(title="x", set=[{"module": "#1", "knobs": {"Mode": 2}}])),
            ("a socket that is taken", "taken", dict(title="x", cables=wires(("#2.Square", "#3.Ch 1", "audio"))))):
        answer = ask("apply", **request)
        check(code(answer) == wanted and now() == start, what + ":", str(answer.get("error", answer))[:150])
    check(ask("apply", title="listening", modules=[new("s", "Scope")], cables=wires(("#4.Envelope", "s.Ch 1", "control"))).get("state") == "done"
          and ask("take_back").get("took_back") == "listening" and now() == start, "listening to what is hands off is allowed")

    print("\n-- a whole idea --")
    answer = ask("apply", **VOICE)
    check(answer.get("state") == "done", "the voice is built:", answer.get("did", answer))
    ids, built = answer["ids"], now()
    names = {v: k for k, v in ids.items()}
    placed = sorted((m for m in built["modules"].values() if m["id"] in names), key=lambda m: m["hp"])
    print("     ", " ".join(f'{names[m["id"]]}@{m["hp"]:g}' for m in placed))
    order = [names[m["id"]] for m in placed]
    check({m["row"] for m in placed} == {1} and all(abs(a["hp"] + a["wide"] - b["hp"]) < 0.01 for a, b in zip(placed, placed[1:])), "in one free row, side by side")
    check(all(order.index(c["from"].split(".")[0]) < order.index(c["to"].split(".")[0]) for c in VOICE["cables"]), "every cable runs from left to right")
    check({json.loads(c).get("kind") for c in built["cables"]} == {None, "audio", "timing", "pitch", "control"}, "each kind of cable has its colour")
    check(press("undo")["undone"] == "EL13: a soft voice" and now() == start, "one Ctrl+Z takes all of it away")
    press("redo")
    check(now() == built, "one Ctrl+Y brings all of it back, the same")
    for _ in range(10):
        press("undo")
        press("redo")
    check(now() == built, "and ten times more")

    print("\n-- changing what is there --")
    gates = [1, 0, 1, 0, 1, 1, 0, 1]
    tone, osc, amp, move, out = (ids[k] for k in ("tone", "osc", "amp", "move", "out"))
    answer = ask("apply", title="a darker one", set=[{"module": tone, "knobs": {"Cutoff frequency": 0.3, "Resonance": 0.2}}, {"module": "#2", "knobs": {"Frequency": 0}}],
                 state=[{"module": "#5", "state": {"gates": gates}}], bypass=[{"module": move, "on": True}], remove=["#3"], unplug=[{"to": amp + ".CV"}],
                 cables=wires((osc + ".Sine", tone + ".Audio", "audio", "replace"), (osc + ".Square", out + ".Ch 1", "audio", "add")))
    check(answer.get("state") == "done", "everything at once:", answer.get("did", answer))
    changed = now()
    check("#3" not in changed["modules"] and changed["modules"]["#5"]["state"]["gates"] == gates and changed["modules"][move].get("bypassed")
          and changed["modules"][tone]["knobs"]["Cutoff frequency"] == 0.3, "all of it is so")
    press("undo")
    check(now() == built, "one Ctrl+Z takes back all of that")
    press("redo")
    check(now() == changed, "and one Ctrl+Y does it again")

    print("\n-- take back keeps what the player did since --")
    press("player turns", module=tone, knob=0, value=0.8)
    check("ids" in press("player adds", to=osc), "the player turns a knob, and plugs a module of their own in")
    ask("take_back")
    after = now()
    check(after["modules"][tone]["knobs"]["Cutoff frequency"] == 0.8, "the knob the player turned stays")
    check(after["modules"][tone]["knobs"]["Resonance"] == 0.0 and after["modules"]["#2"]["knobs"]["Frequency"] == 7, "the others go back")
    check(after["modules"]["#5"]["state"]["gates"] == start["modules"]["#5"]["state"]["gates"], "so do the inner settings")
    check("#3" in after["modules"] and all(c in after["cables"] for c in start["cables"]), "the module is back, with its cable")
    ask("take_back")
    check(len(now()["modules"]) == len(start["modules"]) + 1, "taking back the voice too leaves the module the player added")
    press("undo")
    check(now() == after, "taking back can itself be undone")
    check(code(ask("take_back")) == "empty", "then there is nothing left to take back")

    print("\n-- tidy --")
    answer = ask("apply", title="tidy up", tidy=["all"])
    tidy = now()
    spots = sorted((m["row"], m["hp"], m["wide"]) for m in tidy["modules"].values())
    check(answer.get("state") == "done" and all(a[0] != b[0] or a[1] + a[2] <= b[1] + 0.01 for a, b in zip(spots, spots[1:])), "nothing overlaps:", answer.get("did", answer))
    check((tidy["modules"]["#4"]["hp"], tidy["modules"]["#4"]["row"]) == (60, 0), "what is hands off has not moved")
    check(tidy["cables"] == after["cables"], "the cables are as they were")
    ask("take_back")
    places = lambda p: {k: (m["row"], m["hp"]) for k, m in p["modules"].items()}
    check(places(now()) == places(after), "taking back puts everything where it was")

    print("\n-- ears --")
    check(code(ask("listen")) == "not-plugged", "with nothing plugged in it says so")
    check(ask("apply", title="my ears", cables=wires(("#2.Sine", "#1.Ears, left / mono", "audio"))).get("state") == "done", "its own ears may be plugged in")
    heard = ask("listen", seconds=0.8, next=True, keep="before")
    check(heard.get("pitch", {}).get("note") == "G4" and abs(heard["peak_db"][0] + 6) < 0.3 and heard["correlation"] == 1, "it hears the oscillator's G4 at 5 V:",
          {k: heard.get(k) for k in ("pitch", "peak_db", "loudness_lufs", "error")})
    ask("apply", title="lower", set=[{"module": "#2", "knobs": {"Frequency": -24}}])
    after = ask("listen", seconds=0.8, next=True, against="before")
    check(after.get("pitch", {}).get("note") == "C2" and after["change"]["bands_db"]["bass"] > 40, "and what has changed:", after.get("change", after))
    # In seconds of sound: the change is a little more than 0.8 s ago, and the G4 was listened to for 0.8 s before it.
    looks = [ask("listen", seconds=0.4, ago=ago).get("pitch", {}).get("note") for ago in (1.2, 0.1)]
    check(looks == ["G4", "C2"], "it can look back, to before the change and after it:", looks)
    check(code(ask("listen", against="never")) == "no-such-name" and code(ask("listen", seconds=600)) == "out-of-range", "wrong questions are refused")

    print("\n-- the guide --")
    pages = ask("guide")["pages"]
    check(len(pages) > 30 and pages[0]["page"] == "rack/working-together" and all(p["title"] and p["about"] for p in pages), f"{len(pages)} pages, with how to work together first")
    check("rack/patching" in [p["page"] for p in ask("guide", words="trigger envelope gates")["pages"][:3]], "words find the page that helps")
    check("syncopation" in ask("guide", page="music/writing/groove")["text"], "a page can be read")
    check(code(ask("guide", page="../plugin")) == "no-such-page" and code(ask("guide", page="rack/../../LICENSE")) == "no-such-page", "and nothing that is not a page")
    ask("take_back")
    ask("take_back")

    print("\n-- the player decides --")
    press("mode", value=1)
    before = now()
    plan = ask("apply", **VOICE)
    check(plan.get("state") == "waiting" and now() == before, "on Suggest nothing happens yet:", plan.get("would_do", plan))
    check(ask("look")["plan_waiting"]["title"] == "a soft voice", "the plan is on the panel")
    answers = []
    waiting = threading.Thread(target=lambda: answers.append(ask("decision", plan=plan["plan"], seconds=20)))
    waiting.start()
    time.sleep(0.7)
    check(not answers, "an agent can wait for the answer")
    press("yes")
    waiting.join(5)
    check(answers and answers[0]["state"] == "accepted" and len(answers[0]["ids"]) == 7 and len(now()["modules"]) == len(before["modules"]) + 7,
          "YES does it, and the agent learns the ids")
    press("back")
    check(now() == before, "TAKE BACK on the panel undoes it")
    plan = ask("apply", **VOICE)
    press("no")
    check(ask("decision", plan=plan["plan"])["state"] == "declined" and now() == before, "NO leaves everything alone")
    first, second = ask("apply", **VOICE), ask("apply", **dict(VOICE, title="another"))
    check(ask("decision", plan=first["plan"])["state"] == "replaced" and ask("decision", plan=second["plan"])["state"] == "waiting", "a newer plan takes the place of an older")
    press("mode", value=0)
    check(code(ask("apply", **VOICE)) == "only-listening" and code(ask("take_back")) == "only-listening" and ask("look")["mode"] == "listen", "on Listen it only looks")
    check(ask("decision", plan=second["plan"])["state"] == "declined", "and a question that was open is closed")

    print("\n-- the talk --")

    def chat(path, **body):
        status, text = send("POST", "/chat/" + path, json.dumps(body))
        return json.loads(text) if status == 200 else {"status": status}

    talk = press("chat")
    check(talk["lines"] == [] and talk["status"] == "no companion", "nothing is said yet, and no companion is there")
    check(press("widen", value=8) == {"fits": True, "wide": 12}, "so the talk is not shown, whatever its width")
    check(chat("next", seconds=0.2) == {"messages": []} and press("chat")["status"] == "", "a companion that asks is noticed, and gets nothing yet")
    answers = []
    waiting = threading.Thread(target=lambda: answers.append(chat("next", seconds=20)))
    waiting.start()
    time.sleep(0.5)
    press("types", text="make this darker")
    waiting.join(5)
    got = answers[0]["messages"] if answers else []
    check(len(got) == 1 and got[0]["text"] == "make this darker" and got[0]["selected"] == [], "what the player types reaches the companion that waits:", got)
    check(chat("next", seconds=0.1)["messages"] == [] and chat("next", after=0, seconds=0.1)["messages"] == got, "once, unless it asks again from before")
    check(press("chat")["status"] == "thinking", "the panel says that an answer is awaited")
    chat("say", doing="looking", more=True)
    check(press("chat")["status"] == "looking", "and what EL13 is busy with")
    chat("say", text="I would ", more=True)
    chat("say", text="lower the filter.", more=True)
    check(press("chat")["lines"][-1] == {"who": "el13", "text": "I would lower the filter.", "open": True}, "its answer comes piece by piece")
    chat("say")
    talk = press("chat")
    check([l["who"] for l in talk["lines"]] == ["you", "el13"] and not talk["lines"][-1]["open"] and talk["status"] == "", "and ends")
    check(send("GET", "/chat/next")[0] == 405 and send("POST", "/chat/other", "{}")[0] == 404 and send("POST", "/chat/say", "{no")[0] == 400, "wrong requests are answered so")
    check(send("POST", "/chat/say", "{}", {"Origin": "https://example.com"})[0] == 403, "and a web page is turned away here too")
    time.sleep(0.2)
    check(press("field")["wide"] == 20, "once a companion has asked, the panel makes room for the talk")
    check(press("widen", value=24) == {"fits": False, "wide": 20}, "but not where another module stands")

    def field(text):
        drawn = press("drafts", text=text)
        time.sleep(0.3)  # until the panel has made room
        return dict(press("field"), **drawn)

    empty, some, much = field(""), field("a break that stutters and skips, à la carte, " * 4), field("more and more words " * 200)
    check(empty["rows"] == 1 and field("a few words more")["rows"] == 2 and some["rows"] > 3 and some["tall"] > empty["tall"], "the field grows with what is typed:", (empty, some))
    check(much["rows"] > 8 and much["tall"] == empty["tall"] + 6 * 15 and much["tall"] + much["talk"] == empty["tall"] + empty["talk"],
          "up to eight lines, and what was said makes room:", much)
    check(much["top"] > 200 and much["clicked"] >= 3999 and empty["top"] == 0, "then it follows the caret, and a click finds its place in the text")
    check(field("") == empty, "and shrinks again")
    check(press("widen", value=0) == {"fits": True, "wide": 12}, "and puts it away again")

    print("\n-- many at once --")
    results = []
    many = [threading.Thread(target=lambda: results.append(ask("look").get("mode"))) for _ in range(12)]
    [t.start() for t in many], [t.join() for t in many]
    check(results == ["listen"] * 12, "twelve askers are all answered")
    times.sort()
    print(f"answers: usually {1000 * times[len(times) // 2]:.0f} ms, nine in ten within {1000 * times[9 * len(times) // 10]:.0f} ms")
    press("quit")
    check(rack.wait(15) == 0, "Rack closes cleanly")
finally:
    if rack.poll() is None:
        rack.kill()
        print("Rack had to be stopped")
print("\nAll is well." if not failures else f"\n{failures} failed.")
sys.exit(bool(failures))

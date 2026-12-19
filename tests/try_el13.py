"""Tries the EL13 prototype in a Rack of its own, with no sound: a temporary folder, and a patch without audio or MIDI.

    python tests/try_el13.py <temporary folder>

Close your own Rack first: Windows runs only one.
"""
import json, os, shutil, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
USER = Path(sys.argv[1]).resolve()
RACK = os.environ.get("RACK", "C:/Program Files/VCV/Rack2Free")
plugins, folder = USER / "plugins-win-x64", USER / "el13"
shutil.rmtree(plugins / "Symbiant", ignore_errors=True)
plugins.mkdir(parents=True, exist_ok=True)
folder.mkdir(exist_ok=True)
for old in folder.iterdir():
    old.unlink()
(USER / "log.txt").unlink(missing_ok=True)  # or Rack asks about the last crash, and waits
shutil.rmtree(USER / "autosave", ignore_errors=True)
shutil.copytree(HERE / "dist/Symbiant", plugins / "Symbiant")
fundamental = Path(os.environ["LOCALAPPDATA"]) / "Rack2/plugins-win-x64/Fundamental"
if not (plugins / "Fundamental").exists():
    shutil.copytree(fundamental, plugins / "Fundamental")
patch = {"version": "2.6.6", "modules": [
    {"id": 1, "plugin": "Symbiant", "model": "EL13", "version": "2.0.0", "params": [], "pos": [0, 0]},
    {"id": 2, "plugin": "Fundamental", "model": "VCO", "version": "2.6.4", "params": [{"id": 2, "value": 7.0}], "pos": [10, 0]},
    {"id": 3, "plugin": "Fundamental", "model": "Scope", "version": "2.6.4", "params": [], "pos": [30, 0]}],
    "cables": [{"id": 9, "outputModuleId": 2, "outputId": 0, "inputModuleId": 3, "inputId": 0, "color": "#ffffff"}]}
(USER / "try.vcv").write_text(json.dumps(patch))

failures, times = 0, []


def check(is_right, what, found=""):
    global failures
    failures += not is_right
    print("ok  " if is_right else "FAIL", what, found)


def ask(**request):
    began = time.time()
    (folder / "answer.json").unlink(missing_ok=True)
    (folder / "request.tmp").write_text(json.dumps(request))
    os.replace(folder / "request.tmp", folder / "request.json")
    while time.time() - began < 10:
        if rack.poll() is not None:
            raise SystemExit(f"Rack stopped by itself: {rack.poll()}, during {request.get('do')}")
        if (folder / "answer.json").exists():
            times.append(time.time() - began)
            try:
                return json.loads((folder / "answer.json").read_text())
            except (json.JSONDecodeError, PermissionError):
                pass
        time.sleep(0.005)
    raise SystemExit(f"no answer to {request.get('do')}")


def rack_now():
    a = ask(do="look")
    key = lambda x: x["id"]
    return {"modules": sorted([{k: v for k, v in m.items() if k != "selected"} for m in a["modules"]], key=key), "cables": sorted(a["cables"], key=key)}, a


VOICE = dict(do="build", title="a soft voice",
             modules=[dict(as_="out", plugin="Fundamental", model="Scope"), dict(as_="amp", plugin="Fundamental", model="VCA-1"),
                      dict(as_="env", plugin="Fundamental", model="ADSR", params={"Attack": 0.1, "Release": 0.7}),
                      dict(as_="tone", plugin="Fundamental", model="VCF", params={"Cutoff frequency": 0.6}),
                      dict(as_="osc", plugin="Fundamental", model="VCO", params={"Frequency": -12}), dict(as_="seq", plugin="Fundamental", model="SEQ3"),
                      dict(as_="move", plugin="Symbiant", model="Vagary", params={"Depth": 0.5})],
             cables=[("seq.CV 1", "osc.1V/octave pitch", "pitch"), ("seq.Trigger", "env.Gate", "timing"), ("osc.Triangle", "tone.Audio", "audio"),
                     ("tone.Lowpass filter", "amp.Channel", "audio"), ("env.Envelope", "amp.CV", "control"), ("amp.Channel", "move.Left / mono", "audio"),
                     ("move.Left", "out.Ch 1", "audio")])


def plan(p, **more):
    p = json.loads(json.dumps({**p, **more}).replace('"as_"', '"as"'))
    p["cables"] = [dict(zip(("from", "to", "kind"), c)) for c in p["cables"]]
    return p


rack = subprocess.Popen([RACK + "/Rack.exe", "-u", str(USER), str(USER / "try.vcv")], cwd=USER, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    start, a = rack_now()
    check(len(start["modules"]) == 3 and len(start["cables"]) == 1, "the patch is open")

    for what, bad in (("a knob that is not there", dict(modules=[*VOICE["modules"][:-1], dict(as_="move", plugin="Symbiant", model="Vagary", params={"Wobble": 1})])),
                      ("a value out of range", dict(modules=[*VOICE["modules"][:-1], dict(as_="move", plugin="Symbiant", model="Vagary", params={"Depth": 5})])),
                      ("a socket that is not there", dict(cables=[*VOICE["cables"], ("osc.Sine", "out.Nowhere", "audio")])),
                      ("a module nobody has", dict(modules=[*VOICE["modules"], dict(as_="x", plugin="Nobody", model="Nothing")]))):
        answer = ask(**plan(VOICE, **bad))
        check(not answer["ok"] and rack_now()[0] == start, f"{what} is refused and nothing changes:", f'{answer.get("where")}: {answer.get("why", "")[:70]}')

    answer = ask(**plan(VOICE))
    check(answer["ok"], "the whole voice is built", answer.get("why", ""))
    ids = answer["ids"]
    built, a = rack_now()
    new = sorted((m for m in a["modules"] if m["id"] in ids.values()), key=lambda m: (m["row"], m["hp"]))
    names = {v: k for k, v in ids.items()}
    print("     ", " ".join(f'{names[m["id"]]}@{m["hp"]:g}' for m in new))
    check(len(new) == 7 and len(a["cables"]) == 8, "seven modules and seven cables")
    check(all(m["row"] == 1 for m in new), "in the free row below")
    check(all(abs(x["hp"] + x["wide"] - y["hp"]) < 0.01 for x, y in zip(new, new[1:])), "side by side, without gaps or overlap")
    order = [names[m["id"]] for m in new]
    check(all(order.index(f.split(".")[0]) < order.index(t.split(".")[0]) for f, t, _ in VOICE["cables"]), "every cable runs from left to right")
    check(sorted({c["colour"][:7] for c in a["cables"]}) == sorted({"#ffffff", "#f3374b", "#ffb437", "#00b56e", "#3695ef"}), "each kind has its colour")
    check(a["undo"] == "EL13: a soft voice", "Rack's menu names it:", a["undo"])

    ask(do="undo")
    check(rack_now()[0] == start, "one undo takes all of it away")
    ask(do="redo")
    check(rack_now()[0] == built, "one redo brings all of it back, the same")
    for _ in range(25):
        ask(do="undo"); ask(do="redo")
    check(rack_now()[0] == built, "and twenty-five times more")

    mine = ask(**plan(dict(do="build", title="my own", modules=[dict(as_="scope", plugin="Fundamental", model="Scope")],
                           cables=[(f'#{ids["osc"]}.Sine', "scope.Ch 1", "audio"), ("#2.Sine", "scope.Ch 2", "audio")]), by="player"))
    check(mine["ok"], "the player adds something of their own to it", mine.get("why", ""))
    both = rack_now()[0]
    answer = ask(do="take back")
    after, _ = rack_now()
    left = {m["id"] for m in after["modules"]}
    check(answer["ok"] and left == {1, 2, 3, mine["ids"]["scope"]}, "take back removes EL13's modules and keeps the player's")
    check(len(after["cables"]) == 2, "and the player's cables that still have both ends")
    ask(do="undo")
    check(rack_now()[0] == both, "taking back can itself be undone, cables and all")
    check(not ask(do="nonsense")["ok"], "an unknown request is refused")
    times.sort()
    print(f"answers: usually {1000 * times[len(times) // 2]:.0f} ms, at most {1000 * times[-1]:.0f} ms (the first waits for Rack to open)")
    ask(do="quit")
    check(rack.wait(15) == 0, "Rack closes cleanly")
finally:
    if rack.poll() is None:
        rack.kill()
        print("Rack had to be stopped")
print("\nAll is well." if not failures else f"\n{failures} failed.")
sys.exit(bool(failures))

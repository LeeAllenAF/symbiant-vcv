# Working on Vagary

For players, there is the [README](README.md). What changed is in [CHANGELOG.md](CHANGELOG.md).

## Where things are

| | |
|---|---|
| `src/dsp/` | The sound. Knows nothing of Rack, and takes +-1 as full scale |
| `src/VagaryModule.cpp` | The module: knobs, sockets, CV, voices, and where they sit on the panel |
| `src/plugin.cpp` | Tells Rack which modules there are |
| `scripts/make_panel.py` | Draws `res/Vagary.svg`: change this, never the SVG |
| `presets/Vagary/` | The presets. The digits in front of a name sort them, and Rack hides them |
| `art/` | The logo as it was drawn |
| `src/El13Module.cpp`, `src/el13/`, `guide/` | EL13, which is not published yet: [docs/el13.md](docs/el13.md) |
| `tests/` | See below |

## Building

You need the [Rack SDK](https://vcvrack.com/downloads/) 2.6 or newer for your system, unpacked so that there is a `tools/Rack-SDK`
(git ignores it), or somewhere else with `RACK_DIR=<folder>`.

**For Windows, from WSL** with Debian or Ubuntu:

```bash
sudo apt install make jq zstd g++-mingw-w64-x86-64-posix
sh scripts/build.sh
```

**On Linux, macOS, or Windows with MSYS2**, with the tools from [VCV's guide](https://vcvrack.com/manual/PluginDevelopmentTutorial):

```bash
make dist
```

The plugin comes to `dist/Symbiant-<version>-<system>.vcvplugin`. Put it into the `plugins-<system>` folder in Rack's user folder (in
Rack: Help, Open user folder) and start Rack again. `make install` does the same.

**EL13 is left out of all of these.** It is in the source, but not in `plugin.json`, and is compiled only with `EL13=1`. From WSL,
`sh scripts/build_el13.sh` builds the plugin with it into the folder `dist/Symbiant`, for you to copy into Rack's plugins folder; it makes
no `.vcvplugin`, so that none is published by mistake. To publish EL13 one day: move `src/el13/manifest.json` into `plugin.json`, and
take the `ifdef EL13` out of the `Makefile` and `src/plugin.cpp`.

**GitHub builds it too**, for Windows, Linux and both kinds of Mac, with every push to `main`, every version tag and every pull
request, and tests the sound on Linux and Mac. The finished plugins are under Artifacts, at the foot of each run in
[Actions](https://github.com/LeeAllenAF/symbiant-vcv/actions). What it does is in `.github/workflows/build.yml`.

Only the Windows plugin has been tried in Rack so far.

## Testing

| | Needs | Checks |
|---|---|---|
| `sh tests/run.sh` | g++ | The sound: how far it strays, TOUCH, BLOOM, MIX, LEVEL, and what it costs |
| `sh tests/run.sh ../junk-synth` | the source of Junk Synth too | The same, and that it sounds like the original, sample for sample |
| `sh tests/run_module.sh` | Git Bash, WSL and Rack on Windows, after a build | The finished plugin: every CV input, 16 voices, sample rates, and that each preset is as loud as what goes in |
| `sh tests/run_el13.sh <temporary folder>` | Git Bash, WSL and Rack on Windows, with your own Rack closed | EL13 in a silent Rack of its own: building, undoing, taking back, refusing, who may ask, the ears, the guide and the talk. It leaves the plugin with EL13 in `dist/Symbiant` |
| `sh scripts/check_linux.sh` | g++ and the SDK | That the sources compile for Linux, EL13 too |

For a picture of the panel, close Rack and run it with `-t 2`: it saves one of every module in `screenshots`, in its user folder.

## Rules

- **Never change a slug**, nor the order of the knobs and sockets in `VagaryModule.cpp`. Patches keep them, and would break. Add at the end.
- **`process()` never allocates, locks or touches a file.** Only a change of the sample rate may allocate.
- **C++11**, which is what the Rack SDK builds with.
- **A new module goes into this plugin**: VCV wants all modules of one maker in one plugin.

## Publishing

1. Raise `version` in `plugin.json` (the first number is that of Rack: 2), and say what changed in `CHANGELOG.md`.
2. Build, run all the tests, and try it in Rack.
3. Commit, tag it `v<version>`, and push both. Wait until GitHub has built it for every system.
4. **The first time**, open an issue in [VCVRack/library](https://github.com/VCVRack/library/issues) with the plugin's slug, `Symbiant`,
   as its title, and the address of this repo, the version and the full commit hash in it. **After that**, write the new version and
   hash as a comment in the same issue.

VCV builds it for every system and publishes it.

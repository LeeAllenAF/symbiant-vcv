# Wander

By **Symbiant**. A stereo effect for [VCV Rack 2](https://vcvrack.com): a pitch that never sits quite still. It strays to places picked at random,
after waits of random length, so unlike a chorus it never comes round again. Alone it is an unsteady tape; beside the plain sound, a
chorus. It also listens: how hard you play can decide how far it strays and how bright it sounds.

It is the Wander of Junk Synth, and sounds the same sample for sample.

## The panel

Every setting has a knob, a small knob for how much its CV does (from -100 % to 100 %, nothing in the middle), and a CV socket.

| Setting | Does | One volt of CV, with the small knob fully up |
|---|---|---|
| **RATE** | New places per second, on average: 0.1 to 12 Hz | an octave: twice as many |
| **DEPTH** | How far it strays, at most about a semitone | 10 % |
| **SMOOTH** | Down it jumps to the next place, up it drifts there slowly | 10 % |
| **TOUCH** | Up: strays when played loud. Down: steady when loud, and strays as the notes fade | 20 %, of -100 to 100 |
| **BLOOM** | How much the sound closes and softens as the notes fade | 10 % |
| **WIDTH** | Down both sides stray together, up each on its own | 10 % |
| **MIX** | Down the plain sound, up only the strayed one | 10 % |
| **LEVEL** | How loud it comes out: -40 to 12 dB | 5.2 dB |

- **IN L** alone feeds both sides. Use both outputs to hear WIDTH.
- **Polyphonic**: each channel of a cable strays by itself and listens to its own note. A CV cable may have a channel for each too.
- TOUCH and BLOOM take +-5 V, what an ordinary oscillator gives, as full loudness. Put Wander after the VCA: before it there are no
  notes to listen to.

## Building

For Windows, from Debian or Ubuntu, which may be in WSL:

1. `sudo apt install make jq zstd g++-mingw-w64-x86-64-posix`
2. Unpack the [Rack SDK](https://vcvrack.com/downloads/) for Windows into `tools/`, so that there is a `tools/Rack-SDK`.
3. `sh scripts/build.sh`

Put the `.vcvplugin` file from `dist/` into `%LOCALAPPDATA%\Rack2\plugins-win-x64` and start Rack again. On Linux and macOS,
`make dist RACK_DIR=<the SDK>` should do; nobody has tried yet.

`python scripts/make_panel.py` draws the panel again.

## Testing

- `sh tests/run.sh` checks the sound, without Rack. `sh tests/run.sh ../junk-synth` also compares it with the original.
- `sh tests/run_module.sh`, from Git Bash, loads the finished plugin as Rack does and tries every CV socket.

## Licence

AGPL-3.0, like Junk Synth: see [LICENSE](LICENSE). The letters on the panel are drawn from Nunito, under the SIL Open Font License. The Symbiant name
and logo are not part of that: a changed version of your own needs a name and a mark of its own.

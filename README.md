# Vagary

**A pitch that never sits quite still.** A stereo, polyphonic effect for [VCV Rack 2](https://vcvrack.com), by Symbiant.

<img src="docs/vagary.png" alt="The panel of Vagary: eight knobs, each with a CV input and a small knob for its amount" width="300" align="right">

A chorus goes round and round, and after a while you hear the circle. Vagary has no circle. It sends the pitch to places picked at
random, after waits of random length, and it never repeats.

- **Alone** it is a worn tape: from a faint unsteadiness to a cassette left in the sun.
- **Beside the plain sound** it is a chorus that never comes round again.
- **It listens to how you play.** Loud notes can stray while soft ones keep still, or the other way round, and a note can darken as it
  fades.
- **Every setting has a CV input**, with a knob for how much the CV does.
- **Every voice strays by itself**, up to 16 of them. A chord moves like a group of players, not like one tape.

## Start here

1. Patch your voice, **after its VCA**, into **IN L**. One cable is enough: it feeds both sides.
2. Patch **OUT L** and **OUT R** to your mixer.
3. Right-click the panel, choose **Preset**, and try a few.
4. Turn **DEPTH** for how far the pitch strays, and **MIX** to go from chorus to tape.

<br clear="right">

## The settings

| Knob | What it does | Range |
|---|---|---|
| **RATE** | How often it picks a new place, on average | 0.1 to 12 Hz |
| **DEPTH** | How far the pitch strays, at most about a semitone | 0 to 100 % |
| **SMOOTH** | How it gets there. Down it jumps, up it drifts. Near the top you only hear it beside the plain sound, with MIX in the middle | 0 to 100 % |
| **TOUCH** | Up: strays when you play loud. Down: steady when loud, and strays as the notes fade. In the middle it takes no notice | -100 to 100 % |
| **BLOOM** | How much the sound darkens and softens as the notes fade | 0 to 100 % |
| **WIDTH** | Down, both sides stray together. Up, each goes its own way | 0 to 100 % |
| **MIX** | Down, only the plain sound. Up, only the strayed one | 0 to 100 % |
| **LEVEL** | How loud it comes out | -40 to 12 dB |

### CV

The socket under each knob takes its CV. The small knob between them sets how much the CV does, from -100 % to 100 %. It starts in the
middle, where the CV does **nothing**: turn it first.

With the small knob fully up:

- **RATE** doubles with each volt.
- **All the others** go through their whole range in 10 V. For LEVEL that is 5.2 dB a volt.

### Inputs and outputs

| Socket | |
|---|---|
| **IN L** | The left side, or a mono sound: it feeds both sides while IN R is empty |
| **IN R** | The right side |
| **OUT L, OUT R** | With a mono sound, take both to hear WIDTH |

**Bypass**, in the right-click menu, lets the sound through untouched.

## Presets

Right-click the panel and choose **Preset**. A preset sets the eight large knobs and leaves your CV amounts as they are.

| Preset | |
|---|---|
| **Worn tape** | A little unsteady, like a tape that has been played often |
| **Broken cassette** | It jumps, it warbles, it dulls |
| **Endless chorus** | Wide and bright, and never comes round |
| **Slow tides** | Very slow and deep, for pads |
| **Fading memory** | Steady when you strike, then it strays and darkens as the note dies |
| **Lean in** | Keeps still for soft notes, and bends when you play hard |
| **Soft touch** | Hardly any straying: each note simply closes as it fades |
| **Nervous strings** | Fast and restless |

## Things to try

- **An envelope into DEPTH**, so that each note starts in tune and then loses its way.
- **Velocity into TOUCH or BLOOM**, so that your hands decide.
- **A slow LFO or a random voltage into RATE**: restless for a while, then calm.
- **A polyphonic CV into DEPTH**, so that only some notes of the chord stray.

## Good to know

- **Put it after the VCA.** TOUCH and BLOOM listen to the loudness of the notes, and before the VCA there is nothing to hear: an
  oscillator is always equally loud. They take +-5 V as full loudness.
- **Polyphonic in means polyphonic out.** Mix each output down, for example with VCV Sum, before an audio module.
- **The sound comes out about 12 ms late**, as with any chorus or tape effect. With MIX all the way down it is not late at all.
- **In mono**, the two sides partly cancel each other while they are apart. Turn WIDTH down if you take one output, or add them up.

## Getting it

Vagary is not in the VCV Library yet. Until it is, build it yourself: [DEVELOPING.md](DEVELOPING.md) says how.

## Something wrong, or an idea?

[Open an issue](https://github.com/LeeAllenAF/symbiant-vcv/issues). Say which version of Rack you have and on what system, and if you can,
add a small patch that shows it.

**Want to help?** [CONTRIBUTING.md](CONTRIBUTING.md) says how. Report a security problem privately, as [SECURITY.md](SECURITY.md) says.

## Licence

Free and open source, under the [AGPL-3.0](LICENSE). The letters on the panel are drawn from Nunito, under the SIL Open Font License.
The Symbiant name and logo are not part of that: a changed version of your own needs a name and a mark of its own.

Vagary was first an effect in Junk Synth, called Wander, and sounds the same here, sample for sample.

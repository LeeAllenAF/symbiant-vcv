---
title: Listening through EL13
description: What the numbers of listen mean, how to compare before with after, what to do about what stands out, and what numbers cannot tell. Read before judging a sound or a mix.
---

# Listening through EL13

EL13 measures what is plugged into its two inputs, and remembers the last minute of it, in memory only. You cannot hear: the numbers find
problems and confirm changes, and the person's ears decide.

## Ask for the right stretch

- **Whole bars**, and the same length every time. A bar of 4/4 is `240 / tempo` seconds: 1.38 s at 174, 2 s at 120.
- `next: true` waits for new sound. Use it after a change, or the change is mixed with what was before.
- Seconds are seconds of sound. Without an audio device Rack runs slower than the time of day, and `next` waits longer.
- `ago` reaches back: "what was that?" is `seconds: 4, ago: 2` a moment later.
- `keep: "before"`, then change, then `against: "before"`: the answer has the differences.

## The numbers

Levels are in dB below 10 V, which is full scale at an audio interface.

| | Means | Useful to know |
|---|---|---|
| `loudness_lufs` | how loud it is to the ear, over the stretch | while working, -20 to -14 is comfortable. 10 more sounds twice as loud |
| `loudest_lufs`, `loudest_ago` | the loudest 3 seconds, and when | finds the moment that jumped out |
| `true_peak_db` | the highest point, also between samples | above -1 an audio interface is about to clip |
| `crest_db` | peak over average | drums 12 to 20; a pad 6 to 10; under 6 is squashed |
| `steady_volts` | constant voltage, left and right | above a quarter of a volt is worth removing |
| `bands` | the energy in eight bands, in dB and as a share | compare them, never read them alone: low bands always hold the most |
| `brightness_hz` | where the weight of the spectrum lies | up is brighter, for the same note |
| `correlation` | 1 both sides alike, 0 unrelated, below 0 against each other | wide pads are near 0.3; a mix is usually above 0.5 |
| `low_correlation` | the same below 150 Hz | keep near 1 |
| `mono_loss_db` | what is lost when both sides are added | above 4 a phone's speaker loses the part |
| `pitch` | the note of a single voice, and how sure | nothing for chords and drums. An octave wrong is the usual mistake |

`stands_out` says the same in words, the worst first. Nothing there means that nothing is broken, not that it is good.

## Compare

- One change at a time, the same stretch of music, and differences rather than targets.
- Kick and bass: together, the two low bands must hold at least as much as the stronger alone. Less, and they cancel.
- A part that should sit under another: some dB of loudness less, or its weight in another band.
- Louder nearly always seems better. Match the loudness before you compare two versions.

## What numbers cannot tell

Whether it is good, whether a note is wrong, whether it grooves. Say what you measured, how sure it is, and ask.

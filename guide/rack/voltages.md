---
title: Voltages in Rack
description: What the numbers on a cable mean - audio, pitch, gates, triggers, control voltage, polyphonic cables, and how loud is loud. Look here when a cable carries the wrong kind of thing or a level is off.
---

# Voltages in Rack

From [VCV's voltage standards](https://vcvrack.com/manual/VoltageStandards), and from measuring patches.

| What | Volts | Notes |
|---|---|---|
| **Audio** | about -5 to 5 V | 10 V is full scale at an audio interface: an oscillator alone peaks at -6 dB |
| **Pitch** | 1 V an octave, 0 V is C4 (261.63 Hz) | a semitone is 1/12 V = 0.08333. A3 is -0.25, F1 is -2.5833 |
| **Gate** | 0 or 10 V, high while a note is held | |
| **Trigger** | 10 V for 1 ms | starts something; does not hold it |
| **Control, one way** | 0 to 10 V | envelopes, velocity, macros |
| **Control, both ways** | -5 to 5 V | LFOs, random, pitch bend |

Inputs take a gate as high above 1 to 2 V, and as low again below 0.1 V.

## Pitch as numbers

`volts = (midi note - 60) / 12`

| C | C# | D | Eb | E | F | F# | G | Ab | A | Bb | B |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | 0.0833 | 0.1667 | 0.25 | 0.3333 | 0.4167 | 0.5 | 0.5833 | 0.6667 | 0.75 | 0.8333 | 0.9167 |

Add or take 1 for each octave. A bass lives from about -3 to -1.5 V, a lead from -0.5 to 1.5 V.

## Cables with several channels

- A cable carries 1 to 16 channels. A module that is polyphonic works on each by itself.
- **Merge** makes one cable of several, **Split** takes it apart, **Sum** adds all up to one.
- A polyphonic sound into an audio interface lands on separate outputs: Sum it first, each side by itself. Many mixers sum by themselves.
- A mono control goes to every channel.

## Several cables in one input

They are added up. Good for a transposition on top of a melody; a surprise when it was meant to replace.

## Levels to aim for

- Each part 10 to 20 dB below full scale; the whole mix peaking around -6 to -3 dB.
- Four voices at 5 V each can reach 20 V. Turn down before the mixer, not after.

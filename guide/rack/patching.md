---
title: Patching that works
description: How common things are wired in Rack - a voice, a bass, a chord pad, sends, a launcher - with what goes wrong and how to notice it. Read before building a voice or a sequence, and when something is silent, late or thumps.
---

# Patching that works

What is marked **[measured]** was seen in real patches with Rack 2.6.6 in December 2026. Other versions may differ.

## A voice

sequencer or keyboard -> oscillator -> filter -> amplifier -> effects -> mixer, with a gate into an envelope, and the envelope into the
amplifier and, a little, the filter.

| Part | Begin with |
|---|---|
| **Sub bass** | triangle or sine, low-pass near 200 Hz, sustain full, release about 100 ms, mono, no distortion if it must work on small speakers |
| **Pluck** | short decay, no sustain, the envelope opening the filter by a third |
| **Pad** | four voices, attack 200 ms or more, long release, low-pass near 600 Hz moved by an LFO of 10 s or slower, high-pass at 150 Hz to leave room for the bass |
| **Lead** | one voice, some sustain, a delay send |

## Time

- **Most sequencers move on at the first clock after a reset. [measured]** What is to sound first belongs in step 2 of SEQ3: write the notes one
  step late, or the music is a step ahead of the bar.
- **A trigger lasts 1 ms, and an envelope hardly opens on it. [measured]** SEQ3 and many others give triggers: put Fundamental **Gates**
  between, with the length of the note. Its knob is in powers of two: seconds = 2 to the knob, so -2 is a quarter of a second.
- **Every cable takes one sample. [measured]** When a CV has to be there before a clock, as a pattern number before the first step of the bar, give
  the clock the longer way, such as through two rows of Mutes.
- A clock at 4 per beat is sixteenths; one every 4 beats is the bar of 4/4.
- Give every sequencer the clock's reset too, or parts drift apart after a stop.
- Between rests, hold the pitch of the note before: a release that jumps to another note is heard.

## Level and voltage

- **An oscillator may carry a constant voltage. [measured]** Fundamental's VCO gave about 2 V with its sawtooth. It takes headroom and thumps with every
  note: a high-pass before the amplifier removes it. `listen` tells.
- **A sampler that is stopped can hold its last voltage. [measured]** A low cut at 25 Hz on its mixer track removes it.
- **A send effect is wet only.** With dry sound in it, the send makes everything louder instead of wetter.
- Effects that follow loudness, such as Vagary's TOUCH and BLOOM, belong after the amplifier.

## Scenes

A launcher that gives a voltage per button (Bidoo sAiSOn, Bogaudio PGMR) can choose patterns, levels and filters at once: one voltage for the
pattern, others for how bright and how loud. Let it change on the bar's clock.

## When something is wrong

| What | Look for |
|---|---|
| Silent | is the clock running; does the envelope get a gate; is the amplifier's CV plugged in; is the mixer's track up |
| One ear only | the right output not plugged in, or plugged in twice on one side |
| Weak, clicky notes | a trigger where a gate belongs |
| Wrong first note after a stop | the sequencer's first step |
| A thump on each note | constant voltage before the amplifier |
| Only some notes of a chord | a polyphonic cable into an audio interface without Sum |
| Never in time | two clocks, or a missing reset |

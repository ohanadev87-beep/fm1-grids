# GridBOX: specification

## What it is

GridBOX is a six-part drum machine for the M-VAVE FM-1 with a sequencer closely following Mutable Instruments Grids
(by Emilie Gillet, GPL-3.0). The player moves over a two-dimensional map of 64 drum patterns, sets how densely each
drum is filled, and adds chaos. The map patterns are new and cover common electronic rhythms. Each drum has its own
sound, envelopes and insert effect; LFOs and a modulation matrix animate them.

Drums: 1 kick (BD), 2 snare (SD), 3 hi-hat (HH), 4 perc 1 (P1), 5 perc 2 (P2), 6 perc 3 (P3).

## The sequencer

- Map: 8 × 8 nodes. Each node holds 32 steps (16th notes, two bars) of level 0..255 for each of the 6 drums
  (64 × 6 × 32 = 12 KB of flash).
- X and Y are 0..255. The level of a step is the bilinear blend of the four surrounding nodes. Y = 0 is house, 255 dub; the patterns are in
  `firmware/app/map.c`, written as text.
- Fill (density) per drum, 0..255: a step fires when its level is above 255 − fill. Levels above 192 are accented.
- Chaos, 0..255: at the start of each pattern cycle every drum gets a random offset (up to 63 at full chaos) added to
  its levels; steps at level 0 stay silent.
- Swing 50..75 %. Tempo 40..240 BPM.
- Step overrides (per scene): each step of each drum is AUTO (from the map), ON, ACCENT or OFF.
- Style regions of the map, neighbours chosen to blend well (rows of Y, variations along X): house, garage, techno,
  electro, breakbeat, drum and bass, trap / hip-hop, dub / half-time. The patterns are written for this project.

## Controls

Keys, F3..G5: 16 white, 11 black.

| Control | Main page | Other pages |
| --- | --- | --- |
| White keys 1–6 | Mute / unmute drum 1–6 | Same, except on STEPS |
| White keys 7–12 | Play drum 1–6 by hand | Same, except on STEPS |
| White keys 1–16 | (see above) | STEPS: cycle a step AUTO → ON → ACCENT → OFF |
| Black keys 1–6 | Hold: full fill for that drum | Select drum 1–6 |
| SELECT | Map X | Sound, FX, ENV: select drum. LFO: select LFO. MATRIX: select slot |
| ALGORITHM | Map Y | Sound: engine. FX: effect type. MATRIX: source |
| PRESETS | Choose a scene (loads it) | Same |
| KNOB 1–4 | Page 1: fill of drums 1–4. Page 2: fill of drums 5, 6, chaos, swing | The page's four parameters |
| MASTER pot | Volume | Volume |

| Button | Action |
| --- | --- |
| HOME | Main page; pressed there, toggles page 1 / 2 |
| EDIT | SOUND page |
| FX | FX page |
| ENV | ENVELOPE page |
| LFO | LFO page |
| SCL | MATRIX page |
| SEQ | STEPS page |
| GLO | GLOBAL page (tempo, MIDI, options) |
| PLAY | Start / stop |
| REC | While playing, pad hits are written as step overrides |
| ARP | Hold: roll the selected drum in 16th notes |
| SAVE | Hold 1 s: save to the shown scene. Hold and turn PRESETS: choose another target slot; release to save |
| OCT− / OCT+ | Previous / next sub-page; on STEPS, steps 1–16 / 17–32 |

OCT− + OCT+ held 5 s stays reserved for recovery.

PRESETS loads a scene as it is turned; while playing, the change happens at the next bar. Unsaved edits of the
previous scene are lost on loading. Turning to an empty slot loads nothing: what is playing stays, ready to be saved
there. On the GLOBAL page KNOB 1..4 are tempo, clock source, MIDI channel and note output; ALGORITHM switches TRS MIDI
in.

## Screens (240 × 240, black background with the HI-CON palette, one colour per drum)

- **Main:** the 8 × 8 map with a cursor at X / Y and the style name; six fill bars with mute marks and hit flashes;
  scene number, tempo, play state; page 1 / 2 marking the four values on the knobs.
- **Steps:** 32 steps of the selected drum (16 at a time) showing level, hit, accent, override and playhead; small
  rows for the other drums.
- **Sound:** drum, engine; page 1: tune, decay, tone, colour; page 2: level, pan.
- **FX:** drum, effect type, up to four parameters.
- **Envelope:** amplitude envelope (attack, decay) and modulation envelope (attack, decay) of the drum, drawn.
- **LFO:** LFO 1 or 2: shape, rate, sync, phase reset; waveform drawn.
- **Matrix:** a table of 8 slots: source, destination, drum, amount.
- **Global:** tempo, clock source (auto / internal), MIDI channel, note output on / off, TRS MIDI in.

## Sound

- One voice per drum, 6 voices, stereo output. No audio input.
- Sound engines are chosen later, from those used in other FM-1 firmwares. Engines sit behind one interface
  (trigger, render, four parameters) so they can be added without touching the sequencer. Version 1 starts with a
  simple synthesized kit as a placeholder: kick, snare, hat, clap, tom, rim.
- Insert effect per drum, one of: off, drive, wavefold, bit crush, sample-rate reduce, low-pass, high-pass,
  ring modulation, short comb. No shared delay or reverb in version 1.
- Modulation: 2 global LFOs; per drum one modulation envelope; matrix of 8 slots.
  - Sources: LFO 1, LFO 2, mod envelope, accent, random per hit, map X, map Y.
  - Destinations: per drum tune, decay, tone, colour, level, pan, FX amount, fill; global X, Y, chaos, swing.

## Timing

A sample-counting clock in the audio interrupt, 24 PPQN inside, 32-step pattern. With MIDI clock arriving (clock
source auto), the sequencer follows its tempo, start and stop.

## Storage

- 16 scenes: X, Y, the six fills, chaos, swing, tempo, mutes, step overrides, sound, envelope, effect, LFO and
  matrix settings.
- The last state, restored after power-off; written when playback stops or after a few seconds without changes
  while stopped, to spare the flash.
- Global settings.

## MIDI

- In, over USB and TRS: notes 36, 38, 42, 39, 45, 37 (drums 1–6) on the set channel (default 10); clock, start,
  stop, continue.
- Out, over USB: the same notes for sequenced and played hits; clock, start, stop when on internal clock.

## Open questions

- Which sound engines from other FM-1 firmwares, and how many fit the audio interrupt's time with six voices and
  six inserts.
- Whether a shared delay / reverb is wanted later.
- MIDI CC mapping.

## Out of scope for version 1

Grids' Euclidean mode, song chains, samples, shared send effects, incoming MIDI CC control.

## Milestones

Each one can be tested and heard in the emulator.

1. Skeleton: every page and control visible, one drum sounding, scene storage.
2. The sequencer: map engine, first 16 patterns, fills, chaos, swing, mutes, placeholder kit.
3. The full 64-pattern map.
4. Step overrides, live record, roll, scenes and last state.
5. MIDI in, out and clock.
6. Sound and envelope pages, insert effects.
7. LFOs and modulation matrix.
8. The chosen sound engines.

# GridBOX: specification

## What it is

GridBOX is a four-part drum machine for the M-VAVE FM-1 with a sequencer closely following Mutable Instruments Grids
(by Emilie Gillet, GPL-3.0). The player moves over a two-dimensional map of 49 drum patterns, sets how densely each
drum is filled, and adds chaos. The map patterns are new and cover common electronic rhythms. Each drum has its own
sound, envelopes and insert effect; LFOs and a modulation matrix animate them.

Drums: 1 kick (BD), 2 snare (SD), 3 hi-hat (HH), 4 perc (PC).

## The sequencer

- Map: 7 × 7 nodes. Each node holds 32 steps (16th notes, two bars) of level 0..255 for each of the 4 drums
  (49 × 4 × 32 = 6 KB of flash).
- X and Y are 0..255. The level of a step is the bilinear blend of the four surrounding nodes.
- Fill (density) per drum, 0..255: a step fires when its level is above 255 − fill. Levels above 192 are accented.
- Chaos, 0..255: at the start of each pattern cycle every drum gets a new random number, and chaos sets how much of it
  (up to 63) is added to its levels; steps at level 0 stay silent. The knob acts at once, and PLAY starts with the
  pattern that the screen shows.
- Swing 50..75 %. Tempo 40..240 BPM.
- Step overrides (per scene): each step of each drum is AUTO (from the map), ON, ACCENT or OFF.
- The map is built as Grids' is: no axis has a name, every place is a groove, near places are alike and the corners
  (half time, jungle, samba, footwork) are far apart. It is made from 16 rhythms written for this project, one on every
  second node; `tools/gen_map.py` holds them, works out the nodes between and writes `firmware/app/map.c`. The screen
  names the nearest rhythm:

  | | X 0 | X 85 | X 170 | X 255 |
  | --- | --- | --- | --- | --- |
  | Y 0 | half time | trap | boom bap | jungle |
  | Y 85 | one drop | hip hop | funk | drum and bass |
  | Y 170 | dancehall | afrobeat | 2-step | electro |
  | Y 255 | samba | baile funk | house | footwork |

  Four on the floor is kept to the house node, under 3 % of the map. At a medium fill (128) every drum sounds everywhere.

## Controls

Keys, F3..G5: 16 white, 11 black.

| Control | Main page | Other pages |
| --- | --- | --- |
| Black keys 1–4 | Mute / unmute drum 1–4 (lit: heard) | Same |
| White keys 1–16 | Kept for later functions | STEPS: cycle a step AUTO → ON → ACCENT → OFF |
| SELECT | Map X | Steps, sound, FX, ENV: select drum. LFO: select LFO. MATRIX: select slot. GLOBAL: swing |
| ALGORITHM | Map Y | Sound: engine. FX: effect type. MATRIX: source |
| PRESETS | Choose a scene (loads it) | Same |
| KNOB 1–4 | Page 1: X, Y, chaos, all fills. Page 2: fill of drums 1–4 | The page's four parameters |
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
| REC | While playing, hits by hand are written as step overrides (no key plays a drum at present) |
| ARP | Hold: roll the selected drum in 16th notes |
| SAVE | Hold 1 s: save to the shown scene. Hold and turn PRESETS: choose another target slot; release to save |
| OCT− / OCT+ | Previous / next sub-page; on STEPS, steps 1–16 / 17–32 |

OCT− + OCT+ held 5 s stays reserved for recovery.

KNOB 4 on the main page 1 moves all four fills together and keeps their balance: a drum that reaches an end waits there
while the others go on, and the balance comes back when the knob does. Changing one fill, or loading a scene, starts a
new balance.

PRESETS loads a scene as it is turned; while playing, the next step is the new scene's first and the
pattern goes on from its place. Unsaved edits of the previous scene are lost on loading. Turning to an empty slot loads nothing: what is playing stays, ready to be saved
there. On the GLOBAL page KNOB 1..4 are tempo, clock source, MIDI channel and note output; ALGORITHM switches TRS MIDI
in.

## Screens (240 × 240, black background with the HI-CON palette, one colour per drum)

On every page: at the top the page's name (main: the nearest rhythm's), scene, tempo and play state (red: REC is on); at the bottom the
four parameters of KNOB 1–4. A short message takes the top line's place. Between them:

- **Main:** the pattern as it sounds now, 32 steps of the four drums, from the map, the fills, this cycle's chaos and the
  step overrides: a tall bar is an accent, a short one a normal hit, a dash silence. Muted drums are grey. Behind it the
  7 × 7 map's grid with a dot at X / Y and the four nodes around it lighter; the playhead while playing.
- **Steps:** 32 steps of the selected drum (16 at a time) showing hit, accent, override and playhead; small rows for all
  drums. The knobs are the four fills.
- **Sound:** drum, engine; page 1: tune, decay, tone, colour; page 2: level, pan.
- **FX:** drum, effect type, up to four parameters.
- **Envelope:** amplitude envelope (attack, decay) and modulation envelope (attack, decay) of the drum, drawn.
- **LFO:** LFO 1 or 2: shape, rate, sync, phase reset; waveform drawn.
- **Matrix:** a table of 8 slots: source, destination, drum, amount; the selected one's are on the knobs.
- **Global:** tempo, clock source (auto / internal), MIDI channel, note output on / off, TRS MIDI in.

## Sound

- One voice per drum, 4 voices, stereo output. No audio input.
- Sound engines are chosen later, from those used in other FM-1 firmwares. Engines sit behind one interface
  (trigger, render, four parameters) so they can be added without touching the sequencer. Version 1 starts with a
  simple synthesized kit as a placeholder: kick, snare, hat, rim.
- Insert effect per drum, one of: off, drive, wavefold, bit crush, sample-rate reduce, low-pass, high-pass,
  ring modulation, short comb. No shared delay or reverb in version 1.
- Modulation: 2 global LFOs; per drum one modulation envelope; matrix of 8 slots.
  - Sources: LFO 1, LFO 2, mod envelope, accent, random per hit, map X, map Y.
  - Destinations: per drum tune, decay, tone, colour, level, pan, FX amount, fill; global X, Y, chaos, swing.

## Timing

A sample-counting clock in the audio interrupt, 24 PPQN inside, 32-step pattern. With MIDI clock arriving (clock
source auto), the sequencer follows its tempo, start and stop.

## Storage

- 16 scenes: X, Y, the four fills, chaos, swing, tempo, mutes, step overrides, sound, envelope, effect, LFO and
  matrix settings.
- The last state, restored after power-off; written when playback stops or after a few seconds without changes
  while stopped, to spare the flash.
- Global settings.

## MIDI

- In, over USB and TRS: notes 36, 38, 42, 37 (drums 1–4) on the set channel (default 10); clock, start,
  stop, continue.
- Out, over USB: the same notes for sequenced and played hits; clock, start, stop when on internal clock.

## Open questions

- Which sound engines from other FM-1 firmwares, and how many fit the audio interrupt's time with four voices and
  four inserts.
- Whether a shared delay / reverb is wanted later.
- MIDI CC mapping.

## Out of scope for version 1

Grids' Euclidean mode, song chains, samples, shared send effects, incoming MIDI CC control.

## Milestones

Each one can be tested and heard in the emulator.

1. Skeleton: every page and control visible, one drum sounding, scene storage.
2. The sequencer: map engine, first 16 patterns, fills, chaos, swing, mutes, placeholder kit.
3. The full 49-pattern map.
4. Step overrides, live record, roll, scenes and last state.
5. MIDI in, out and clock.
6. Sound and envelope pages, insert effects.
7. LFOs and modulation matrix.
8. The chosen sound engines.

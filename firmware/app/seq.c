/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ohanadev87-beep */
/* The clock and the sequencer (audio ISR): 32 steps of 16th notes with swing, counted in samples, plus what the main
 * loop asks for (pad hits, start / stop, roll, record) and MIDI notes in and out. Version 0.1 plays the step
 * overrides only; the map's patterns are the next milestone (docs/SPEC.md). */

static const uint8_t DRUM_NOTE[NDRUM] = {36, 38, 42, 39, 45, 37};

static struct {
    /* main loop -> ISR */
    volatile uint8_t play, rec, roll, stop_req;
    volatile uint8_t pad[NDRUM];     /* counts up per pad press; the ISR compares with pad_seen */
    /* ISR -> main loop */
    volatile uint8_t step;           /* the step sounding now, 0 .. 31 */
    volatile uint8_t hits[NDRUM];    /* counts every hit (the screen's and LEDs' flashes) */
    /* the ISR's own */
    uint8_t pad_seen[NDRUM], running;
    uint32_t acc, roll_acc;
} seq;

#define STEP_UNIT ((uint32_t)FS * 15u * 2u)      /* acc grows by frames * bpm * 100: a straight 16th is UNIT * 50 */

static __attribute__((noinline)) void hit(uint32_t d, uint32_t vel)
{
    drum_trigger(d, vel);
    seq.hits[d]++;
    if (gl.note_out) {
        midi_out(0x90u | (gl.channel - 1u), DRUM_NOTE[d], vel);
        midi_out(0x80u | (gl.channel - 1u), DRUM_NOTE[d], 0);
    }
}

static __attribute__((noinline)) void seq_step(uint32_t s)
{
    uint32_t d;
    seq.step = (uint8_t)s;
    for (d = 0; d < NDRUM; d++) {
        uint32_t o = st.over[d][s];
        if ((o == STEP_ON || o == STEP_ACCENT) && !((st.mutes >> d) & 1u))
            hit(d, o == STEP_ACCENT ? VEL_ACCENT : VEL_NORMAL);
    }
}

static __attribute__((noinline)) void seq_midi(uint32_t pkt, uint32_t source)
{
    uint32_t type = (pkt >> 8) & 0xF0u, ch = (pkt >> 8) & 0x0Fu;
    uint32_t note = (pkt >> 16) & 0x7Fu, vel = (pkt >> 24) & 0x7Fu, d;
    if (pkt == MIDI_LOST || (source == 2u && !gl.trs_in))
        return;                                  /* drums have no held notes: nothing to release */
    if (type != 0x90u || !vel || ch != gl.channel - 1u)
        return;
    for (d = 0; d < NDRUM; d++)
        if (DRUM_NOTE[d] == note) {              /* (no note back out: a loop would feed itself) */
            drum_trigger(d, vel);
            seq.hits[d]++;
        }
}

static void seq_block(uint32_t n)
{
    uint32_t d, len;
    if (seq.stop_req) {
        seq.stop_req = 0;
        seq.play = seq.roll = 0;
        drums_silence();
        for (d = 0; d < NDRUM; d++)
            seq.pad_seen[d] = seq.pad[d];
    }
    for (d = 0; d < NDRUM; d++)
        if (seq.pad_seen[d] != seq.pad[d]) {
            seq.pad_seen[d] = seq.pad[d];
            hit(d, VEL_ACCENT);
            if (seq.rec && seq.running)
                st.over[d][seq.step] = STEP_ON;
        }
    if (!seq.play)
        seq.running = 0;
    else if (!seq.running) {
        seq.running = 1;
        seq.acc = 0;
        seq_step(0);
    } else {
        len = STEP_UNIT * ((seq.step & 1u) ? 100u - st.swing : st.swing);
        seq.acc += n * st.bpm * 100u;
        if (seq.acc >= len) {
            seq.acc -= len;
            seq_step((seq.step + 1u) % NSTEP);
        }
    }
    if (!seq.roll)
        seq.roll_acc = STEP_UNIT * 50u;          /* the first hit comes at once */
    else {
        if (seq.roll_acc >= STEP_UNIT * 50u) {
            seq.roll_acc -= STEP_UNIT * 50u;
            hit(st.drum, VEL_NORMAL);
        }
        seq.roll_acc += n * st.bpm * 100u;
    }
}

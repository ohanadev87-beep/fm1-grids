/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ohanadev87-beep */
/* The clock and the sequencer (audio ISR): 32 steps of 16th notes with swing, counted in samples, plus what the main
 * loop asks for (pad hits, start / stop, roll, record) and MIDI notes in and out. A step's level is the blend of the
 * map's four nodes around X / Y (map.c) plus the drum's chaos offset; a step override replaces it (docs/SPEC.md). */

static const uint8_t DRUM_NOTE[NDRUM] = {36, 38, 42, 37};

static struct {
    /* main loop -> ISR */
    volatile uint8_t play, rec, roll, stop_req;
    volatile uint8_t full;          /* a bit per drum: full fill while its black key is held */
    volatile uint8_t pad[NDRUM];     /* counts up per pad press; the ISR compares with pad_seen */
    volatile uint8_t scene_req;      /* scene_next is complete: the next step takes it and clears this */
    /* ISR -> main loop */
    volatile uint8_t step;           /* the step sounding now, 0 .. 31 */
    volatile uint8_t hits[NDRUM];    /* counts every hit (the screen's and LEDs' flashes) */
    volatile uint8_t offset[NDRUM];  /* chaos: added to the drum's levels for one pattern cycle */
    /* the ISR's own */
    uint8_t pad_seen[NDRUM], running;
    uint32_t acc, roll_acc, rnd;
} seq;
static state_t scene_next;           /* the scene waiting for the next step: the main loop writes it only while
                                      * scene_req is 0 */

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

static uint32_t map_level(char c)
{
    return c == 'X' ? 255u : c == 'x' ? 200u : c == 'o' ? 160u : c == '+' ? 110u : c == '-' ? 70u : c == ',' ? 30u : 0u;
}

/* X or Y 0 .. 255 as a place on the map in 1/256 nodes: 0 .. (MAP_N - 1) * 256, both ends exact */
static uint32_t map_pos(uint32_t v)
{
    v *= MAP_N - 1u;
    return v + ((v + MAP_N - 1u) >> 8);
}

/* drum d's level 0 .. 255 at step s: the bilinear blend of the four nodes around X / Y (node i sits at 255 i / 6) */
static __attribute__((noinline)) uint32_t map_blend(uint32_t d, uint32_t s)
{
    uint32_t px = map_pos(st.x), py = map_pos(st.y);
    uint32_t i = px >> 8, j = py >> 8, fx, fy, top, bottom;
    i = i > MAP_N - 2u ? MAP_N - 2u : i;
    j = j > MAP_N - 2u ? MAP_N - 2u : j;
    fx = px - (i << 8);
    fy = py - (j << 8);
    top = map_level(MAP[j][i][d][s]) * (256u - fx) + map_level(MAP[j][i + 1u][d][s]) * fx;
    bottom = map_level(MAP[j + 1u][i][d][s]) * (256u - fx) + map_level(MAP[j + 1u][i + 1u][d][s]) * fx;
    return (top * (256u - fy) + bottom * fy) >> 16;
}

/* what step s of drum d does, mutes aside: 0 = silent, else the velocity (also what the STEPS page shows) */
static __attribute__((noinline)) uint32_t step_vel(uint32_t d, uint32_t s)
{
    uint32_t o = st.over[d][s], level, fill;
    if (o != STEP_AUTO)
        return o == STEP_ON ? VEL_NORMAL : o == STEP_ACCENT ? VEL_ACCENT : 0u;
    level = map_blend(d, s);
    if (level)
        level += seq.offset[d];
    level = level > 255u ? 255u : level;
    fill = (seq.full >> d) & 1u ? 255u : st.fill[d];
    if (level <= 255u - fill)
        return 0;
    return level > 192u ? VEL_ACCENT : VEL_NORMAL;
}

static __attribute__((noinline)) void seq_chaos(void)    /* a new offset per drum, 0 .. 63 at full chaos */
{
    uint32_t d;
    for (d = 0; d < NDRUM; d++) {
        seq.rnd = seq.rnd * 1664525u + 1013904223u;
        seq.offset[d] = (uint8_t)((seq.rnd >> 24) * st.chaos >> 10);
    }
}

static __attribute__((noinline)) void seq_step(uint32_t s)
{
    uint32_t d, scene = seq.scene_req;
    seq.step = (uint8_t)s;
    if (scene) {                     /* before the step is played: it is the new scene's first */
        st = scene_next;
        seq.scene_req = 0;
    }
    if (!s || scene)                 /* (the old scene's offsets would last to the end of the cycle) */
        seq_chaos();
    for (d = 0; d < NDRUM; d++) {
        uint32_t vel = (st.mutes >> d) & 1u ? 0u : step_vel(d, s);
        if (vel)
            hit(d, vel);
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

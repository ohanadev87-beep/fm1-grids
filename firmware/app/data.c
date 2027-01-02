/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ohanadev87-beep */
/* What GridBOX keeps: the state (which is also what a scene holds) and the global settings, their defaults, range
 * checks and records in the store. Every field is one byte: no padding, so a record is the struct itself and a hash
 * of it tells whether something changed. Append new fields at the end only. */

#define NDRUM 4u
#define MAP_N 7u                 /* the pattern map's nodes along X and along Y */
#define NSTEP 32u
#define NSCENE 16u
#define NSLOT 8u                 /* modulation matrix rows */
#define SLOT_STATE 0             /* store slots: the last state, scenes 1..16, the globals */
#define SLOT_SCENE 1
#define SLOT_GLOBAL 17

enum { STEP_AUTO, STEP_ON, STEP_ACCENT, STEP_OFF, NOVER };
enum { SND_TUNE, SND_DECAY, SND_TONE, SND_COLOUR, SND_LEVEL, SND_PAN, NSND };
enum { ENV_ATTACK, ENV_MATTACK, ENV_MDECAY, NENV };
enum { LFO_SHAPE, LFO_RATE, LFO_SYNC, LFO_RESET, NLFOP };
enum { MX_SRC, MX_DST, MX_DRUM, MX_AMT, NMX };
#define NFX 9u
#define NSHAPE 4u
#define NSRC 8u
#define NDST 12u

static const char *const DRUM_NAME[NDRUM] = {"BD", "SD", "HH", "PC"};
static const char *const FX_NAME[NFX] = {"OFF", "DRIVE", "FOLD", "CRUSH", "DOWNSAMPLE", "LOW PASS", "HIGH PASS",
                                         "RING MOD", "COMB"};
static const char *const SHAPE_NAME[NSHAPE] = {"TRIANGLE", "SAW", "SQUARE", "RANDOM"};
static const char *const SRC_NAME[NSRC] = {"-", "LFO 1", "LFO 2", "MOD ENV", "ACCENT", "RANDOM", "MAP X", "MAP Y"};
static const char *const DST_NAME[NDST] = {"TUNE", "DECAY", "TONE", "COLOUR", "LEVEL", "PAN", "FX AMT", "FILL",
                                           "MAP X", "MAP Y", "CHAOS", "SWING"};
/* the map's rows, Y = 0 at the top (docs/SPEC.md) */
static const char *const STYLE_NAME[MAP_N] = {"HOUSE", "GARAGE", "TECHNO", "ELECTRO", "DNB", "TRAP", "DUB"};

typedef struct {
    uint8_t x, y, fill[NDRUM], chaos, swing, bpm, mutes, drum, scene;
    uint8_t over[NDRUM][NSTEP];
    uint8_t snd[NDRUM][NSND];
    uint8_t fx[NDRUM], fxp[NDRUM][4];
    uint8_t env[NDRUM][NENV];
    uint8_t lfo[2][NLFOP];
    uint8_t mat[NSLOT][NMX];
} state_t;

typedef struct { uint8_t clock_int, channel, note_out, trs_in; } global_t;

static state_t st;
static global_t gl;

static void state_defaults(state_t *s)
{
    /* tune, decay, tone, colour (noise), level, pan */
    static const uint8_t KIT[NDRUM][NSND] = {
        {64, 70, 90, 0, 110, 64},   {64, 55, 100, 80, 95, 64},
        {64, 25, 127, 127, 70, 80}, {96, 20, 100, 20, 80, 48},
    };
    uint32_t d, i;
    uint8_t *b = (uint8_t *)s;
    for (i = 0; i < sizeof *s; i++)
        b[i] = 0;
    s->x = s->y = 128;
    s->swing = 50;
    s->bpm = 120;
    for (d = 0; d < NDRUM; d++) {
        s->fill[d] = 128;
        for (i = 0; i < NSND; i++)
            s->snd[d][i] = KIT[d][i];
        for (i = 0; i < 4u; i++)
            s->fxp[d][i] = 64;
        s->env[d][ENV_MDECAY] = 40;
    }
    for (i = 0; i < 2u; i++)
        s->lfo[i][LFO_RATE] = 64;
    for (i = 0; i < NSLOT; i++)
        s->mat[i][MX_AMT] = 64;                  /* 64 = no amount */
}

static void clamp8(uint8_t *v, uint32_t lo, uint32_t hi)
{
    if (*v < lo)
        *v = (uint8_t)lo;
    if (*v > hi)
        *v = (uint8_t)hi;
}

static void state_check(state_t *s)              /* never trust what was stored: values index tables */
{
    uint32_t d, i;
    clamp8(&s->swing, 50, 75);
    clamp8(&s->bpm, 40, 240);
    clamp8(&s->mutes, 0, (1u << NDRUM) - 1u);
    clamp8(&s->drum, 0, NDRUM - 1u);
    clamp8(&s->scene, 0, NSCENE - 1u);
    for (d = 0; d < NDRUM; d++) {
        for (i = 0; i < NSTEP; i++)
            clamp8(&s->over[d][i], 0, NOVER - 1u);
        for (i = 0; i < NSND; i++)
            clamp8(&s->snd[d][i], 0, 127);
        clamp8(&s->fx[d], 0, NFX - 1u);
        for (i = 0; i < 4u; i++)
            clamp8(&s->fxp[d][i], 0, 127);
        for (i = 0; i < NENV; i++)
            clamp8(&s->env[d][i], 0, 127);
    }
    for (i = 0; i < 2u; i++) {
        clamp8(&s->lfo[i][LFO_SHAPE], 0, NSHAPE - 1u);
        clamp8(&s->lfo[i][LFO_RATE], 0, 127);
        clamp8(&s->lfo[i][LFO_SYNC], 0, 1);
        clamp8(&s->lfo[i][LFO_RESET], 0, 1);
    }
    for (i = 0; i < NSLOT; i++) {
        clamp8(&s->mat[i][MX_SRC], 0, NSRC - 1u);
        clamp8(&s->mat[i][MX_DST], 0, NDST - 1u);
        clamp8(&s->mat[i][MX_DRUM], 0, NDRUM - 1u);
        clamp8(&s->mat[i][MX_AMT], 0, 127);
    }
}

/* 1 = a record of ours was there; else *s holds the defaults */
static int state_load(uint32_t slot, state_t *s)
{
    state_defaults(s);
    if (store_load(slot, APP_ID, s, sizeof *s) < 0) {
        state_defaults(s);
        return 0;
    }
    state_check(s);
    return 1;
}

static void global_load(void)
{
    gl.clock_int = 0;
    gl.channel = 10;
    gl.note_out = 1;
    gl.trs_in = 1;
    store_load(SLOT_GLOBAL, APP_ID, &gl, sizeof gl);
    clamp8(&gl.clock_int, 0, 1);
    clamp8(&gl.channel, 1, 16);
    clamp8(&gl.note_out, 0, 1);
    clamp8(&gl.trs_in, 0, 1);
}

static uint32_t hash_bytes(uint32_t h, const void *p, uint32_t n)    /* FNV-1a */
{
    const uint8_t *b = p;
    while (n--)
        h = (h ^ *b++) * 16777619u;
    return h;
}
#define HASH0 2166136261u

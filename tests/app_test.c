/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 M-Vave-OP1 contributors
 * Copyright (C) 2026 ohanadev87-beep */
/* Host test of GridBOX (firmware/app/) on the host platform (tests/host_platform.h): every page drawn (lazy, redrawn
 * after the platform drew over it, the layout lint at the widest values), the controls, LEDs, the records in flash
 * (scenes, the last state, another app's data, values out of range), the sound and the MIDI. Screens in build/shots/.
 *   cc -O1 -Ibuild/gen -Ifirmware/src -Ifirmware/app -Itests -o build/host/app_test tests/app_test.c -lm
 *   build/host/app_test */
#include "host_platform.h"

static int failed;
static void check(const char *what, int ok)
{
    printf("%-60s %s\n", what, ok ? "ok" : "FAIL");
    failed += !ok;
}

static void tap(uint32_t button)
{
    host_press(button, 1);
    host_frame();
    host_press(button, 0);
    host_frame();
}

static void tap_key(uint32_t k)
{
    fm1_in.notes = 1u << k;
    host_frame();
    fm1_in.notes = 0;
    host_frame();
}

static void pad(uint32_t d)              /* a hit by hand (no key does it at present) */
{
    seq.pad[d]++;
}

static void power_cycle(void)            /* the app's RAM gone, the flash kept */
{
    memset(&st, 0, sizeof st);
    memset(&gl, 0, sizeof gl);
    memset(&ui, 0, sizeof ui);
    memset(&ctl, 0, sizeof ctl);
    memset(&seq, 0, sizeof seq);
    memset(voice, 0, sizeof voice);
    master_now = master_target = 0;
    fm1_in.notes = fm1_in.buttons = 0;
    host_boot();
    host_frame();
}

/* ---------------------------------------------------------------- screens --- */
static void page_shot(const char *name)
{
    char path[64];
    host_frame();
    snprintf(path, sizeof path, "build/shots/%s.png", name);
    host_png(path);
}

static void screens(void)
{
    static const struct { uint32_t button; uint8_t page; const char *name; } P[] = {
        {B_SEQ, PG_STEPS, "steps"}, {B_EDIT, PG_SOUND, "sound"}, {B_FX, PG_FX, "fx"},
        {B_ENV, PG_ENV, "env"},     {B_LFO, PG_LFO, "lfo"},      {B_SCL, PG_MATRIX, "matrix"},
        {B_GLO, PG_GLOBAL, "global"}, {B_HOME, PG_MAIN, "main"},
    };
    uint32_t i, d;
    host_boot();
    page_shot("main");
    check("boot: the main page, scene 1, 120 BPM", ui.page == PG_MAIN && st.scene == 0 && st.bpm == 120);
    host_frame();
    check("lazy: nothing changed, nothing sent to the panel", host_blits == 0u);
    for (i = 0; i < 8u; i++) {
        char what[64];
        tap(P[i].button);
        page_shot(P[i].name);
        snprintf(what, sizeof what, "button %s: its page", B_NAME[P[i].button]);
        check(what, ui.page == P[i].page);
    }
    memset(host_fb, 0, sizeof host_fb);
    app_redraw = 1;
    host_frame();
    check("app_redraw: drawn again", host_blits == 5u && !app_redraw);

    /* every page at its widest values */
    for (i = 0; i < NDRUM; i++) {
        st.fill[i] = 255;
        st.fx[i] = 4;                    /* DOWNSAMPLE, the longest */
        for (d = 0; d < NSND; d++)
            st.snd[i][d] = 127;
        for (d = 0; d < 4u; d++)
            st.fxp[i][d] = 127;
        for (d = 0; d < NENV; d++)
            st.env[i][d] = 127;
    }
    st.x = st.y = st.chaos = 255;
    st.bpm = 240;
    st.swing = 75;
    st.scene = ui.target = 15;
    for (i = 0; i < NSLOT; i++) {
        st.mat[i][MX_SRC] = 3;
        st.mat[i][MX_DST] = 6;
        st.mat[i][MX_DRUM] = NDRUM - 1u;
        st.mat[i][MX_AMT] = 0;
    }
    gl.channel = 16;
    seq.rec = 1;
    host_clipped = 0;
    for (i = 0; i < 8u; i++) {
        tap(P[i].button);
        if (ui.page == PG_SOUND || ui.page == PG_STEPS) {
            tap(B_OCTUP);
            tap(B_OCTDN);
        }
    }
    tap(B_SCL);
    for (i = 0; i < NSRC || i < NDST; i++) {     /* every name on the matrix page's cards */
        st.mat[0][MX_SRC] = (uint8_t)(i % NSRC);
        st.mat[0][MX_DST] = (uint8_t)(i % NDST);
        host_frame();
        host_clipped += text_w(&AF_S, SRC_NAME[i % NSRC]) > 53 || text_w(&AF_S, DST_NAME[i % NDST]) > 53;
    }
    tap(B_HOME);
    tap(B_HOME);                         /* main, page 2 */
    page_shot("main2");
    check("HOME on the main page: page 2", ui.page == PG_MAIN && ui.sub == 1);
    check("layout: nothing cut or outside its canvas", host_clipped == 0u);
    if (host_clipped)
        printf("  (%u, the last: %s)\n", host_clipped, host_clip_what);
}

/* ---------------------------------------------------------------- controls --- */
static void controls(void)
{
    host_nor_erase();
    power_cycle();
    host_turn(EN_SELECT, 2);
    host_turn(EN_ALGO, -3);
    host_frame();
    check("main: SELECT = X, ALGORITHM = Y", st.x == 136 && st.y == 116);
    host_turn(EN_K1, 1);
    host_turn(EN_K2, -1);
    host_turn(EN_K3, 2);
    host_frame();
    check("main page 1: KNOB 1..3 = X, Y, chaos", st.x == 140 && st.y == 112 && st.chaos == 8);
    check("main page 1: they leave the fills alone", st.fill[0] == 128 && st.fill[1] == 128 && st.fill[2] == 128);
    tap(B_HOME);
    host_turn(EN_K1, 1);
    host_turn(EN_K2, 2);
    host_turn(EN_K3, -1);
    host_turn(EN_K4, -2);
    host_frame();
    check("main page 2: KNOB 1..4 = fill of drums 1..4",
          st.fill[0] == 132 && st.fill[1] == 136 && st.fill[2] == 124 && st.fill[3] == 120);
    check("main page 2: X, Y, chaos stay", st.x == 140 && st.y == 112 && st.chaos == 8);
    tap(B_HOME);
    host_turn(EN_K4, 5);
    host_frame();
    check("main page 1: KNOB 4 moves all fills, the balance kept",
          st.fill[0] == 152 && st.fill[1] == 156 && st.fill[2] == 144 && st.fill[3] == 140);
    host_turn(EN_K4, 100);
    host_frame();
    check("KNOB 4 far up: all full", st.fill[0] == 255 && st.fill[1] == 255 && st.fill[2] == 255 && st.fill[3] == 255);
    host_turn(EN_K4, -10);               /* from the stop (the lowest just full, 120 + 135) down 40 */
    host_frame();
    check("and back down: the balance again",
          st.fill[0] == 227 && st.fill[1] == 231 && st.fill[2] == 219 && st.fill[3] == 215);
    st.fill[0] = 20;                     /* as its own knob or a scene would */
    host_turn(EN_K4, -1);
    host_frame();
    check("a fill changed elsewhere: shifted from where it is", st.fill[0] == 16 && st.fill[3] == 211);
    tap(B_GLO);
    host_turn(EN_SELECT, 100);
    host_frame();
    check("global: SELECT = swing, clamped at 75", st.swing == 75);
    tap(B_HOME);
    tap_key(BLACK[1]);
    check("black key 2: mutes the snare, its LED dark",
          st.mutes == 2u && !host_led[14 + BLACK[1]] && host_led[14 + BLACK[0]]);
    tap_key(BLACK[1]);
    check("black key 2 again: unmuted", st.mutes == 0u && host_led[14 + BLACK[1]]);
    {
        state_t was = st;
        uint32_t i;
        for (i = 0; i < 16u; i++)
            tap_key(WHITE[i]);
        for (i = NDRUM; i < 11u; i++)
            tap_key(BLACK[i]);
        check("main: the other keys do nothing", !memcmp(&was, &st, sizeof st));
    }
    tap(B_SEQ);
    tap_key(BLACK[3]);
    check("steps: black key 4 mutes the perc too", st.mutes == 8u && st.drum == 0);
    tap_key(BLACK[3]);
    host_turn(EN_SELECT, 1);
    host_turn(EN_K3, 1);
    host_frame();
    check("steps: KNOB 3 = the hi-hat's fill", st.fill[2] == 219);
    tap_key(WHITE[4]);
    check("steps: SELECT selects, white key sets a step", st.drum == 1 && st.over[1][4] == STEP_ON);
    check("steps: the step's key LED lit", host_led[14 + WHITE[4]]);
    tap(B_OCTUP);
    tap_key(WHITE[0]);
    tap_key(WHITE[0]);
    check("OCT+: steps 17..32; twice = accent", st.over[1][16] == STEP_ACCENT);
}

/* ---------------------------------------------------------------- flash --- */
static void persistence(void)
{
    host_nor_erase();
    power_cycle();
    st.x = 10;
    host_press(B_SAVE, 1);
    host_frame();
    host_press(B_SAVE, 0);
    host_frame();
    check("a short SAVE press stores nothing", !state_load(SLOT_SCENE, &scene_next));
    st.x = 10;
    host_press(B_SAVE, 1);
    host_frame();
    fm1_ms += 1100u;
    host_press(B_SAVE, 0);
    host_frame();
    check("SAVE held 1 s: scene 1 stored", state_load(SLOT_SCENE, &scene_next) && scene_next.x == 10);

    st.x = 99;
    host_press(B_SAVE, 1);
    host_frame();
    host_turn(EN_PRESET, 2);
    host_frame();
    check("SAVE + PRESETS: chooses, loads nothing", ui.target == 2 && st.x == 99);
    host_press(B_SAVE, 0);
    host_frame();
    check("release: saved to scene 3", st.scene == 2 && state_load(SLOT_SCENE + 2, &scene_next) && scene_next.x == 99);

    host_turn(EN_PRESET, -2);
    host_frame();
    check("PRESETS: scene 1 loaded", st.scene == 0 && st.x == 10);
    host_turn(EN_PRESET, 1);
    host_frame();
    check("PRESETS to an empty scene: what plays is kept", st.scene == 1 && st.x == 10);

    st.x = 77;
    host_frame();
    fm1_ms += 6000u;
    host_frame();
    power_cycle();
    check("idle while stopped: the last state back after power-off", st.x == 77 && st.scene == 1);

    {
        uint32_t other[4] = {1, 2, 3, 4};
        host_nor_erase();
        store_save(SLOT_STATE, 0x12345678u, other, sizeof other);
        power_cycle();
        check("another app's record: ignored (defaults)", st.x == 128 && st.bpm == 120);
    }
    {
        state_t wild;
        memset(&wild, 0xFF, sizeof wild);
        store_save(SLOT_STATE, APP_ID, &wild, sizeof wild);
        power_cycle();
        check("stored values out of range: clamped",
              st.bpm == 240 && st.swing == 75 && st.drum == 3 && st.fx[0] == NFX - 1 && st.over[3][31] == STEP_OFF);
    }
    flash_ok = 0;
    host_press(B_SAVE, 1);
    host_frame();
    fm1_ms += 1100u;
    host_press(B_SAVE, 0);
    host_frame();
    check("no flash: SAVE fails visibly", ui.msg && !strcmp(ui.msg, "SAVE FAILED"));
    flash_ok = 1;
}

/* ---------------------------------------------------------------- sound --- */
static int32_t buf[2u * FS];

static int32_t peak(const int32_t *b, uint32_t frames)
{
    int32_t m = 0;
    uint32_t i;
    for (i = 0; i < 2u * frames; i++)
        m = abs(b[i]) > m ? abs(b[i]) : m;
    return m;
}

/* the kick's peak with MASTER at pot */
static int32_t kick_peak(int32_t pot)
{
    host_adc[FM1_ADC_MASTER] = pot;
    power_cycle();
    pad(0);
    host_render(buf, 4096);
    return peak(buf, 4096);
}

static void master(void)
{
    int32_t full, half, off;
    host_nor_erase();
    full = kick_peak(1023);
    half = kick_peak(512);
    off = kick_peak(0);
    check("MASTER up: the kick sounds", full > 1000);
    check("MASTER at half: about a quarter of the level", half > full / 5 && half < full / 3);
    check("MASTER down: silence", off == 0);
    host_adc[FM1_ADC_MASTER] = 1023;
    host_frame();
    pad(0);
    host_render(buf, 4096);
    check("MASTER turned up while running: heard again", peak(buf, 4096) > full / 2);
}

static uint32_t drain_out(uint32_t *first)
{
    uint32_t pkt, n = 0;
    while (host_midi_out(&pkt))
        if (!n++ && first)
            *first = pkt;
    return n;
}

static void sound(void)
{
    uint32_t d, first = 0, i, loud = 0, hits;
    int32_t m = 0;
    host_nor_erase();
    power_cycle();
    host_render(buf, 1024);
    check("silence before any hit", peak(buf, 1024) == 0);
    drain_out(0);
    for (d = 0; d < NDRUM; d++) {
        char what[64];
        pad(d);
        host_render(buf, 4096);
        snprintf(what, sizeof what, "pad %u: %s sounds", d + 1, DRUM_NAME[d]);
        check(what, peak(buf, 4096) > 1000 && peak(buf, 4096) <= 32767);
        for (i = 1; i < 32u; i++)
            m = abs(buf[2u * i]) > m ? abs(buf[2u * i]) : m;
        for (i = 0; i < 20u; i++)
            host_render(buf, FS / CTL * CTL);
        snprintf(what, sizeof what, "%s: decays to exact silence", DRUM_NAME[d]);
        check(what, peak(buf, FS / CTL * CTL) == 0);
    }
    check("a hit starts from near zero (no click)", m < 8000);
    drain_out(0);
    pad(0);
    host_render(buf, 64);
    check("a pad sends note 36 on channel 10, on and off",
          drain_out(&first) == 2u && first == (0x09u | 0x99u << 8 | 36u << 16 | VEL_ACCENT << 24));

    host_midi(0x99, 38, 100);
    hits = seq.hits[1];
    host_render(buf, 1024);
    check("MIDI note 38 on channel 10: the snare", seq.hits[1] == (uint8_t)(hits + 1u) && drain_out(0) == 0u);
    host_midi(0x90, 38, 100);
    host_render(buf, 64);
    check("another channel: ignored", seq.hits[1] == (uint8_t)(hits + 1u));

    app_audio_stop();
    host_render(buf, 1024);
    check("app_audio_stop: silent at once", peak(buf, 1024) == 0);

    for (d = 0; d < NDRUM; d++)
        st.fill[d] = 0;                  /* the map out of the way: only the set steps */
    st.over[0][0] = st.over[0][4] = STEP_ON;
    hits = seq.hits[0];
    tap(B_PLAY);
    for (i = 0; i < FS / CTL; i++) {     /* one second at 120 BPM: steps 0 .. 7 */
        host_render(buf, CTL);
        loud += peak(buf, CTL) > 500;
    }
    check("PLAY: the set steps sound", (uint8_t)(seq.hits[0] - hits) == 2u && loud > 0);
    check("120 BPM: after 1 s on step 9 (index 7 or 8)", seq.step == 7u || seq.step == 8u);
    st.mutes = 1;
    hits = seq.hits[0];
    for (i = 0; i < 4u * FS / CTL; i++)
        host_render(buf, CTL);
    check("a muted drum stays silent", seq.hits[0] == (uint8_t)hits);
    tap(B_PLAY);
    host_render(buf, 64);
    check("PLAY again: stopped", !seq.running);
}

/* ---------------------------------------------------------------- scenes while playing --- */
static void to_next_step(void)           /* renders up to and into the next step */
{
    uint32_t was = seq.step, i;
    for (i = 0; i < FS / CTL && seq.step == was; i++)
        host_render(buf, CTL);
}

static void scenes_playing(void)
{
    uint32_t d, s, hits, step;
    host_nor_erase();
    power_cycle();
    for (d = 0; d < NDRUM; d++)
        st.fill[d] = 0;                  /* scene 1: silent, full chaos */
    st.chaos = 255;
    store_save(SLOT_SCENE, APP_ID, &st, sizeof st);
    scene_next = st;                     /* scene 2: the kick on every step, no chaos */
    scene_next.x = 50;
    scene_next.chaos = 0;
    for (s = 0; s < NSTEP; s++)
        scene_next.over[0][s] = STEP_ON;
    store_save(SLOT_SCENE + 1, APP_ID, &scene_next, sizeof scene_next);

    tap(B_PLAY);
    host_render(buf, CTL);
    for (s = 0; s < 5u; s++)
        to_next_step();
    step = seq.step;
    hits = seq.hits[0];
    host_turn(EN_PRESET, 1);
    host_frame();
    host_render(buf, CTL);
    host_frame();
    check("playing: PRESETS waits while the step lasts",
          seq.step == step && ctl.pending && st.scene == 0 && st.x == 128 && seq.hits[0] == (uint8_t)hits);
    to_next_step();
    check("the next step is the new scene's first", st.scene == 1 && st.x == 50 && seq.hits[0] == (uint8_t)(hits + 1u));
    check("the pattern goes on from its place", seq.step == step + 1u);
    check("the old scene's chaos is gone", !(chaos_offset(0) | chaos_offset(1) | chaos_offset(2) | chaos_offset(3)));
    host_frame();
    check("the change is done: nothing waits", !ctl.pending && !seq.scene_req && ui.target == 1);

    host_turn(EN_PRESET, -1);
    host_frame();
    host_turn(EN_PRESET, 1);
    host_frame();
    host_turn(EN_PRESET, -1);
    host_frame();
    to_next_step();
    check("turned to and fro within a step: the last choice", st.scene == 0 && st.x == 128);
    host_frame();
    host_turn(EN_PRESET, 1);
    host_frame();
    tap(B_PLAY);
    check("stopped before the next step: changed at once",
          st.scene == 1 && st.x == 50 && !ctl.pending && !seq.scene_req);
    host_render(buf, CTL);
}

/* ---------------------------------------------------------------- the map --- */
static uint32_t count_steps(uint32_t d)
{
    uint32_t s, n = 0;
    for (s = 0; s < NSTEP; s++)
        n += step_vel(d, s) != 0u;
    return n;
}

/* the map's shape (tools/gen_map.py): corners far apart, no dead places, four on the floor in a small one */
static void map_hits(uint32_t x, uint32_t y, uint32_t *h)    /* a bit per step that sounds at fill 128 */
{
    uint32_t d, s;
    st.x = (uint8_t)x;
    st.y = (uint8_t)y;
    for (d = 0; d < NDRUM; d++)
        for (h[d] = 0, s = 0; s < NSTEP; s++)
            h[d] |= (uint32_t)(step_vel(d, s) != 0u) << s;
}

static uint32_t map_apart(const uint32_t *a, const uint32_t *b)    /* %, 0: the same hits, 100: none in common */
{
    uint32_t d, sum = 0;
    for (d = 0; d < NDRUM; d++)
        if (a[d] | b[d])
            sum += 100u - 100u * (uint32_t)__builtin_popcount(a[d] & b[d]) / (uint32_t)__builtin_popcount(a[d] | b[d]);
    return sum / NDRUM;
}

static void map_shape(void)
{
    static uint32_t node[MAP_N][MAP_N][NDRUM];
    uint32_t c[4][NDRUM], h[NDRUM], x, y, i, j, d, ok = 1, near = 0, floor = 0, silent = 0, places = 0;
    for (d = 0; d < NDRUM; d++)
        st.fill[d] = 128;
    for (i = 0; i < 4u; i++)
        map_hits(i & 1u ? 255 : 0, i & 2u ? 255 : 0, c[i]);
    for (i = 0; i < 4u; i++)
        for (j = i + 1u; j < 4u; j++)
            ok = ok && map_apart(c[i], c[j]) >= 70u;
    check("map: every corner at least 70 % apart from the others", ok);
    for (j = 0; j < MAP_N; j++)
        for (i = 0; i < MAP_N; i++) {
            map_hits((i * 255u + 3u) / 6u, (j * 255u + 3u) / 6u, node[j][i]);
            near += i ? map_apart(node[j][i], node[j][i - 1u]) : 0u;
            near += j ? map_apart(node[j][i], node[j - 1u][i]) : 0u;
        }
    check("map: neighbours less than half as far apart (mean)", near / (2u * MAP_N * (MAP_N - 1u)) <= 42u);
    for (y = 0; y < 256u; y += 5u)
        for (x = 0; x < 256u; x += 5u) {
            map_hits(x, y, h);
            places++;
            floor += (h[0] & 0x11111111u) == 0x11111111u;
            silent += !h[0] || !h[1] || !h[2] || !h[3];
        }
    check("map: every drum sounds everywhere at fill 128", silent == 0u);
    check("map: four on the floor somewhere, in less than 3 %", floor > 0u && floor * 100u < places * 3u);
}

static void map(void)
{
    uint32_t i, d, s, was, ok, hits;
    host_nor_erase();
    power_cycle();
    map_shape();
    for (ok = 1, d = 0; d < NDRUM; d++)
        for (s = 0; s < NSTEP; s++) {
            st.x = st.y = 0;
            ok = ok && map_blend(d, s) == MAP[0][0][d][s];
            st.x = st.y = 255;
            ok = ok && map_blend(d, s) == MAP[MAP_N - 1u][MAP_N - 1u][d][s];
        }
    check("map: the corners are their nodes", ok);
    st.x = 21;                               /* half way between nodes 0 and 1 */
    st.y = 0;
    for (ok = 1, d = 0; d < NDRUM; d++)
        for (s = 0; s < NSTEP; s++) {
            uint32_t a = MAP[0][0][d][s], b = MAP[0][1][d][s], v = map_blend(d, s);
            ok = ok && v >= (a < b ? a : b) && v <= (a < b ? b : a);
        }
    check("map: between two nodes, between their levels", ok);
    st.x = st.y = 0;
    for (d = 0; d < NDRUM; d++)
        st.fill[d] = 0;
    check("fill 0: silent", count_steps(0) + count_steps(2) == 0u);
    st.fill[2] = 128;
    was = count_steps(2);
    st.fill[2] = 255;
    check("more fill, more steps", was > 0u && count_steps(2) >= was);
    st.fill[2] = 0;
    st.fill[0] = 128;
    st.over[0][0] = STEP_OFF;
    st.over[0][1] = STEP_ACCENT;
    check("overrides replace the map", step_vel(0, 0) == 0u && step_vel(0, 1) == VEL_ACCENT);
    st.over[0][0] = st.over[0][1] = STEP_AUTO;
    st.x = 170;                              /* the HOUSE rhythm's node */
    st.y = 255;
    check("the place's name", !strcmp(style_name(), "HOUSE"));
    hits = seq.hits[0];
    tap(B_PLAY);
    for (i = 0; i < FS / CTL; i++)
        host_render(buf, CTL);
    check("PLAY: the map's kick sounds, four on the floor", (uint8_t)(seq.hits[0] - hits) == 2u);
    check("chaos 0: no offsets", !(chaos_offset(0) | chaos_offset(1) | chaos_offset(3)));
    st.chaos = 255;
    seq_chaos();
    for (ok = 1, d = 0, was = 0; d < NDRUM; d++) {
        ok = ok && chaos_offset(d) < 64u;
        was |= chaos_offset(d);
    }
    check("chaos: offsets 0 .. 63", ok && was);
    tap(B_PLAY);
}

/* ---------------------------------------------------------------- the pattern on the main page --- */
static uint32_t area_sum(void)           /* the main page's area as it is on the screen */
{
    return hash_bytes(HASH0, host_fb + AREA_Y * 240, AREA_H * 240u * sizeof host_fb[0]);
}

static int bars_match(void)              /* every step's bar: there exactly when the step sounds (stopped) */
{
    uint32_t d, s, ok = 1;
    for (d = 0; d < NDRUM; d++)
        for (s = 0; s < NSTEP; s++) {
            uint16_t c = host_fb[(AREA_Y + d * PAT_ROW + 25u) * 240u + PAT_X + 3u + s * 7u];
            ok = ok && (c == DRUM_COL[d] || c == ux_mix(T_BG, DRUM_COL[d], 70)) == (step_vel(d, s) != 0u);
        }
    return (int)ok;
}

static void pattern_screen(void)
{
    uint8_t dice[NDRUM];
    uint32_t was, d, i, pat, now, moved = 0;
    host_nor_erase();
    power_cycle();
    st.x = 150;
    st.y = 90;
    host_frame();
    check("main: the bars are the steps that sound", bars_match());
    was = area_sum();
    host_turn(EN_K4, -10);
    host_frame();
    check("main: fills change them", area_sum() != was && bars_match());
    for (pat = 0, d = 0; d < NDRUM; d++)
        pat += count_steps(d);
    host_turn(EN_K3, 63);
    host_frame();
    for (now = 0, d = 0; d < NDRUM; d++)
        now += count_steps(d);
    check("main: chaos changes them at once, stopped too", now > pat && bars_match());
    st.over[1][3] = STEP_ACCENT;
    host_frame();
    check("main: a step override shows", bars_match());
    page_shot("main_chaos");
    was = area_sum();
    tap_key(BLACK[0]);
    check("main: a mute dims its drum", area_sum() != was);
    tap_key(BLACK[0]);
    check("main: unmuted, as before", area_sum() == was);
    memcpy(dice, (const void *)seq.dice, sizeof dice);
    tap(B_PLAY);
    host_render(buf, CTL);
    check("PLAY starts with the pattern shown", !memcmp(dice, (const void *)seq.dice, sizeof dice));
    for (i = 0; i < 9u; i++)
        to_next_step();
    page_shot("main_play");
    was = area_sum();
    to_next_step();
    host_frame();
    check("playing: a step redraws the area only", area_sum() != was && host_blits == 2u);
    for (i = 0; i < NSTEP; i++) {
        to_next_step();
        moved |= (uint32_t)memcmp(dice, (const void *)seq.dice, sizeof dice);
    }
    check("the next cycle: new chaos", moved != 0u);
    tap(B_PLAY);
}

int main(void)
{
    if (system("mkdir -p build/shots"))
        return 1;
    screens();
    controls();
    persistence();
    sound();
    scenes_playing();
    master();
    map();
    pattern_screen();
    puts(failed ? "APP TEST FAILED" : "app test passed");
    return failed ? 1 : 0;
}

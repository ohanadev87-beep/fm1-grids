/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ohanadev87-beep */
/* The screens (main loop). On every page: the header 0..24 (scene, tempo, play state; a message takes its place), the
 * page's own area 24..176 and under it the four parameters of KNOB 1..4, 176..240. Each is drawn only when its
 * signature changes; the area is two blits (the canvas holds 124 rows): AREA_A rows, then the rest. */
#define AREA_Y 24
#define AREA_A 104
#define AREA_H 152

enum { PG_MAIN, PG_STEPS, PG_SOUND, PG_FX, PG_ENV, PG_LFO, PG_MATRIX, PG_GLOBAL, NPG };
static const char *const PG_NAME[NPG] = {"MAP", "STEPS", "SOUND", "FX", "ENVELOPE", "LFO", "MATRIX", "GLOBAL"};

static struct {
    uint8_t page, sub;           /* sub: main knob page, sound page, or steps half */
    uint8_t lfo, slot;           /* the LFO / matrix row being edited */
    uint8_t target;              /* the scene PRESETS points at */
    const char *msg;             /* a short message in the header */
    uint32_t msg_until;
    uint32_t sig[3];             /* header, area, parameters */
} ui;

static const uint16_t DRUM_COL[NDRUM] = {RGB(255, 90, 70), RGB(255, 180, 40), RGB(230, 230, 70),
                                         RGB(60, 180, 255)};

static void put_num(char *b, int32_t v)          /* signed decimal */
{
    char t[12];
    uint32_t n = 0, u = v < 0 ? (uint32_t)-v : (uint32_t)v;
    if (v < 0)
        *b++ = '-';
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < sizeof t);
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static void join(char *d, const char *a, int32_t v)      /* "a v" */
{
    uint32_t n = 0;
    while (a[n] && n < 24u) {
        d[n] = a[n];
        n++;
    }
    d[n++] = ' ';
    put_num(d + n, v);
}

/* what KNOB i + 1 does: label and value, and for a value of 0 .. 255 a gauge under them (level < 0: none) */
static void card_full(uint32_t i, const char *label, const char *value, int32_t level, uint16_t colour)
{
    int32_t x = 4 + (int32_t)i * 59;
    cv_rrect(x, 4, 55, 56, 4, T_RAISE, T_BG);
    cv_text_in(x, 9, 55, &AF_S, label, level < 0 ? T_MID : colour, T_RAISE);
    if (text_w(&AF_M, value) <= 51)
        cv_text_in(x, 27, 55, &AF_M, value, T_TEXT, T_RAISE);
    else                                         /* a long name */
        cv_text_in(x, 29, 55, &AF_S, value, T_TEXT, T_RAISE);
    if (level >= 0) {
        cv_rect(x + 6, 51, 43, 3, T_BG);
        cv_rect(x + 6, 51, level * 43 / 255, 3, colour);
    }
}

static void card(uint32_t i, const char *label, const char *value) { card_full(i, label, value, -1, 0); }

static void card_num(uint32_t i, const char *label, int32_t v)
{
    char b[12];
    put_num(b, v);
    card(i, label, b);
}

static void card_level(uint32_t i, const char *label, int32_t v, uint16_t colour)
{
    char b[12];
    put_num(b, v);
    card_full(i, label, b, v, colour);
}

static void cards_fills(void)
{
    uint32_t d;
    for (d = 0; d < NDRUM; d++)
        card_level(d, DRUM_NAME[d], st.fill[d], DRUM_COL[d]);
}

static const char *style_name(void)              /* the nearest of the map's 4 x 4 rhythms */
{
    return STYLE_NAME[(st.y * 3u + 127u) / 255u][(st.x * 3u + 127u) / 255u];
}

static void draw_header(void)
{
    char b[32];
    cv_begin(240, 24, T_BG);
    if (ui.msg)
        cv_text_in(0, 5, 240, &AF_S, ui.msg, T_ACCENT, T_BG);
    else {
        if (ui.page == PG_MAIN)
            cv_text(4, 6, &AF_S, style_name(), T_MID);
        else
            cv_text(4, 4, &AF_M, PG_NAME[ui.page], T_TEXT);
        join(b, "SCENE", ui.target + 1);
        cv_text(100, 6, &AF_S, b, ui.target == st.scene ? T_TEXT : T_ACCENT);
        put_num(b, st.bpm);
        cv_text(168, 6, &AF_S, b, T_TEXT);
        cv_text(200, 6, &AF_S, seq.play ? "PLAY" : "STOP",
                seq.rec ? T_REC : seq.play ? T_ACCENT : T_MID);       /* red: REC is on */
    }
    cv_blit(0, 0);
}

/* The main page: the pattern as it sounds now (the map at X / Y with the fills, this cycle's chaos and the step
 * overrides), four drums of 32 steps, over the map's grid with the place on it. Rectangles are clipped to the band
 * being drawn; a text is drawn only in the band that holds it. */
#define PAT_X 17                 /* left of it: the drums' names. 7 cells of 32 px, 32 steps of 7 px */
#define PAT_ROW 38
#define DOT_X (PAT_X + 15 + st.x * 192 / 255)    /* the place on the map: the nodes are the cells' middles */
#define DOT_Y (10 + st.y * 130 / 255)

static void draw_dot(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t y, w;
    for (y = -r; y <= r; y++) {
        for (w = r; w * w + y * y > r * r + r; w--)
            ;
        cv_rect(cx - w, cy + y, 2 * w + 1, 1, c);
    }
}

static void draw_map(void)
{
    uint16_t cell = ux_mix(T_BG, T_TEXT, 9), near = ux_mix(T_BG, T_TEXT, 19);
    uint32_t i, j, ci = map_pos(st.x) >> 8, cj = map_pos(st.y) >> 8;     /* the blended nodes: ci, ci + 1 x cj, cj + 1 */
    ci = ci > MAP_N - 2u ? MAP_N - 2u : ci;
    cj = cj > MAP_N - 2u ? MAP_N - 2u : cj;
    for (j = 0; j < MAP_N; j++)
        for (i = 0; i < MAP_N; i++) {
            int32_t y = (int32_t)(j * AREA_H / MAP_N), y1 = (int32_t)((j + 1u) * AREA_H / MAP_N);
            cv_rect(PAT_X + (int32_t)i * 32, y, 31, y1 - y - 1, i - ci < 2u && j - cj < 2u ? near : cell);
        }
    draw_dot(DOT_X, DOT_Y, 9, ux_mix(T_BG, T_ACCENT, 75));
}

static void draw_pattern(int32_t top, int32_t bottom)    /* the band's rows of the area */
{
    uint32_t d, s;
    if (seq.play)
        cv_rect(PAT_X + seq.step * 7, 0, 7, AREA_H, ux_mix(T_BG, T_TEXT, 38));
    for (d = 0; d < NDRUM; d++) {
        int32_t y = (int32_t)d * PAT_ROW, base = y + 35;
        int muted = (st.mutes >> d) & 1u;
        uint16_t full = muted ? T_DIM : DRUM_COL[d], soft = muted ? T_DIM : ux_mix(T_BG, DRUM_COL[d], 70);
        if (y + 12 >= top && y + 27 <= bottom)
            cv_text_in(0, y + 12, PAT_X, &AF_S, DRUM_NAME[d], full, T_BG);
        for (s = 0; s < NSTEP; s++) {
            int32_t x = PAT_X + 1 + (int32_t)s * 7;
            uint32_t vel = step_vel(d, s);
            int32_t h = vel == 0u ? 2 : vel > VEL_NORMAL ? 30 : 18;
            cv_rect(x, base - h, 5, h, vel == 0u ? (s & 3u ? T_DIM : T_MID)
                                       : seq.play && seq.step == s && !muted ? T_TEXT
                                       : vel > VEL_NORMAL ? full : soft);
        }
    }
    draw_dot(DOT_X, DOT_Y, 4, T_BG);             /* the place's middle over the bars: never lost behind them */
    draw_dot(DOT_X, DOT_Y, 3, T_TEXT);
}

static uint16_t step_colour(uint32_t d, uint32_t s)
{
    uint32_t o = st.over[d][s];
    if (o != STEP_AUTO)
        return o == STEP_ON ? DRUM_COL[d] : o == STEP_ACCENT ? T_TEXT : T_BG;
    return step_vel(d, s) ? T_DIM : T_RAISE;          /* AUTO: does the map play it? */
}

static void draw_steps(int32_t top)              /* top: 0 or AREA_A, the band */
{
    char b[32];
    uint32_t i, d = st.drum, half = ui.sub * 16u;
    if (!top) {
        cv_text(6, 2, &AF_M, DRUM_NAME[d], DRUM_COL[d]);
        cv_text(40, 4, &AF_S, ui.sub ? "STEPS 17-32" : "STEPS 1-16", T_MID);
        cv_text(150, 4, &AF_S, style_name(), T_MID);
        for (i = 0; i < 16u; i++) {
            int32_t x = 6 + (int32_t)(i % 8u) * 29, y = 23 + (int32_t)(i / 8u) * 31;
            uint32_t s = half + i;
            cv_rect(x, y, 26, 28, step_colour(d, s));
            cv_frame(x, y, 26, 28, seq.play && seq.step == s ? T_ACCENT : T_DIM);
            put_num(b, (int32_t)s + 1);
            cv_text_in(x, y + 7, 26, &AF_S, b,
                       st.over[d][s] == STEP_ON || st.over[d][s] == STEP_ACCENT ? T_BG : T_TEXT, step_colour(d, s));
        }
    }
    for (d = 0; d < NDRUM; d++) {                /* every drum small: the first in the upper band, the rest below */
        int32_t y = 89 + (int32_t)d * 16;
        if ((y >= AREA_A) != (top != 0))
            continue;
        cv_text(6, y - 1, &AF_S, DRUM_NAME[d], d == st.drum ? DRUM_COL[d] : T_DIM);
        for (i = 0; i < 16u; i++) {
            int32_t x = 32 + (int32_t)i * 12;
            cv_rect(x, y, 10, 12, step_colour(d, half + i));
            if (seq.play && seq.step == half + i)
                cv_frame(x, y, 10, 12, T_ACCENT);
        }
    }
}

static void draw_title(const char *name, const char *detail)   /* a drum page's top line */
{
    cv_text(8, 4, &AF_M, DRUM_NAME[st.drum], DRUM_COL[st.drum]);
    cv_text(40, 4, &AF_M, name, T_TEXT);
    cv_text(8, 26, &AF_S, detail, T_MID);
}

static void draw_matrix(uint32_t first, uint32_t n)      /* rows of the table from the band's top */
{
    char b[16];
    uint32_t r;
    for (r = first; r < first + n; r++) {
        const uint8_t *m = st.mat[r];
        uint16_t bg = r == ui.slot ? T_RAISE : T_BG;
        int32_t y = (first ? AREA_A : 0) + (int32_t)(r - first) * 17;
        cv_rect(2, y, 236, 16, bg);
        put_num(b, (int32_t)r + 1);
        cv_text_on(6, y + 1, &AF_S, b, T_MID, bg);
        cv_text_on(22, y + 1, &AF_S, SRC_NAME[m[MX_SRC]], T_TEXT, bg);
        cv_text_on(94, y + 1, &AF_S, DST_NAME[m[MX_DST]], T_TEXT, bg);
        cv_text_on(166, y + 1, &AF_S, DRUM_NAME[m[MX_DRUM]], DRUM_COL[m[MX_DRUM]], bg);
        put_num(b, (int32_t)m[MX_AMT] - 64);
        cv_text_r(234, y + 1, &AF_S, b, T_THEME, bg);
    }
}

static void draw_area(void)
{
    char b[32];
    uint32_t d = st.drum, i;
    cv_begin(240, AREA_A, T_BG);
    switch (ui.page) {
    case PG_MAIN:
        draw_map();
        draw_pattern(0, AREA_A);
        break;
    case PG_STEPS:
        draw_steps(0);
        break;
    case PG_SOUND:
        draw_title("BASIC", "MORE ENGINES SOON");
        cv_text(8, 46, &AF_S, ui.sub ? "PAGE 2: LEVEL PAN" : "PAGE 1: TUNE DECAY TONE COLOUR", T_MID);
        break;
    case PG_FX:
        draw_title(FX_NAME[st.fx[d]], "INSERT EFFECT: SOUND SOON");
        break;
    case PG_ENV: {
        int32_t a = st.env[d][ENV_ATTACK] / 2, dec = st.snd[d][SND_DECAY];
        draw_title("ENVELOPE", "AMP (LINE)  MOD (DIM, SOON)");
        cv_line_t(8, 96, 8 + a, 50, DRUM_COL[d], 2);
        cv_line_t(8 + a, 50, 16 + a + dec, 96, DRUM_COL[d], 2);
        a = st.env[d][ENV_MATTACK] / 2;
        cv_line(8, 96, 8 + a, 60, T_DIM);
        cv_line(8 + a, 60, 16 + a + st.env[d][ENV_MDECAY], 96, T_DIM);
        break;
    }
    case PG_LFO: {
        const uint8_t *l = st.lfo[ui.lfo];
        static const int8_t RND[8] = {10, -22, 4, 28, -8, 18, -30, -2};
        int32_t prev = 0;
        join(b, "LFO", ui.lfo + 1);
        cv_text(8, 4, &AF_M, b, T_TEXT);
        cv_text(80, 6, &AF_S, SHAPE_NAME[l[LFO_SHAPE]], T_MID);
        cv_text(176, 6, &AF_S, "SOON", T_DIM);
        for (i = 0; i <= 112u; i++) {            /* two cycles */
            uint32_t ph = (i * 2u) % 112u;
            int32_t v = l[LFO_SHAPE] == 0 ? (int32_t)(ph < 56u ? ph : 112u - ph) - 28
                        : l[LFO_SHAPE] == 1 ? (int32_t)ph / 2 - 28
                        : l[LFO_SHAPE] == 2 ? (ph < 56u ? 28 : -28)
                                            : RND[(i / 14u) % 8u];
            if (i)
                cv_line_t(8 + (int32_t)i * 2 - 2, 62 - prev, 8 + (int32_t)i * 2, 62 - v, T_THEME, 2);
            prev = v;
        }
        break;
    }
    case PG_MATRIX:
        draw_matrix(0, 6);
        break;
    default:
        join(b, "SWING (SELECT):", st.swing);
        cv_text(8, 6, &AF_S, b, T_MID);
        cv_text(8, 26, &AF_S, gl.trs_in ? "TRS MIDI IN: ON (ALGORITHM)" : "TRS MIDI IN: OFF (ALGORITHM)", T_MID);
        cv_text(8, 46, &AF_S, "MIDI CLOCK SYNC: SOON", T_DIM);
        cv_text(8, 76, &AF_S, APP_NAME " " APP_VERSION, T_MID);
        break;
    }
    cv_blit(0, AREA_Y);

    cv_begin(240, AREA_H - AREA_A, T_BG);
    cv_oy = -AREA_A;
    if (ui.page == PG_MAIN) {
        draw_map();
        draw_pattern(AREA_A, AREA_H);
    } else if (ui.page == PG_STEPS)
        draw_steps(AREA_A);
    else if (ui.page == PG_MATRIX)
        draw_matrix(6, 2);
    cv_oy = 0;
    cv_blit(0, AREA_Y + AREA_A);
}

static void draw_params(void)                    /* the four parameters of the page, KNOB 1..4 */
{
    uint32_t d = st.drum;
    const uint8_t *p = st.snd[d];
    cv_begin(240, 64, T_BG);
    switch (ui.page) {
    case PG_MAIN:
        if (ui.sub)
            cards_fills();
        else {
            int32_t sum = 0;
            uint32_t i;
            for (i = 0; i < NDRUM; i++)
                sum += st.fill[i];
            card_level(0, "X", st.x, T_ACCENT);
            card_level(1, "Y", st.y, T_ACCENT);
            card_level(2, "CHAOS", st.chaos, T_THEME);
            card_level(3, "FILLS", sum / (int32_t)NDRUM, T_THEME);       /* all four: their mean */
        }
        break;
    case PG_STEPS:
        cards_fills();
        break;
    case PG_SOUND:
        if (ui.sub) {
            card_num(0, "LEVEL", p[SND_LEVEL]);
            card_num(1, "PAN", (int32_t)p[SND_PAN] - 64);
        } else {
            card_num(0, "TUNE", (int32_t)p[SND_TUNE] - 64);
            card_num(1, "DECAY", p[SND_DECAY]);
            card_num(2, "TONE", p[SND_TONE]);
            card_num(3, "COLOUR", p[SND_COLOUR]);
        }
        break;
    case PG_FX:
        card_num(0, "PRM 1", st.fxp[d][0]);
        card_num(1, "PRM 2", st.fxp[d][1]);
        card_num(2, "PRM 3", st.fxp[d][2]);
        card_num(3, "PRM 4", st.fxp[d][3]);
        break;
    case PG_ENV:
        card_num(0, "ATTACK", st.env[d][ENV_ATTACK]);
        card_num(1, "DECAY", p[SND_DECAY]);
        card_num(2, "M.ATK", st.env[d][ENV_MATTACK]);
        card_num(3, "M.DEC", st.env[d][ENV_MDECAY]);
        break;
    case PG_LFO: {
        const uint8_t *l = st.lfo[ui.lfo];
        card_num(0, "SHAPE", l[LFO_SHAPE] + 1);
        card_num(1, "RATE", l[LFO_RATE]);
        card(2, "SYNC", l[LFO_SYNC] ? "ON" : "OFF");
        card(3, "RESET", l[LFO_RESET] ? "ON" : "OFF");
        break;
    }
    case PG_MATRIX:
        card(0, "DEST", DST_NAME[st.mat[ui.slot][MX_DST]]);
        card(1, "DRUM", DRUM_NAME[st.mat[ui.slot][MX_DRUM]]);
        card_num(2, "AMOUNT", (int32_t)st.mat[ui.slot][MX_AMT] - 64);
        card(3, "SOURCE", SRC_NAME[st.mat[ui.slot][MX_SRC]]);
        break;
    default:
        card_num(0, "TEMPO", st.bpm);
        card(1, "CLOCK", gl.clock_int ? "INT" : "AUTO");
        card_num(2, "CHANNEL", gl.channel);
        card(3, "NOTES", gl.note_out ? "ON" : "OFF");
        break;
    }
    cv_blit(0, AREA_Y + AREA_H);
}

static void ui_draw(void)
{
    uint32_t v[6], a[5], h, i;
    const void *name = ui.page == PG_MAIN ? style_name() : 0;
    if (app_redraw) {
        app_redraw = 0;
        lcd_fill(0, 0, 240, 240, T_BG);
        for (i = 0; i < 3u; i++)
            ui.sig[i] = 0;
    }
    v[0] = ui.page;
    v[1] = ui.target;
    v[2] = st.scene;
    v[3] = st.bpm;
    v[4] = seq.play;
    v[5] = seq.rec;
    h = hash_bytes(HASH0, v, sizeof v);
    h = hash_bytes(hash_bytes(h, &ui.msg, sizeof ui.msg), &name, sizeof name);
    if (h != ui.sig[0]) {
        ui.sig[0] = h;
        draw_header();
    }
    a[0] = ui.page;
    a[1] = ui.sub;
    a[2] = ui.lfo;
    a[3] = ui.slot;
    h = hash_bytes(hash_bytes(hash_bytes(HASH0, &st, sizeof st), &gl, sizeof gl), a, 4u * sizeof a[0]);
    if (h != ui.sig[2]) {                        /* the parameters: not with every step */
        ui.sig[2] = h;
        draw_params();
    }
    if (ui.page == PG_MAIN || ui.page == PG_STEPS) {     /* the pages that show the pattern: the playhead, chaos */
        a[4] = seq.play ? 1u + seq.step : 0u;
        h = hash_bytes(hash_bytes(h, &a[4], sizeof a[4]), (const void *)seq.dice, sizeof seq.dice);
    }
    if (h != ui.sig[1]) {
        ui.sig[1] = h;
        draw_area();
    }
}

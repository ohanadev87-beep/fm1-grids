/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ohanadev87-beep */
/* The screens (main loop). Four strips, each drawn only when its signature changes: header 0..24, top 24..128,
 * bottom 128..216, footer 216..240. */

enum { PG_MAIN, PG_STEPS, PG_SOUND, PG_FX, PG_ENV, PG_LFO, PG_MATRIX, PG_GLOBAL, NPG };
static const char *const PG_NAME[NPG] = {"MAP", "STEPS", "SOUND", "FX", "ENVELOPE", "LFO", "MATRIX", "GLOBAL"};

static struct {
    uint8_t page, sub;           /* sub: main knob page, sound page, or steps half */
    uint8_t lfo, slot;           /* the LFO / matrix row being edited */
    uint8_t target;              /* the scene PRESETS points at */
    uint8_t fill_held;           /* black keys held on the main page: a bit per drum */
    uint8_t flash;               /* drums that just hit: a bit per drum */
    const char *msg;             /* a short message in the footer */
    uint32_t msg_until;
    uint32_t sig[4];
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

static void card(uint32_t i, const char *label, const char *value)     /* what KNOB i+1 does, in the bottom strip */
{
    int32_t x = 4 + (int32_t)i * 59;
    cv_rrect(x, 30, 55, 50, 4, T_RAISE, T_BG);
    cv_text_in(x, 36, 55, &AF_S, label, T_MID, T_RAISE);
    cv_text_in(x, 56, 55, &AF_S, value, T_TEXT, T_RAISE);
}

static void card_num(uint32_t i, const char *label, int32_t v)
{
    char b[12];
    put_num(b, v);
    card(i, label, b);
}

static void draw_header(void)
{
    char b[32];
    cv_begin(240, 24, T_BG);
    cv_text(6, 4, &AF_M, PG_NAME[ui.page], T_TEXT);
    join(b, "SCENE", ui.target + 1);
    cv_text(92, 6, &AF_S, b, ui.target == st.scene ? T_MID : T_ACCENT);
    put_num(b, st.bpm);
    cv_text(170, 6, &AF_S, b, T_MID);
    cv_text(198, 6, &AF_S, seq.rec ? "REC" : seq.play ? "PLAY" : "STOP",
            seq.rec ? T_REC : seq.play ? T_ACCENT : T_DIM);
    cv_blit(0, 0);
}

static const char *style_name(void)              /* the nearest of the map's 4 x 4 rhythms */
{
    return STYLE_NAME[(st.y * 3u + 127u) / 255u][(st.x * 3u + 127u) / 255u];
}

static void draw_map(void)
{
    char b[32];
    uint32_t i, j;
    uint32_t ci = map_pos(st.x) >> 8, cj = map_pos(st.y) >> 8;    /* the blended nodes: ci, ci + 1 x cj, cj + 1 */
    ci = ci > MAP_N - 2u ? MAP_N - 2u : ci;
    cj = cj > MAP_N - 2u ? MAP_N - 2u : cj;
    for (j = 0; j < MAP_N; j++)
        for (i = 0; i < MAP_N; i++)
            cv_rect(8 + (int32_t)i * 14, 3 + (int32_t)j * 14, 13, 13, i - ci < 2u && j - cj < 2u ? T_DIM : T_RAISE);
    cv_rrect(10 + st.x * 84 / 255, 5 + st.y * 84 / 255, 9, 9, 4, T_ACCENT, T_RAISE);    /* 84: six nodes of 14 */
    cv_text(116, 6, &AF_M, style_name(), T_TEXT);
    join(b, "X", st.x);
    cv_text(116, 28, &AF_S, b, T_MID);
    join(b, "Y", st.y);
    cv_text(176, 28, &AF_S, b, T_MID);
    join(b, "CHAOS", st.chaos);
    cv_text(116, 46, &AF_S, b, T_MID);
    join(b, "SWING", st.swing);
    cv_text(116, 62, &AF_S, b, T_MID);
    cv_text(116, 82, &AF_S, ui.sub ? "PAGE 2: FILLS" : "PAGE 1: MAP", T_THEME);
}

static void draw_bars(void)
{
    uint32_t d;
    char b[8];
    for (d = 0; d < NDRUM; d++) {
        int32_t x = 6 + (int32_t)d * 59, h = st.fill[d] * 40 / 255;      /* under one another: bar d, KNOB d + 1 */
        int muted = (st.mutes >> d) & 1u, full = (ui.fill_held >> d) & 1u;
        cv_rect(x, 16, 51, 40, T_RAISE);
        if (full)
            h = 40;
        cv_rect(x, 56 - h, 51, h, muted ? T_DIM : DRUM_COL[d]);
        cv_rect(x, 60, 51, 4, (ui.flash >> d) & 1u ? DRUM_COL[d] : T_BG);
        cv_text_in(x, 68, 51, &AF_S, DRUM_NAME[d], muted ? T_DIM : T_TEXT, T_BG);
        put_num(b, st.fill[d]);
        cv_text_in(x, 0, 51, &AF_S, muted ? "MUTE" : full ? "FILL" : b, muted ? T_MID : T_TEXT, T_BG);
    }
}

static uint16_t step_colour(uint32_t d, uint32_t s)
{
    uint32_t o = st.over[d][s];
    if (o != STEP_AUTO)
        return o == STEP_ON ? DRUM_COL[d] : o == STEP_ACCENT ? T_TEXT : T_BG;
    return step_vel(d, s) ? T_DIM : T_RAISE;          /* AUTO: does the map play it? */
}

static void draw_steps_top(void)
{
    char b[32];
    uint32_t i, d = st.drum, half = ui.sub * 16u;
    cv_text(6, 2, &AF_M, DRUM_NAME[d], DRUM_COL[d]);
    cv_text(40, 4, &AF_S, ui.sub ? "STEPS 17-32" : "STEPS 1-16", T_MID);
    cv_text(150, 4, &AF_S, style_name(), T_MID);
    for (i = 0; i < 16u; i++) {
        int32_t x = 6 + (int32_t)(i % 8u) * 29, y = 24 + (int32_t)(i / 8u) * 38;
        uint32_t s = half + i;
        cv_rect(x, y, 26, 30, step_colour(d, s));
        cv_frame(x, y, 26, 30, seq.play && seq.step == s ? T_ACCENT : T_DIM);
        put_num(b, (int32_t)s + 1);
        cv_text_in(x, y + 9, 26, &AF_S, b,
                   st.over[d][s] == STEP_ON || st.over[d][s] == STEP_ACCENT ? T_BG : T_TEXT, step_colour(d, s));
    }
}

static void draw_steps_bottom(void)
{
    uint32_t d, i, half = ui.sub * 16u;
    for (d = 0; d < NDRUM; d++) {
        int32_t y = 4 + (int32_t)d * 21;
        cv_text(6, y + 1, &AF_S, DRUM_NAME[d], d == st.drum ? DRUM_COL[d] : T_DIM);
        for (i = 0; i < 16u; i++) {
            int32_t x = 32 + (int32_t)i * 12;
            cv_rect(x, y, 10, 16, step_colour(d, half + i));
            if (seq.play && seq.step == half + i)
                cv_frame(x, y, 10, 16, T_ACCENT);
        }
    }
}

static void draw_title(const char *name, const char *detail)   /* a drum page's top line */
{
    cv_text(8, 4, &AF_M, DRUM_NAME[st.drum], DRUM_COL[st.drum]);
    cv_text(40, 4, &AF_M, name, T_TEXT);
    cv_text(8, 26, &AF_S, detail, T_MID);
}

static void draw_matrix(uint32_t first)          /* four rows of the table per strip */
{
    char b[16];
    uint32_t r;
    for (r = 0; r < 4u; r++) {
        const uint8_t *m = st.mat[first + r];
        uint16_t bg = first + r == ui.slot ? T_RAISE : T_BG;
        int32_t y = (int32_t)r * 21 + 2;
        cv_rect(2, y, 236, 19, bg);
        put_num(b, (int32_t)(first + r) + 1);
        cv_text_on(6, y + 3, &AF_S, b, T_MID, bg);
        cv_text_on(22, y + 3, &AF_S, SRC_NAME[m[MX_SRC]], T_TEXT, bg);
        cv_text_on(94, y + 3, &AF_S, DST_NAME[m[MX_DST]], T_TEXT, bg);
        cv_text_on(166, y + 3, &AF_S, DRUM_NAME[m[MX_DRUM]], DRUM_COL[m[MX_DRUM]], bg);
        put_num(b, (int32_t)m[MX_AMT] - 64);
        cv_text_r(234, y + 3, &AF_S, b, T_THEME, bg);
    }
}

static void draw_top(void)
{
    char b[32];
    uint32_t d = st.drum, i;
    cv_begin(240, 104, T_BG);
    switch (ui.page) {
    case PG_MAIN:
        draw_map();
        break;
    case PG_STEPS:
        draw_steps_top();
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
        draw_matrix(0);
        break;
    default:
        cv_text(8, 4, &AF_M, "GLOBAL", T_TEXT);
        join(b, "SWING (SELECT):", st.swing);
        cv_text(8, 26, &AF_S, b, T_MID);
        cv_text(8, 44, &AF_S, gl.trs_in ? "TRS MIDI IN: ON (ALGORITHM)" : "TRS MIDI IN: OFF (ALGORITHM)", T_MID);
        cv_text(8, 62, &AF_S, "MIDI CLOCK SYNC: SOON", T_DIM);
        cv_text(8, 82, &AF_S, APP_NAME " " APP_VERSION, T_MID);
        break;
    }
    cv_blit(0, 24);
}

static void draw_bottom(void)
{
    uint32_t d = st.drum;
    const uint8_t *p = st.snd[d];
    cv_begin(240, 88, T_BG);
    switch (ui.page) {
    case PG_MAIN:
        draw_bars();
        break;
    case PG_STEPS:
        draw_steps_bottom();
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
        draw_matrix(4);
        break;
    default:
        card_num(0, "TEMPO", st.bpm);
        card(1, "CLOCK", gl.clock_int ? "INT" : "AUTO");
        card_num(2, "CHANNEL", gl.channel);
        card(3, "NOTES", gl.note_out ? "ON" : "OFF");
        break;
    }
    cv_blit(0, 128);
}

static void draw_footer(void)
{
    cv_begin(240, 24, T_BG);
    if (ui.msg)
        cv_text_in(0, 5, 240, &AF_S, ui.msg, T_ACCENT, T_BG);
    else if (ui.page == PG_MATRIX)
        cv_text_in(0, 5, 240, &AF_S, "K1 DEST  K2 DRUM  K3 AMOUNT  SOON", T_DIM, T_BG);
    else if (ui.page == PG_MAIN)
        cv_text_in(0, 5, 240, &AF_S,
                   ui.sub ? "K1 BD   K2 SD   K3 HH   K4 PC" : "K1 X   K2 Y   K3 CHAOS   K4 FILLS", T_DIM, T_BG);
    cv_blit(0, 216);
}

static void ui_draw(void)
{
    uint32_t h = HASH0, v[9], hv[6], i;
    v[0] = ui.page;
    v[1] = ui.sub;
    v[2] = ui.lfo;
    v[3] = ui.slot;
    v[4] = ui.fill_held;
    v[5] = ui.flash;
    v[6] = seq.play ? 1u + seq.step : 0u;
    v[7] = seq.rec;
    v[8] = hash_bytes(HASH0, (const void *)seq.offset, sizeof seq.offset);     /* chaos moves the map's steps */
    h = hash_bytes(hash_bytes(hash_bytes(h, &st, sizeof st), &gl, sizeof gl), v, sizeof v);
    hv[0] = ui.page;
    hv[1] = ui.target;
    hv[2] = st.scene;
    hv[3] = st.bpm;
    hv[4] = seq.play;
    hv[5] = seq.rec;
    if (app_redraw) {
        app_redraw = 0;
        lcd_fill(0, 0, 240, 240, T_BG);
        for (i = 0; i < 4u; i++)
            ui.sig[i] = 0;
    }
    i = hash_bytes(HASH0, hv, sizeof hv);
    if (i != ui.sig[0]) {
        ui.sig[0] = i;
        draw_header();
    }
    /* the strips redraw one a frame at most when both change: a blit of either is ~30 ms */
    if (h != ui.sig[1]) {
        ui.sig[1] = h;
        draw_top();
    }
    if (h != ui.sig[2]) {
        ui.sig[2] = h;
        draw_bottom();
    }
    i = hash_bytes(hash_bytes(HASH0, &ui.msg, sizeof ui.msg), v, 2u * sizeof v[0]);    /* page, sub */
    if (i != ui.sig[3]) {
        ui.sig[3] = i;
        draw_footer();
    }
}

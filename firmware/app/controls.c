/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ohanadev87-beep */
/* Keys, buttons, knobs, LEDs, scenes and saving (main loop): the controls table of docs/SPEC.md. */

/* the 16 white and 11 black keys of F3 .. G5, as note key numbers */
static const uint8_t WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t BLACK[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};

#define SAVE_HOLD_MS 1000u
#define IDLE_SAVE_MS 5000u
#define MSG_MS 1500u
#define POT_LOW 8            /* the ADC's ends (of 0 .. 1023) that count as fully down and fully up */
#define POT_HIGH 1015
#define POT_STEP 4           /* smaller changes between the ends are noise */

static struct {
    uint32_t buttons, notes;         /* last frame's */
    uint32_t save_t0;
    uint8_t save_held, save_turned;
    uint32_t state_hash, saved_hash; /* the state as last seen / as in slot 0 */
    uint32_t change_ms;
    uint8_t pending;                 /* a scene waiting for the next step (seq.scene_req) */
    int32_t pot;                     /* MASTER as last taken */
    uint8_t hits[NDRUM];
    uint32_t flash_until[NDRUM];
    uint8_t fill_base[NDRUM];        /* the fills' balance that KNOB 4 shifts (fills_turn) */
    uint8_t fill_seen[NDRUM];        /* the fills as it left them */
    int32_t fill_shift;
} ctl;
static char msg_buf[24];

static void message(const char *what, int32_t n)
{
    if (n >= 0)
        join(msg_buf, what, n);
    else
        str_cpy(msg_buf, what, sizeof msg_buf);
    ui.msg = 0;                      /* a new signature even when the text's address is the same */
    ui.sig[3] = 0;
    ui.msg = msg_buf;
    ui.msg_until = fm1_ms + MSG_MS;
}

static void turn(uint8_t *v, int32_t steps, int32_t lo, int32_t hi)
{
    int32_t n = *v + steps;
    *v = (uint8_t)(n < lo ? lo : n > hi ? hi : n);
}

/* the fills as they are become the balance fills_turn shifts */
static void fills_rebase(void)
{
    uint32_t d;
    for (d = 0; d < NDRUM; d++)
        ctl.fill_base[d] = ctl.fill_seen[d] = st.fill[d];
    ctl.fill_shift = 0;
}

/* all fills up or down together. A drum that reaches an end waits there while the others go on, and the balance
 * comes back when the knob does: the shift is added to the balance, not to the fills. A fill changed elsewhere (its
 * own knob, a scene) starts a new balance. */
static void fills_turn(int32_t steps)
{
    int32_t lo = 255, hi = 0, n;
    uint32_t d, changed = 0;
    if (!steps)
        return;
    for (d = 0; d < NDRUM; d++)
        changed |= ctl.fill_seen[d] != st.fill[d];
    if (changed)
        fills_rebase();
    for (d = 0; d < NDRUM; d++) {
        n = ctl.fill_base[d];
        lo = n < lo ? n : lo;
        hi = n > hi ? n : hi;
    }
    n = ctl.fill_shift + steps * 4;              /* no further than all empty / all full: no dead travel */
    ctl.fill_shift = n < -hi ? -hi : n > 255 - lo ? 255 - lo : n;
    for (d = 0; d < NDRUM; d++) {
        n = ctl.fill_base[d] + ctl.fill_shift;
        st.fill[d] = ctl.fill_seen[d] = (uint8_t)(n < 0 ? 0 : n > 255 ? 255 : n);
    }
}

static void scene_cancel(void)       /* before anything writes scene_next: the ISR no longer takes it */
{
    seq.scene_req = 0;
    ctl.pending = 0;
}

static void scene_apply(void)        /* stopped: at once */
{
    scene_cancel();
    st = scene_next;
    fills_rebase();
}

static void scene_select(int32_t steps)
{
    uint8_t t = ui.target;
    turn(&t, steps, 0, NSCENE - 1);
    if (t == ui.target)
        return;
    ui.target = t;
    if (ctl.save_held) {             /* choosing where to save: nothing is loaded */
        ctl.save_turned = 1;
        return;
    }
    scene_cancel();
    if (!state_load(SLOT_SCENE + t, &scene_next)) {
        st.scene = t;                /* an empty slot keeps what is playing, ready to be saved there */
        message("EMPTY SCENE", t + 1);
        return;
    }
    scene_next.scene = t;
    if (seq.play) {
        ctl.pending = 1;
        __asm__ volatile("" ::: "memory");       /* scene_next is written before the ISR may take it */
        seq.scene_req = 1;
    } else
        scene_apply();
}

static void scene_save(void)
{
    scene_cancel();
    st.scene = ui.target;
    if (store_save(SLOT_SCENE + ui.target, APP_ID, &st, sizeof st))
        message("SAVE FAILED", -1);
    else
        message("SAVED SCENE", ui.target + 1);
}

static void set_page(uint32_t page)
{
    if (ui.page != page) {
        ui.page = (uint8_t)page;
        ui.sub = 0;
        ui.fill_held = 0;
        seq.full = 0;
    }
}

static void buttons(void)
{
    uint32_t now = fm1_in.buttons, pressed = now & ~ctl.buttons, released = ctl.buttons & ~now;
    static const struct { uint8_t button, page; } PAGES[] = {
        {B_EDIT, PG_SOUND}, {B_FX, PG_FX},         {B_ENV, PG_ENV}, {B_LFO, PG_LFO},
        {B_SCL, PG_MATRIX}, {B_SEQ, PG_STEPS},     {B_GLO, PG_GLOBAL},
    };
    uint32_t i;
    int chord = panel_held(B_OCTDN) && panel_held(B_OCTUP);      /* recovery (UBOOT): not ours */
    ctl.buttons = now;
    for (i = 0; i < sizeof PAGES / sizeof PAGES[0]; i++)
        if (pressed & panel_mask(PAGES[i].button))
            set_page(PAGES[i].page);
    if (pressed & panel_mask(B_HOME)) {
        if (ui.page == PG_MAIN)
            ui.sub ^= 1u;
        else
            set_page(PG_MAIN);
    }
    if (!chord && (pressed & (panel_mask(B_OCTDN) | panel_mask(B_OCTUP))) &&
        (ui.page == PG_SOUND || ui.page == PG_STEPS || ui.page == PG_MAIN))
        ui.sub = (pressed & panel_mask(B_OCTUP)) ? 1 : 0;
    if (pressed & panel_mask(B_PLAY))
        seq.play = !seq.play;
    if (pressed & panel_mask(B_REC))
        seq.rec = !seq.rec;
    seq.roll = (uint8_t)panel_held(B_ARP);
    if (pressed & panel_mask(B_SAVE)) {
        ctl.save_held = 1;
        ctl.save_turned = 0;
        ctl.save_t0 = fm1_ms;
    }
    if ((released & panel_mask(B_SAVE)) && ctl.save_held) {
        ctl.save_held = 0;
        if (ctl.save_turned || fm1_ms - ctl.save_t0 >= SAVE_HOLD_MS)
            scene_save();
        else
            message("HOLD SAVE 1 SEC", -1);
    }
}

static void keys(void)
{
    uint32_t now = fm1_in.notes, pressed = now & ~ctl.notes, i;
    ctl.notes = now;
    if (ui.page == PG_STEPS) {
        for (i = 0; i < 16u; i++)
            if (pressed & (1u << WHITE[i])) {
                uint8_t *o = &st.over[st.drum][ui.sub * 16u + i];
                *o = (uint8_t)((*o + 1u) % NOVER);
            }
    } else {
        for (i = 0; i < NDRUM; i++) {
            if (pressed & (1u << WHITE[i]))
                st.mutes ^= (uint8_t)(1u << i);
            if (pressed & (1u << WHITE[NDRUM + i]))
                seq.pad[i]++;
        }
    }
    ui.fill_held = 0;
    for (i = 0; i < NDRUM; i++) {
        if (ui.page == PG_MAIN && (now & (1u << BLACK[i])))
            ui.fill_held |= (uint8_t)(1u << i);
        else if (ui.page != PG_MAIN && (pressed & (1u << BLACK[i])))
            st.drum = (uint8_t)i;
    }
    seq.full = ui.fill_held;
}

static void encoders(void)
{
    int32_t sel = panel_enc(EN_SELECT), alg = panel_enc(EN_ALGO), pre = panel_enc(EN_PRESET), k[4];
    uint32_t i, d;
    for (i = 0; i < 4u; i++)
        k[i] = panel_enc(EN_K1 + i);
    if (pre)
        scene_select(pre);
    if (ui.page == PG_MAIN) {
        turn(&st.x, sel * 4, 0, 255);            /* SELECT and ALGORITHM: X and Y on both pages */
        turn(&st.y, alg * 4, 0, 255);
        if (!ui.sub) {
            turn(&st.x, k[0] * 4, 0, 255);
            turn(&st.y, k[1] * 4, 0, 255);
            turn(&st.chaos, k[2] * 4, 0, 255);
            fills_turn(k[3]);
        } else
            for (i = 0; i < NDRUM; i++)
                turn(&st.fill[i], k[i] * 4, 0, 255);
        return;
    }
    if (ui.page == PG_LFO)
        turn(&ui.lfo, sel, 0, 1);
    else if (ui.page == PG_MATRIX)
        turn(&ui.slot, sel, 0, NSLOT - 1);
    else if (ui.page != PG_GLOBAL)
        turn(&st.drum, sel, 0, NDRUM - 1);
    d = st.drum;
    switch (ui.page) {
    case PG_SOUND:
        if (!ui.sub) {
            for (i = 0; i < 4u; i++)
                turn(&st.snd[d][i], k[i], 0, 127);
        } else {
            turn(&st.snd[d][SND_LEVEL], k[0], 0, 127);
            turn(&st.snd[d][SND_PAN], k[1], 0, 127);
        }
        break;
    case PG_FX:
        turn(&st.fx[d], alg, 0, NFX - 1);
        for (i = 0; i < 4u; i++)
            turn(&st.fxp[d][i], k[i], 0, 127);
        break;
    case PG_ENV:
        turn(&st.env[d][ENV_ATTACK], k[0], 0, 127);
        turn(&st.snd[d][SND_DECAY], k[1], 0, 127);
        turn(&st.env[d][ENV_MATTACK], k[2], 0, 127);
        turn(&st.env[d][ENV_MDECAY], k[3], 0, 127);
        break;
    case PG_LFO:
        turn(&st.lfo[ui.lfo][LFO_SHAPE], k[0], 0, NSHAPE - 1);
        turn(&st.lfo[ui.lfo][LFO_RATE], k[1], 0, 127);
        turn(&st.lfo[ui.lfo][LFO_SYNC], k[2], 0, 1);
        turn(&st.lfo[ui.lfo][LFO_RESET], k[3], 0, 1);
        break;
    case PG_MATRIX:
        turn(&st.mat[ui.slot][MX_SRC], alg, 0, NSRC - 1);
        turn(&st.mat[ui.slot][MX_DST], k[0], 0, NDST - 1);
        turn(&st.mat[ui.slot][MX_DRUM], k[1], 0, NDRUM - 1);
        turn(&st.mat[ui.slot][MX_AMT], k[2], 0, 127);
        break;
    case PG_GLOBAL:
        turn(&st.swing, sel, 50, 75);
        turn(&gl.trs_in, alg, 0, 1);
        turn(&st.bpm, k[0], 40, 240);
        turn(&gl.clock_int, k[1], 0, 1);
        turn(&gl.channel, k[2], 1, 16);
        turn(&gl.note_out, k[3], 0, 1);
        break;
    default:
        break;
    }
}

/* MASTER: the output level, with a square law so the travel sounds even */
static void master_read(void)
{
    int32_t v = fm1_adc_read(FM1_ADC_MASTER), lin;
    if (v < 0)                       /* a timeout: the level stays */
        return;
    v = v < POT_LOW ? POT_LOW : v > POT_HIGH ? POT_HIGH : v;
    if (v != POT_LOW && v != POT_HIGH && v - ctl.pot < POT_STEP && ctl.pot - v < POT_STEP)
        return;
    ctl.pot = v;
    lin = (v - POT_LOW) * MASTER_FULL / (POT_HIGH - POT_LOW);
    master_target = lin * lin / MASTER_FULL;
}

static void leds(void)
{
    uint32_t i, now = fm1_in.buttons;
    for (i = 0; i < 27u; i++)
        fm1_led_key(14u + i, 0);
    for (i = 0; i < 14u; i++)
        fm1_led_key(i, (int)((now >> i) & 1u));
    if (seq.play)
        fm1_led_key(panel.btn[B_PLAY], 1);
    if (seq.rec)
        fm1_led_key(panel.btn[B_REC], 1);
    if (ui.page == PG_STEPS) {
        for (i = 0; i < 16u; i++) {
            uint32_t s = ui.sub * 16u + i, o = st.over[st.drum][s];
            int lit = o == STEP_ON || o == STEP_ACCENT;
            if (seq.play && seq.step == s)
                lit = !lit;
            fm1_led_key(14u + WHITE[i], lit);
        }
    } else {
        for (i = 0; i < NDRUM; i++) {
            fm1_led_key(14u + WHITE[i], !((st.mutes >> i) & 1u));        /* lit: audible */
            fm1_led_key(14u + WHITE[NDRUM + i], ((ui.flash >> i) | (fm1_in.notes >> WHITE[NDRUM + i])) & 1u);
        }
    }
    for (i = 0; i < NDRUM; i++)
        fm1_led_key(14u + BLACK[i], ui.page == PG_MAIN ? (ui.fill_held >> i) & 1u : i == st.drum);
}

/* what changes by itself: flashes, the message's end, a queued scene, saving the state and the globals when stopped */
static void housekeeping(void)
{
    uint32_t i, h;
    ui.flash = 0;
    for (i = 0; i < NDRUM; i++) {
        if (ctl.hits[i] != seq.hits[i]) {
            ctl.hits[i] = seq.hits[i];
            ctl.flash_until[i] = fm1_ms + 80u;
        }
        if ((int32_t)(ctl.flash_until[i] - fm1_ms) > 0)
            ui.flash |= (uint8_t)(1u << i);
    }
    if (ui.msg && (int32_t)(fm1_ms - ui.msg_until) >= 0)
        ui.msg = 0;
    if (ctl.pending && !seq.scene_req) {         /* the ISR took it */
        ctl.pending = 0;
        fills_rebase();
    } else if (ctl.pending && !seq.play)         /* stopped before the next step */
        scene_apply();

    h = hash_bytes(hash_bytes(HASH0, &st, sizeof st), &gl, sizeof gl);
    if (h != ctl.state_hash) {
        ctl.state_hash = h;
        ctl.change_ms = fm1_ms;
    } else if (h != ctl.saved_hash && !seq.play && !seq.roll && fm1_ms - ctl.change_ms >= IDLE_SAVE_MS) {
        ctl.saved_hash = h;          /* (a failure is not retried every frame) */
        if (store_save(SLOT_STATE, APP_ID, &st, sizeof st) || store_save(SLOT_GLOBAL, APP_ID, &gl, sizeof gl))
            message("SAVE FAILED", -1);
    }
}

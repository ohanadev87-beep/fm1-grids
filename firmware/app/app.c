/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ohanadev87-beep */
/* GridBOX: a four-part drum machine with a Grids-style pattern map (docs/SPEC.md). The five hooks of app.h and the
 * parts, in dependency order. */
#ifndef APP_NAME
#define APP_NAME "GRIDBOX"
#endif
#ifndef APP_VERSION
#define APP_VERSION "v0.1"       /* build.py --release X.Y */
#endif
#define APP_ID 0x4C7E19D3u       /* this app's records in the store (store.c): every app its own, so another firmware's
                                  * data in the same flash reads as empty. Drawn anew when the state went from six
                                  * drums to four (it was 0x92FA6286): the old records have another layout */

#include "data.c"
#include "sound.c"
#include "map.c"
#include "seq.c"
#include "ui.c"
#include "controls.c"

#define PALETTE_HICON 7u         /* black, full colour: the default grey one would flatten the drum colours */

static void app_audio(int32_t *out, uint32_t n)
{
    uint32_t pkt, source;
    while (midi_in_take(&pkt, &source))
        seq_midi(pkt, source);
    seq_block(n);
    drums_render(out, n);
    master_apply(out, n);
}

static void app_audio_stop(void) { seq.stop_req = 1; }

static void app_init(void)
{
    palette_set(PALETTE_HICON);
    global_load();
    state_load(SLOT_STATE, &st);
    seq_chaos();
    ui.page = PG_MAIN;
    ui.sub = 0;
    ui.target = st.scene;
    master_read();                   /* before the audio starts: the first hit is already at the pot's level */
    ctl.state_hash = ctl.saved_hash = hash_bytes(hash_bytes(HASH0, &st, sizeof st), &gl, sizeof gl);
    app_redraw = 1;
    ui_draw();
}

static void app_frame(void)
{
    buttons();
    keys();
    encoders();
    master_read();
    housekeeping();
    leds();
    ui_draw();
}

static const char *app_fault_name(void) { return APP_NAME " CRASH"; }

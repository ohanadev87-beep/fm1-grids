/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ohanadev87-beep */
/* The placeholder kit (audio ISR): one voice per drum, a triangle with a falling pitch mixed with noise, a one-pole
 * low pass, an attack / decay amplitude, level and pan. The real engines come later behind the same three calls:
 * drum_trigger, drum_render, drums_silence. Reads tune, decay, tone, colour, level, pan and attack from st. */

#define ENV_FULL 32767
#define VEL_NORMAL 90u
#define VEL_ACCENT 127u

static struct {
    uint32_t phase, inc, end;    /* the pitch falls from inc to end */
    int32_t env, rise, gain;     /* env 0 .. 32767; rise: the attack's step per block, 0 = decaying; gain: as sounded */
    int32_t coef;                /* decay factor per block, Q15 */
    int32_t vel, lp;
} voice[NDRUM];
static uint32_t noise_state = 0x12345678u;

/* phase increments at TUNE 64: 55, 180, 400, 900, 110, 800 Hz (2^32 f / 44100) */
static const uint32_t BASE_INC[NDRUM] = {5356535u, 17530479u, 38956620u, 87652394u, 10713070u, 77913240u};

static __attribute__((noinline)) void drum_trigger(uint32_t d, uint32_t vel)
{
    const uint8_t *p = st.snd[d];
    uint32_t dec = p[SND_DECAY], atk = st.env[d][ENV_ATTACK];
    voice[d].end = (BASE_INC[d] >> 6) * p[SND_TUNE];
    voice[d].inc = voice[d].end * (d == 0u || d == 4u ? 4u : 1u);    /* kick and tom sweep down */
    voice[d].rise = atk ? ENV_FULL / (int32_t)(1u + atk * 2u) : ENV_FULL;
    voice[d].coef = 32768 - 32768 / (int32_t)(8u + dec * dec / 16u);    /* time constant ~6 ms .. 0.75 s */
    voice[d].vel = (int32_t)vel;
}

static void drums_silence(void)
{
    uint32_t d;
    for (d = 0; d < NDRUM; d++) {
        voice[d].env = voice[d].rise = voice[d].gain = voice[d].lp = 0;
    }
}

/* adds n frames (<= CTL) of drum d to the stereo mix */
static __attribute__((noinline)) void drum_render(uint32_t d, int32_t *out, uint32_t n)
{
    const uint8_t *p = st.snd[d];
    int32_t noise_amt = p[SND_COLOUR], tone = 16 + p[SND_TONE] * 2, pan = p[SND_PAN];
    int32_t target, g, step, lp = voice[d].lp, i;
    uint32_t phase = voice[d].phase, inc = voice[d].inc;

    if (voice[d].rise) {
        voice[d].env += voice[d].rise;
        if (voice[d].env >= ENV_FULL) {
            voice[d].env = ENV_FULL;
            voice[d].rise = 0;
        }
    } else
        voice[d].env = voice[d].env * voice[d].coef >> 15;
    if (inc > voice[d].end)
        voice[d].inc = inc - ((inc - voice[d].end) >> 3);
    target = (voice[d].env * voice[d].vel >> 7) * p[SND_LEVEL] >> 7;
    g = voice[d].gain << 5;
    step = target - voice[d].gain;                   /* ramp across the block (CTL = 32): no clicks */
    for (i = 0; i < (int32_t)n; i++) {
        int32_t tri, noise, s;
        phase += inc;
        tri = (int32_t)(phase >> 16) - 32768;
        tri = (tri < 0 ? -tri : tri) * 2 - 32768;
        noise_state ^= noise_state << 13;
        noise_state ^= noise_state >> 17;
        noise_state ^= noise_state << 5;
        noise = (int32_t)(noise_state >> 16) - 32768;
        s = (tri * (127 - noise_amt) + noise * noise_amt) >> 7;
        lp += (s - lp) * tone >> 8;                  /* tone 127: nearly open */
        g += step;
        s = (lp * (g >> 5) >> 15) * 3 >> 3;          /* headroom for six voices */
        out[2 * i] += s * (127 - pan) >> 6;
        out[2 * i + 1] += s * pan >> 6;
    }
    voice[d].phase = phase;
    voice[d].lp = lp;
    voice[d].gain = target;
}

/* the MASTER pot's gain, Q12 (4096: unity). The main loop sets the target (controls.c master_read), the ISR ramps to
 * it across a block so a turning pot does not zipper. Zero at boot: silent until the pot has been read. */
#define MASTER_FULL 4096
static volatile int32_t master_target;
static int32_t master_now;

static __attribute__((noinline)) void master_apply(int32_t *out, uint32_t n)   /* n: CTL = 32 */
{
    int32_t target = master_target, step = target - master_now, g = master_now << 5;
    uint32_t i;
    for (i = 0; i < n; i++) {
        g += step;
        out[2u * i] = out[2u * i] * (g >> 5) >> 12;
        out[2u * i + 1u] = out[2u * i + 1u] * (g >> 5) >> 12;
    }
    master_now = target;
}

static void drums_render(int32_t *out, uint32_t n)
{
    uint32_t d, i;
    for (i = 0; i < 2u * n; i++)
        out[i] = 0;
    for (d = 0; d < NDRUM; d++) {
        if (!voice[d].env && !voice[d].rise && !voice[d].gain) {
            voice[d].lp = 0;                         /* idle: exact silence */
            continue;
        }
        drum_render(d, out, n);
    }
    for (i = 0; i < 2u * n; i++)
        out[i] = out[i] > 32767 ? 32767 : out[i] < -32767 ? -32767 : out[i];
}

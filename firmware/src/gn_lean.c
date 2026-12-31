/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kyle Palaniuk, after Felucca's fx.c and audio.c (Leo Kuroshita) */
/* Gnomad (FORK.md, "V2: the engine's speed"), included by fx.c when no Felucca engine is in the build (GN_ONLY,
 * gn_size_flags.h): the block of the whole mix without the work on silence.
 *
 * What upstream's mix_block does here at full price although nothing sounds in it: each part's buffer (cleared,
 * through DIST, SLICER, level, pan and three sends: all 0, the core renders the tracks), the chorus, delay and reverb
 * buses (their input is the FX layer's THROW alone), and the master twice over (left and right are the same).
 *
 * Here: a part is its modulation, its tokens and its SLICER's clock; the buses run from the first THROW until their
 * output has been one constant for longer than the longest line, then stop and that value is held (their fixed point; a
 * changed setting of theirs has another, so they run again until they have reached it);
 * the master is worked out once and written to both sides, from RAM. The output is upstream's, bit for
 * bit (tests/gn_lean_test.c). */
_Static_assert(GN_CORE_GAIN_Q8 % 256 == 0, "gn_master multiplies by GN_CORE_GAIN_Q8 / 256");
#define GN_GAIN (GN_CORE_GAIN_Q8 / 256)

static struct {
    uint8_t live;                      /* the buses run (0 from power-on: their lines are 0) */
    uint32_t quiet;                    /* samples their output has stood still, no send */
    int32_t lo, hi, hold;              /* its range meanwhile; the value held while they are stopped */
    uint8_t used;                      /* they have run since power-on: the lines may not be 0 */
    uint32_t set0, set1;               /* .. and the settings they ran with */
} gnw;

/* a block needs the buses: they are at work, or a setting of theirs has changed since they stopped */
static int gn_buses_due(void)
{
    const int16_t *g = song.g;
    uint32_t a, b;
    if ((g[G_RTYPE] == 1) != fx.rtype)
        return 1;
    if (!gnw.used)
        return 0;
    a = (uint32_t)g[G_DFDBK] | (uint32_t)g[G_DCOLOR] << 8 | (uint32_t)g[G_DMIX] << 16 | (uint32_t)g[G_RSIZE] << 24;
    b = (uint32_t)g[G_RDAMP] ^ delay_samples() << 8;
    if (a != gnw.set0 || b != gnw.set1) {
        gnw.set0 = a;
        gnw.set1 = b;
        gnw.live = 1;
        gnw.quiet = 0;
    }
    return gnw.live;
}
static int16_t gn_tanh[257];           /* TANH_Q15 in RAM: read twice a sample */
static const int16_t GN_ZERO[CTL];

static void mix_part(track_t *t, uint32_t n)
{
    mod_begin(t);                                       /* the matrix's per-block values into t->p (mod.c) */
    track_render(t, 0, n);
    slicer_track(t, 0, n);                              /* (the SLICER's step clock runs on) */
    if (mod.on)
        mod_end(t);                                     /* the stored values back */
}

/* fx.c master_out on a mono block: x the core's samples, w the held bus value, vol the master level */
static inline __attribute__((always_inline)) void gn_master_run(int32_t *o, const int16_t *x, int32_t w, int32_t vol,
                                                                uint32_t n, uint32_t lc)
{
    const int16_t *tab = gn_tanh;
    int32_t dc = dc_l, er = dce_l, lim = lim_env;
    do {
        int32_t v = (((*x++ * GN_GAIN + w) >> 2) * vol) >> 10, a, y;
        int32_t e = v * 64 - dc + er;                   /* dc_block */
        dc += e >> 12;
        er = e & 4095;
        v -= (dc + 32) >> 6;
        if (lc) {                                       /* LOWCUT, BASS+ */
            uint32_t sh = lc == 2u ? 5u : 6u;
            int32_t b = lc == 2u ? spk_bass(v) : 0;
            v = lowcut1(v, &lc_l1, &lce[0], sh);
            v = lowcut1(v, &lc_l2, &lce[1], sh) + b;
        }
        a = v < 0 ? -v : v;
        if (a > lim)                                    /* the limiter */
            lim += (a - lim) >> 2;
        else if (lim > LIM_T)
            lim -= ((lim - LIM_T) >> 12) + 1;
        if (lim > LIM_T) {
            int32_t g = (int32_t)(((uint32_t)LIM_T << 15) / (uint32_t)lim);
            v = ((v >> 4) * g) >> 11;
            a = v < 0 ? -v : v;
        }
        y = 256;                                        /* softclip */
        if (a < 65536) {
            const int16_t *q = tab + (a >> 8);
            int32_t q0 = q[0];
            y = q0 + (((q[1] - q0) * (a & 255)) >> 8);
        } else {
            y = tab[256];
        }
        if (v < 0)
            y = -y;
        o[0] = y;
        o[1] = y;
        o += 2;
    } while (--n);
    dc_l = dc_r = dc;
    dce_l = dce_r = er;
    lim_env = lim;
}
GN_RAM static void gn_master(int32_t *o, const int16_t *x, int32_t w, int32_t vol, uint32_t n)
{
    gn_master_run(o, x, w, vol, n, 0);
}
static __attribute__((noinline)) void gn_master_lc(int32_t *o, const int16_t *x, int32_t w, int32_t vol, uint32_t n)
{
    gn_master_run(o, x, w, vol, n, fx_lowcut);
    lc_r1 = lc_l1;
    lc_r2 = lc_l2;
    lce[2] = lce[0];
    lce[3] = lce[1];
}

/* audio.c audio_block's last loop: every second left sample to the scope, Q15 -> 24 bit. n a multiple of 2 that
 * divides the scope's length: a block never wraps round in it */
GN_RAM static void gn_post(int32_t *o, int16_t *sc, uint32_t n)
{
    n >>= 1;
    do {
        int32_t a = o[2];
        o[0] *= 128;                                    /* (1 << OUT_SHIFT: audio.c checks it) */
        o[1] *= 128;
        *sc++ = (int16_t)a;
        o[2] = a * 128;
        o[3] *= 128;
        o += 4;
    } while (--n);
}

/* a block the buses skip: only the SPRING's wobble turns on (rev_spring), as it would have */
static inline void gn_buses_rest(void)
{
    if (fx.rtype)
        fx.sp_ph += 2u * LFO_INC[24];
}

/* the buses at work (or the FX layer): upstream's way, the core's block on both sides */
static __attribute__((noinline)) void gn_mix_full(int32_t *out, const int16_t *x, uint32_t n, int perf, int due)
{
    uint32_t i;
    int32_t any = 0;
    for (i = 0; i < n; i++) {
        send_d[i] = send_r[i] = 0;
        mix_l[i] = mix_r[i] = x ? x[i] * GN_GAIN : 0;
    }
    if (perf)
        perf_pre(mix_l, mix_r, send_d, send_r, n);
    for (i = 0; i < n; i++)
        any |= send_d[i] | send_r[i];
    if (any || due) {
        int32_t lo = gnw.lo, hi = gnw.hi, dv = dly_buf[(fx.dly_w - 1u) & (DLY_LEN - 1u)];
        fx_buses(send_c, send_d, send_r, wet, n);       /* (send_c: 0, no part sends to the chorus) */
        for (i = 0; i < n; i++) {
            lo = wet[i] < lo ? wet[i] : lo;
            hi = wet[i] > hi ? wet[i] : hi;
            any |= dly_buf[(fx.dly_w + i) & (DLY_LEN - 1u)] ^ dv;   /* (the line itself: MIX can hide it) */
        }
        gnw.live = gnw.used = 1;
        gnw.quiet += n;
        if (any || hi != lo) {
            gnw.quiet = 0;
            lo = hi = wet[n - 1u];
        } else if (gnw.quiet >= DLY_LEN + CHO_LEN) {
            gnw.live = 0;
            gnw.quiet = 0;
            gnw.hold = wet[n - 1u];
        }
        gnw.lo = lo;
        gnw.hi = hi;
    } else {
        gn_buses_rest();
        for (i = 0; i < n; i++)
            wet[i] = gnw.hold;
    }
    if (perf) {
        perf_master(out, n);
        return;
    }
    for (i = 0; i < n; i++) {
        int32_t l = (((mix_l[i] + wet[i]) >> 2) * (int32_t)song.master_q12) >> 10;
        int32_t r = (((mix_r[i] + wet[i]) >> 2) * (int32_t)song.master_q12) >> 10;
        master_out(&l, &r);
        out[2u * i] = l;
        out[2u * i + 1u] = r;
    }
}

#ifndef GN_PUMP                                    /* lcd.c: the panel's next window, started while the sound is worked out */
#define GN_PUMP() ((void)0)
#endif
static void mix_block(int32_t *out, uint32_t n)
{
    const int16_t *x;
    uint32_t i, lc = fx_lowcut;
    int perf, due;
    GN_PUMP();
    if (!gn_tanh[256])
        for (i = 0; i < 257u; i++)
            gn_tanh[i] = TANH_Q15[i];
    events_block(n);
    perf = perf_begin(n);                               /* the FX hold layer at work (perform.c) */
    for (i = 0; i < NPART; i++)
        mix_part(&trk[i], n);
    x = gn_core_block(n);
    GN_PUMP();
    due = gn_buses_due();
    if (perf || due) {
        gn_mix_full(out, x, n, perf, due);
        return;
    }
    gn_buses_rest();
    if (!x && !gnw.hold && !lc && !dc_l && !dc_r && lim_env == LIM_T) {   /* silence, the master at rest: 0 */
        for (i = 0; i < 2u * n; i++)
            out[i] = 0;
        return;
    }
    if (!x)
        x = GN_ZERO;
    if (lc)
        gn_master_lc(out, x, gnw.hold, (int32_t)song.master_q12, n);
    else
        GN_FAR(gn_master)(out, x, gnw.hold, (int32_t)song.master_q12, n);
}

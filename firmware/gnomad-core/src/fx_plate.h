// Copyright 2014 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// -----------------------------------------------------------------------------
//
// The SPACE plate and the ensemble chorus in this file are a C99 fixed-point port of
// the reverb and ensemble of github.com/pichenettes/eurorack (clouds/dsp/fx/
// reverb.h and fx_engine.h; rings/dsp/fx/ensemble.h) at commit
// d8f473915232af74347762b6365202bfd26f73f6, MIT, header above. Changes made
// for the Gnomad sound core (2026-10-12, SPEC/CHANGES-1.2.1-fx, PROVENANCE.md):
// float became int16 lines and Q15 gains truncated toward zero; the tank runs
// at 22.05 kHz between halfband filters with its line lengths scaled by
// 0.5914 to the nearest primes; our own LFOs, size law and output level;
// the tank runs section by section over a block; the ensemble is mono with our centre, depth/rate controls and
// tap weight. Included once by src/fx.c (owner-authored echo, codec, silence
// logic and the frame driver, SPEC/20), whose helpers it uses.
#ifndef GC_FX_PLATE_H
#define GC_FX_PLATE_H

/* ---- WOBBLE's chorus: the ensemble (P2) ---------------------------- */

/* Exact increment caches: slow = R(rate*2^32,4410000) (SPEC/20), fast =
 * floor(slow*279/32), 8.72x the slow rate (Rings' 1.37e-4/1.57e-5). */
static void chorus_rate(gc_core *c) {
  if (c->mstep[GC_MS_CHORUS_RATE] != c->fx.ckey) {
    c->fx.ckey = c->mstep[GC_MS_CHORUS_RATE];
    c->fx.cinc = (uint32_t)GC_RK((int64_t)c->fx.ckey * 4294967296LL, 4410000u);
    c->fx.cinc2 = (uint32_t)(((uint64_t)c->fx.cinc * 279u) >> 5);
  }
}

/* The chorus line as words (pool offset GC_FX_CHORUS_OFF is even). */
GC_INLINE gc_i16a *chorus_line(gc_core *c) {
  return (gc_i16a *)(void *)(c->fx_pool + GC_FX_CHORUS_OFF);
}

/* Control tick: tap k's delay target is GC_ENS_CENTER + depth*(sin(slow_k) +
 * sin(fast_k)/10) frames, slow_k/fast_k the two LFOs at k*120 degrees,
 * depth = Chorus depth (0..192 frames); Q16 = floor of
 * (depth*(10*s+f)*13107 + 2^15) / 2^16 (13107/2^16 = 0.19999 ~ 65536/327670).
 * The taps then move linearly to the targets over the next GC_KRATE
 * frames. Delays stay within 800 +- 211.2 frames of the 1024-word line. */
#if GC_FX_ENSEMBLE
static void chorus_targets(gc_core *c, uint32_t depth) {
  uint32_t k;
  for (k = 0; k < 3u; k++) {
    int32_t s = gc_sin32(c->fx.clfo + k * 1431655765u);
    int32_t f = gc_sin32(c->fx.clfo2 + k * 1431655765u);
    int32_t t = (int32_t)(GC_ENS_CENTER << 16) +
                (int32_t)gc_Rp2((int64_t)(int32_t)depth * (10 * s + f) * 13107, 16u);
    c->fx.cstep[k] = GC_KRATE == 1 ? t - c->fx.ctap[k]
                                   : (int32_t)gc_floor2(t - c->fx.ctap[k], GC_KRATE_SHIFT);
  }
}
#endif

/* o += the line at Q16 position p, p+step, ..., linearly interpolated. The
 * delays lie between 336 and 1012 frames: a block's own writes are never
 * read by it, and reading first keeps the oldest slots intact. */
GC_HOT static void chorus_read(int32_t *o, const gc_i16a *line, uint32_t p, uint32_t step,
                               unsigned n) {
#if GC_FX_ASMS
  p &= 0x3ffffffu; /* 1024 frames; the reads advance less than two a frame */
#endif
  GC_FX_ASM((p >> 16) + 2u * n < 1023u, fxa_chorus(o, (const int16_t *)(const void *)line, p, step, n))
  do {
    uint32_t i = p >> 16;
    *o++ += gc_lerp16(line[i & 1023u], line[(i + 1u) & 1023u], p & 0xffffu);
    p += step;
  } while (--n);
}

#if GC_FX_ENSEMBLE
/* m frames of the three taps from frame k of the block on; the taps move by
 * cstep before each read. */
static void chorus_taps(gc_core *c, int32_t *o, unsigned k, unsigned m) {
  unsigned i;
  for (i = 0; i < 3u; i++) {
    uint32_t step = 65536u - (uint32_t)c->fx.cstep[i];
    uint32_t p = ((c->fx.cw + k) << 16) - (uint32_t)c->fx.ctap[i] - (uint32_t)c->fx.cstep[i];
    GC_FAR(chorus_read)(o, chorus_line(c), p, step, m);
  }
}
#else
/* The SPEC/20 single-tap chorus: delay_Q16 = 528*65536 + R(depth*65536*
 * sin32(lfo),32767), lfo = this frame's phase before its advance. */
static void chorus_tap(gc_core *c, int32_t *o, unsigned k, unsigned m, const uint16_t *depth,
                       unsigned st) {
  unsigned j;
  for (j = 0; j < m; j++) {
    int32_t sl = gc_sin32(c->fx.clfo + j * c->fx.cinc);
    /* |n| < 192*65536*32767 < 2^40: the magnitude by the exact nested /32767
     * fold, then the sign. */
    uint32_t dm = (uint32_t)gc_fdiv32767((uint64_t)depth[j * st] * 65536u *
                                             (uint32_t)(sl < 0 ? -sl : sl) +
                                         16383u);
    uint32_t p = ((c->fx.cw + k + j) << 16) - (uint32_t)(528 * 65536) +
                 (sl < 0 ? dm : (uint32_t)0 - dm);
    chorus_read(o + j, chorus_line(c), p, 0u, 1u);
  }
}
#endif

/* After the reads: the block's input into the line, the taps' sum scaled.
 * x 5/8 per tap: Rings weighs each tap 0.33; three partly decorrelated taps
 * then return 5.5 dB less energy than the single-tap chorus did, so 5/8
 * (+5.5 dB) keeps WOBBLE's chorus amount where content left it. */
static void chorus_write(gc_core *c, const int32_t *in, int32_t *r, unsigned n) {
  gc_i16a *line = chorus_line(c);
  uint32_t w = c->fx.cw;
  unsigned k;
  for (k = 0; k < n; k++) {
    line[w] = (int16_t)(in ? in[k] : 0);
    w = (w + 1u) & 1023u;
#if GC_FX_ENSEMBLE
    r[k] = gc_Rp2s(r[k] * 5, 3u);
#endif
  }
  (void)r;
  c->fx.cw = (uint16_t)w;
  c->fx.ccnt = (uint16_t)(c->fx.ccnt + n < 1024u ? c->fx.ccnt + n : 1024u);
}

/* ---- SPACE: the plate (P1) ------------------------------------------ */

enum { AP1, AP2, AP3, AP4, DAP1A, DAP1B, DEL1, DAP2A, DAP2B, DEL2 };
#define KAP GC_PLATE_KAP
#define GIN GC_PLATE_GIN
#define GC_PLATE_AP1_TAIL 66u /* plate_tail[AP1] */
GC_STATIC_ASSERT(KAP == 20480u); /* 5/8, and the tail of 66: also in fx_pi32.h */

/* trunc(x*k/2^15) toward zero for |x*k| < 2^31. */
GC_INLINE int32_t pm(int32_t x, uint32_t k) {
  int32_t p = x * (int32_t)k;
  return (p + (int32_t)((uint32_t)(p >> 31) >> 17)) >> 15;
}
/* The same for wider x and k < 2^14: the high word of x*k*2^17. */
GC_INLINE int32_t pmw(int32_t x, int32_t k17) {
  return (int32_t)(((int64_t)x * k17 + (int64_t)(uint32_t)(x >> 31)) >> 32);
}
GC_INLINE int32_t sat16(int32_t x) {
  x = x > 32767 ? 32767 : x;
  return x < -32768 ? -32768 : x;
}

/* The tank's ring runs backwards: at tick t of a block, offset off of line k
 * is the word at_(c, k, off) - t (wrapped once). */
GC_INLINE uint32_t at_(const gc_core *c, unsigned k, uint32_t off) {
  uint32_t i = c->fx.pwp + plate_base[k] + off;
  return i >= GC_FX_PLATE_WORDS ? i - GC_FX_PLATE_WORDS : i;
}
#define PDEC(i) ((i) ? (i) - 1u : GC_FX_PLATE_WORDS - 1u)

/* Clouds' Read(TAIL, s) then WriteAllPass(s') over n ticks; acc in place.
 * Every delay is longer than a block. */
GC_HOT static void plate_ap(int32_t *acc, gc_i16a *z, uint32_t rd, uint32_t wr, unsigned n) {
  GC_FX_ASM(rd >= n - 1u && wr >= n - 1u, fxa_ap(acc, FXC(rd), FXP(wr), n))
  do {
    int32_t r = z[rd], w;
    w = sat16(*acc + pm(r, KAP));
    z[wr] = (int16_t)w;
    *acc++ = r - pm(w, KAP);
    rd = PDEC(rd);
    wr = PDEC(wr);
  } while (--n);
}
/* The line read with -kap and written with +kap (dap1a, dap2b). */
GC_HOT static void plate_an(int32_t *acc, gc_i16a *z, uint32_t rd, uint32_t wr, unsigned n) {
  GC_FX_ASM(rd >= n - 1u && wr >= n - 1u, fxa_an(acc, FXC(rd), FXP(wr), n))
  do {
    int32_t r = z[rd], w;
    w = sat16(*acc - pm(r, KAP));
    z[wr] = (int16_t)w;
    *acc++ = r + pm(w, KAP);
    rd = PDEC(rd);
    wr = PDEC(wr);
  } while (--n);
}
/* ap1 with the smear inside its loop: offset W is rewritten from the
 * interpolated offset q (6..41), then the allpass. Its reads depend on this
 * block's writes, so it runs tick by tick. */
GC_HOT static void plate_ap1(int32_t *acc, gc_i16a *z, uint32_t wr, const uint32_t *q,
                             unsigned n) {
  GC_FX_ASM(wr >= n - 1u && wr + GC_PLATE_AP1_TAIL < GC_FX_PLATE_WORDS,
            fxa_ap1(acc, FXP(wr), q, n))
  do {
    uint32_t i = wr + (*q >> 16), f = (*q++ & 0xffffu) >> 1, j;
    int32_t a, r, w;
    i = i >= GC_FX_PLATE_WORDS ? i - GC_FX_PLATE_WORDS : i;
    j = i + 1u == GC_FX_PLATE_WORDS ? 0u : i + 1u;
    a = z[i];
    a += pm(z[j] - a, f);
    i = wr + GC_PLATE_SMEAR_W;
    z[i >= GC_FX_PLATE_WORDS ? i - GC_FX_PLATE_WORDS : i] = (int16_t)a;
    i = wr + GC_PLATE_AP1_TAIL;
    r = z[i >= GC_FX_PLATE_WORDS ? i - GC_FX_PLATE_WORDS : i];
    w = sat16(*acc + pm(r, KAP));
    z[wr] = (int16_t)w;
    *acc++ = r - pm(w, KAP);
    wr = PDEC(wr);
  } while (--n);
}
/* Half of the loop: acc = in + line*krt through the low-pass state lp. The
 * line is read at rd (del1), or the values read before are in d2 (del2). */
GC_HOT static int32_t plate_lp(int32_t *acc, const int32_t *in, const gc_i16a *z, uint32_t rd,
                               uint32_t krt, int32_t oml17, int32_t lp, unsigned n) {
#if GC_FX_ASMS
  if (rd >= n - 1u) {
    return fxa_lp(acc, in, FXC(rd), krt, oml17, lp, n);
  }
#endif
  do {
    int32_t x = *in++ + pm(z[rd], krt);
    lp = x - pmw(x - lp, oml17);
    *acc++ = lp;
    rd = PDEC(rd);
  } while (--n);
  return lp;
}
GC_HOT static int32_t plate_lpd(int32_t *acc, const int32_t *in, const int32_t *d2, uint32_t krt,
                                int32_t oml17, int32_t lp, unsigned n) {
  do {
    int32_t x = *in++ + pm(*d2++, krt);
    lp = x - pmw(x - lp, oml17);
    *acc++ = lp;
  } while (--n);
  return lp;
}
GC_HOT static void plate_mod(int32_t *o, const gc_i16a *z, uint32_t wr, const uint32_t *q,
                             unsigned n) {
  GC_FX_ASM(wr >= n - 1u && wr + GC_PLATE_MOD_C + GC_PLATE_MOD_A + 2u < GC_FX_PLATE_WORDS,
            fxa_mod(o, FXC(wr), q, n))
  do {
    uint32_t i = wr + (*q >> 16), f = (*q++ & 0xffffu) >> 1, j;
    int32_t a;
    i = i >= GC_FX_PLATE_WORDS ? i - GC_FX_PLATE_WORDS : i;
    j = i + 1u == GC_FX_PLATE_WORDS ? 0u : i + 1u;
    a = z[i];
    *o++ = a + pm(z[j] - a, f);
    wr = PDEC(wr);
  } while (--n);
}
/* Saturated store of acc into a line; o += the stored value. */
GC_HOT static void plate_st(const int32_t *acc, int32_t *o, gc_i16a *z, uint32_t wr, unsigned n) {
  GC_FX_ASM(wr >= n - 1u, fxa_st(acc, o, FXP(wr), n))
  do {
    int32_t w = sat16(*acc++);
    z[wr] = (int16_t)w;
    *o++ += w;
    wr = PDEC(wr);
  } while (--n);
}

/* Size law (P1): s = Reverb feedback / 65535; krt = 0.114 + 0.686*s^2,
 * klp = 0.7226 + 0.1414*s (in-loop low-pass, about 4.5..7 kHz at 22.05 kHz):
 * Q15 krt = 3736 + G(G(c,c),22479), 1-klp = 9090 - G(c,4634). */
static void plate_law(gc_core *c, uint32_t v) {
  if (v != c->fx.pkey) {
    c->fx.pkey = v;
    c->fx.pkrt = (uint16_t)(3736u + gc_Gu(gc_Gu(v, v), 22479u));
    c->fx.poml = (uint16_t)(13926u - gc_Gu(v, 6062u));
  }
}

/* n tank ticks at 22.05 kHz; u holds the decimated S15 inputs on entry, the
 * mono tank outputs del1 + del2 after (Clouds' (wet_l + wet_r)/2, tank
 * units). The tank's sections run one after the other over the block: every
 * delay between them is longer than GC_SEG/2 ticks. */
static void plate_ticks(gc_core *c, int32_t *u, const uint32_t *q1, const uint32_t *q2,
                        unsigned n) {
  gc_i16a *z = (gc_i16a *)(void *)(c->fx_pool + GC_FX_PLATE_OFF);
  int32_t ap[GC_SEG / 2u + 1u], acc[GC_SEG / 2u + 1u], d2[GC_SEG / 2u + 1u];
  uint32_t krt = c->fx.pkrt;
  int32_t oml = (int32_t)c->fx.poml * 131072;
  unsigned i;
  c->fx.pwp = (uint16_t)PDEC(c->fx.pwp); /* the block's first write pointer */
  for (i = 0; i < n; i++) {
    ap[i] = pm(u[i], GIN);
    u[i] = 0;
  }
#define RW(k) z, at_(c, k, plate_tail[k]), at_(c, k, 0u)
  /* The modulated del2 read comes first: the lines follow each other in the
   * ring, so a line's oldest words must be read before the next line's
   * writes of this block reach them (ap1 follows del2). The sections below
   * keep that order. */
  GC_FAR(plate_mod)(d2, z, at_(c, DEL2, 0u), q2, n);
  /* Diffuse through four allpasses, the first with the smear. */
  GC_FAR(plate_ap1)(ap, z, at_(c, AP1, 0u), q1, n);
  GC_FAR(plate_ap)(ap, RW(AP2), n);
  GC_FAR(plate_ap)(ap, RW(AP3), n);
  GC_FAR(plate_ap)(ap, RW(AP4), n);
  /* Loop, first half: the del2 read, damping, two allpasses, del1. */
  c->fx.lp1 = GC_FAR(plate_lpd)(acc, ap, d2, krt, oml, c->fx.lp1, n);
  GC_FAR(plate_an)(acc, RW(DAP1A), n);
  GC_FAR(plate_ap)(acc, RW(DAP1B), n);
  GC_FAR(plate_st)(acc, u, z, at_(c, DEL1, 0u), n);
  /* Second half: del1, damping, two allpasses, del2. */
  c->fx.lp2 = GC_FAR(plate_lp)(acc, ap, z, at_(c, DEL1, plate_tail[DEL1]), krt, oml, c->fx.lp2, n);
  GC_FAR(plate_ap)(acc, RW(DAP2A), n);
  GC_FAR(plate_an)(acc, RW(DAP2B), n);
  GC_FAR(plate_st)(acc, u, z, at_(c, DEL2, 0u), n);
#undef RW
  c->fx.pwp = (uint16_t)(c->fx.pwp >= n - 1u ? c->fx.pwp - (n - 1u)
                                             : c->fx.pwp + GC_FX_PLATE_WORDS - (n - 1u));
  c->fx.pcnt = (uint16_t)(c->fx.pcnt + n < 4095u ? c->fx.pcnt + n : 4095u);
}

/* 11-tap halfband (3,0,-25,0,150,256,150,0,-25,0,3)/512: n outputs from
 * every second position of x on. */
GC_HOT static void plate_down(int32_t *u, const gc_i16a *x, unsigned n) {
  GC_FX_ASM(1, fxa_down(u, (const int16_t *)(const void *)x, n))
  do {
    int32_t s = 3 * (x[0] + x[10]) - 25 * (x[2] + x[8]) + 150 * (x[4] + x[6]) + 256 * x[5];
    *u++ = gc_Rp2s(s, 9u);
    x += 2;
  } while (--n);
}
/* o += S15 at Clouds' mono level (x4 tank units): R(y*GC_PLATE_GOUT, 2^16)
 * = 2*y. Tick frames (tick = 1 first) take the even taps over the last six
 * tank outputs, the frames between them the output two ticks old. t points
 * at the newest output of the first frame. */
GC_STATIC_ASSERT(GC_PLATE_GOUT == 131072);
GC_HOT static void plate_up(int32_t *o, const int32_t *t, unsigned tick, unsigned n) {
  GC_FX_ASM(1, fxa_up(o, t, tick, n))
  do {
    int32_t y;
    if (tick) {
      y = gc_Rp2s(3 * (t[0] + t[-5]) - 25 * (t[-1] + t[-4]) + 150 * (t[-2] + t[-3]), 8u);
    } else {
      y = t[-2];
      t++;
    }
    tick ^= 1u;
    *o++ += sat16(2 * y);
  } while (--n);
}

/* n frames at 44.1 kHz: decimator in, ticks tank ticks (one on every second
 * frame), the same halfband as the 2x interpolator out. pdn holds the last
 * ten inputs, pup the last five tank outputs (oldest first). */
static void fx_plate(gc_core *c, const int32_t *in, int32_t *out, const uint32_t *q1,
                     const uint32_t *q2, unsigned ticks, unsigned n) {
  gc_i16a x[10u + GC_SEG];
  int32_t t[5u + GC_SEG / 2u + 1u];
  unsigned i, tick = c->fx.pp;
  for (i = 0; i < 10u; i++) {
    x[i] = c->fx.pdn[i];
  }
  for (i = 0; i < n; i++) {
    x[10u + i] = (int16_t)(in ? in[i] : 0);
  }
  for (i = 0; i < 10u; i++) {
    c->fx.pdn[i] = x[n + i];
  }
  for (i = 0; i < 5u; i++) {
    t[i] = c->fx.pup[i];
  }
  if (ticks) {
    GC_FAR(plate_down)(t + 5, x + (tick ^ 1u), ticks);
    plate_ticks(c, t + 5, q1, q2, ticks);
  }
  for (i = 0; i < 5u; i++) {
    c->fx.pup[i] = t[ticks + i];
  }
  GC_FAR(plate_up)(out, t + 4u + tick, tick, n);
}

#endif

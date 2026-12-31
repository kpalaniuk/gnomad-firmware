/* Effects lane (SPEC/20-effects.md "Full-rate echo and exact codec",
 * "Silence, clearing and verification"; SPEC/CHANGES-1.2.1-fx for SPACE
 * and the chorus), revision 1.2.1.
 *
 * Pool (exactly 65536 B, host arena): 44100 echo codes at 0, the plate's
 * 9686-word ring at GC_FX_PLATE_OFF, the 1024-sample chorus line at
 * GC_FX_CHORUS_OFF, the rest reserved zero. Samples are stored
 * little-endian through byte access (no pointer punning).
 *
 * SPACE (P1) is a plate reverb: the Griesinger/Dattorro tank as Clouds'
 * reverb runs it (github.com/pichenettes/eurorack clouds/dsp/fx/reverb.h
 * and fx_engine.h, commit d8f473915232af74347762b6365202bfd26f73f6,
 * Copyright 2014 Emilie Gillet, MIT License; src/fx_plate.h carries the
 * notice and the port, NOTICE item 2), rewritten in C99 fixed point: int16 ring, Q15 gains with truncation toward
 * zero, a 22.05-kHz tank between 11-tap halfband filters, our own lengths,
 * LFOs and size law. The chorus (P2) is an ensemble after Rings'
 * (rings/dsp/fx/ensemble.h, same commit and licence): three taps of one
 * line at 120-degree phases of a slow and a fast LFO, level-matched to the
 * single-tap SPEC/20 chorus. The ensemble is the default (GC_FX_ENSEMBLE=1,
 * SPEC/CHANGES-1.2.2-ensemble); GC_FX_ENSEMBLE=0 keeps the single tap. */
#include "gc_internal.h"
#define GC_TABLES_DEFINE_FX
#include "tables.h"

#define CLEAR_FRAMES 176400u /* four seconds of exactly zero send input */
/* The plate's silence clear comes after eight seconds (CHANGES-1.2.1-fx X3):
 * its longest tail (RT60 5.9 s at the largest size) is then about 80 dB
 * down, where four seconds would cut it at about -40 dB. */
#define PLATE_CLEAR_FRAMES 352800u
/* log2(GC_KRATE): the ensemble taps' per-frame step = difference/GC_KRATE */
#define GC_KRATE_SHIFT                                                        \
  (GC_KRATE == 1 ? 0u : GC_KRATE == 2 ? 1u : GC_KRATE == 4 ? 2u : GC_KRATE == 8 ? 3u :     \
   GC_KRATE == 16 ? 4u : GC_KRATE == 32 ? 5u : 6u)
#ifndef ECHO_LEN /* tests/pi32/fx_hash.c shortens it */
#define ECHO_LEN 44100u
#endif

GC_STATIC_ASSERT(GC_LE_HOST); /* lines are read and written as LE words */

/* The FM-1's processor runs the inner loops in assembly (fx_pi32.h) unless a
 * pointer wraps within the block (the plate: one block in 60). */
#if defined(__PI32V2__) && !defined(GC_C_ONLY)
#include "fx_pi32.h"
#define GC_FX_ASM(cond, call)                                                \
  if (cond) {                                                                \
    call;                                                                    \
    return;                                                                  \
  }
#define GC_FX_ASMS 1
#define FXP(i) ((int16_t *)(void *)(z + (i)))
#define FXC(i) ((const int16_t *)(const void *)(z + (i)))
#else
#define GC_FX_ASM(cond, call)
#define GC_FX_ASMS 0
#endif

/* Exact nearest-code encoder (the lower code on ties; sign bit only for
 * nonzero codes). The magnitude table is U[q] = R(m*32767/1984), m = q below
 * 32, else (16+(q&15)) << ((q>>4)-1): m estimated from |x| gives a code whose
 * upper or lower neighbour interval holds |x|; one comparison with the
 * midpoint decides. Checked against the search for every S16 value. Writes
 * the decoded value to *dec. */
GC_INLINE uint32_t echo_code(int32_t x, const uint16_t *tab, int32_t *dec) {
  uint32_t a = (uint32_t)(x < 0 ? -x : x);
  uint32_t m = (a * 3968u) >> 16;
  uint32_t sh = 27u - gc_clz(m | 16u), q = (sh << 4) + (m >> sh), lo, hi;
  q = q > 126u ? 126u : q;
  lo = tab[q];
  hi = tab[q + 1u];
  if (2u * a > lo + hi) {
    q++;
    lo = hi;
  }
  *dec = x < 0 ? -(int32_t)lo : (int32_t)lo;
  return x < 0 && q != 0u ? q | 128u : q;
}
GC_INLINE int32_t echo_dec(uint32_t b, const uint16_t *tab) {
  int32_t u = tab[b & 127u];
  return (b & 128u) ? -u : u;
}

/* Exposed for tests: the SPEC/20 codec. */
uint8_t gc_echo_encode(int32_t x) {
  int32_t d;
  return (uint8_t)echo_code(gc_S15(x), gc_echo_u, &d);
}
int32_t gc_echo_decode(uint8_t b) { return echo_dec(b, gc_echo_u); }

/* Zero-input clear bookkeeping (SPEC/20) over n frames (in = 0: all zero):
 * returns 1 on the frame that must clear and return zero, the
 * clear_at-th consecutive zero input. gc_fx_block makes sure that this
 * frame is a block of its own. */
static int silent(uint32_t *count, uint8_t *done, const int32_t *in, unsigned n,
                  uint32_t clear_at) {
  unsigned i = in ? n : 0u;
  while (i && in[i - 1u] == 0) {
    i--;
  }
  if (i) {
    *count = n - i;
    *done = 0;
    return 0;
  }
  *count = *count + n < clear_at ? *count + n : clear_at;
  if (*count == clear_at && !*done) {
    *done = 1;
    return 1;
  }
  return 0;
}

/* A clear zeroes the processor's line, so that reads need no age check. It
 * runs once per silence, when nothing else is due; ecnt, ccnt and pcnt say
 * whether anything was written since the last one. */
static void wipe(gc_core *c, uint32_t off, uint32_t bytes) {
  uint32_t *p = (uint32_t *)(void *)(c->fx_pool + off), n = bytes / 16u;
  for (; n; n--, p += 4) {
    p[0] = 0;
    p[1] = 0;
    p[2] = 0;
    p[3] = 0;
  }
  gc_zero(p, bytes & 15u);
}
static void clear_echo(gc_core *c) {
  if (c->fx.ecnt) {
    wipe(c, 0, ECHO_LEN);
  }
  c->fx.ecnt = 0;
  c->fx.eerr = 0;
  c->fx.eold = c->fx.enew; /* fade completes as part of clearing */
  c->fx.ek = 64;
  c->fx.eq = 1;
}
static void clear_plate(gc_core *c) {
  if (c->fx.pcnt) {
    wipe(c, GC_FX_PLATE_OFF, 2u * GC_FX_PLATE_WORDS);
  }
  c->fx.pcnt = 0;
  c->fx.lp1 = 0;
  c->fx.lp2 = 0;
  gc_zero(c->fx.pup, sizeof(c->fx.pup));
  gc_zero(c->fx.pdn, sizeof(c->fx.pdn));
  c->fx.rq = 1;
}
static void clear_chorus(gc_core *c) {
  if (c->fx.ccnt) {
    wipe(c, GC_FX_CHORUS_OFF, 2048u);
  }
  c->fx.ccnt = 0;
  c->fx.cq = 1;
}

/* Echo taps settle on the current Echo time control (init, reset, PANIC,
 * gc_set_initial): old tap = target, fade complete. */
void gc_fx_settle(gc_core *c) {
  c->fx.enew = c->mstep[GC_MS_ECHO_TIME];
  c->fx.eold = c->fx.enew;
  c->fx.ek = 64;
}

/* PANIC on track 255: all wet audio state cleared (the lines written since
 * the last clear), controls, LFO phases and control-rate values kept. */
void gc_fx_panic(gc_core *c) {
  c->fx.ezero = c->fx.czero = c->fx.rzero = 0;
  c->fx.eclr = c->fx.cclr = c->fx.rclr = 0;
  c->fx.ew = 0;
  c->fx.cw = 0;
  c->fx.pwp = 0;
  clear_echo(c);
  clear_plate(c);
  clear_chorus(c);
  gc_fx_settle(c);
}

/* init/reset (never on the audio path): every scalar zero, phases restart,
 * the pool bytes zeroed too, ensemble taps at the line centre. */
void gc_fx_reset(gc_core *c) {
  unsigned i;
  gc_zero(c->fx_pool, GC_FX_BYTES);
  gc_zero(&c->fx, sizeof(c->fx));
  c->fx.pkey = 65536u;
  for (i = 0; i < 3u; i++) {
    c->fx.ctap[i] = (int32_t)(GC_ENS_CENTER << 16);
  }
  gc_fx_panic(c);
}

/* o[k] = the codes at i, i+1, ... of the ring, decoded. */
GC_HOT static void echo_read(int32_t *o, const uint8_t *line, uint32_t i, const uint16_t *tab,
                             unsigned n) {
  GC_FX_ASM(i + n <= ECHO_LEN, fxa_eread(o, line + i, tab, n))
  do {
    *o++ = echo_dec(line[i], tab);
    i++;
    i = i == ECHO_LEN ? 0u : i;
  } while (--n);
}
static const int32_t fx_zero = 0;

/* The recurrence after the taps are read: r = the echo output; the target is
 * S15(in + G(r,feedback)). First-order error feedback (CHANGES-1.1.2 C21):
 * quantise the target plus the previous residual; keep the new residual
 * (<= half a step). */
GC_HOT static void echo_write(gc_core *c, const int32_t *r, const int32_t *in, unsigned ist,
                              const uint16_t *fb, unsigned st, unsigned n) {
  uint8_t *line = c->fx_pool;
  const uint16_t *tab = gc_echo_u;
  uint32_t w = c->fx.ew;
  int32_t err = c->fx.eerr, d;
#if GC_FX_ASMS
  if (st == 0u && w + n < ECHO_LEN) {
    c->fx.eerr = fxa_ewrite(line + w, tab, r, ist ? in : 0, *fb, err, n);
    c->fx.ew = (uint16_t)(w + n);
    return;
  }
#endif
  do {
    int32_t x = *in + gc_G15(*r++, *fb);
    in += ist;
    fb += st;
    x = x > 32767 ? 32767 : x;
    x = (x < -32768 ? -32768 : x) + err;
    x = x > 32767 ? 32767 : x;
    x = x < -32768 ? -32768 : x;
    line[w] = (uint8_t)echo_code(x, tab, &d);
    err = x - d;
    w++;
    w = w == ECHO_LEN ? 0u : w;
  } while (--n);
  c->fx.ew = (uint16_t)w;
  c->fx.eerr = err;
}

/* n <= GC_SEG frames; every delay is at least 441 frames, so the taps are
 * read before the block's writes. Returns 0 when quiet (r untouched). */
static int fx_echo(gc_core *c, const int32_t *in, int32_t *r, unsigned n, const gc_mctl *mc) {
  uint16_t want = c->mstep[GC_MS_ECHO_TIME];
  unsigned k0, k;
  uint32_t w;
  if (want != c->fx.enew) { /* time change: old tap = previous target */
    c->fx.eold = c->fx.enew;
    c->fx.enew = want;
    c->fx.ek = 0;
  }
  k0 = c->fx.ek; /* the fade continues on a clear frame, too */
  c->fx.ek = (uint8_t)(k0 + n < 64u ? k0 + n : 64u);
  if (silent(&c->fx.ezero, &c->fx.eclr, in, n, CLEAR_FRAMES)) {
    clear_echo(c);
    return 0;
  }
  if (c->fx.eq) { /* empty line and zero input: output zero */
    if (c->fx.ezero >= n) {
      return 0;
    }
    c->fx.eq = 0;
  }
  w = c->fx.ew + ECHO_LEN - c->fx.enew;
  GC_FAR(echo_read)(r, c->fx_pool, w >= ECHO_LEN ? w - ECHO_LEN : w, gc_echo_u, n);
  if (k0 < 63u) { /* L(old,new,k,64) */
    int32_t o[GC_SEG];
    w = c->fx.ew + ECHO_LEN - c->fx.eold;
    GC_FAR(echo_read)(o, c->fx_pool, w >= ECHO_LEN ? w - ECHO_LEN : w, gc_echo_u, n);
    for (k = 0; k < n && k0 + k + 1u < 64u; k++) {
      r[k] = o[k] + gc_Rp2s((r[k] - o[k]) * (int32_t)(k0 + k + 1u), 6u);
    }
  }
  GC_FAR(echo_write)(c, r, in ? in : &fx_zero, in ? 1u : 0u, mc->m[GC_MR_ECHO_FB], mc->st, n);
  c->fx.ecnt = (uint16_t)(c->fx.ecnt + n < ECHO_LEN ? c->fx.ecnt + n : ECHO_LEN);
  return 1;
}

#include "fx_plate.h"

GC_HOT static void fx_add(int32_t *o, const int32_t *r, unsigned n) {
  GC_FX_ASM(1, fxa_add(o, r, n))
  do {
    *o++ += *r++;
  } while (--n);
}

/* The three shared processors over n frames. LFOs and the control-rate
 * values advance every frame; each processor keeps its zero-input count and
 * clear (SPEC/20); a quiet processor (empty lines, zero input) is skipped
 * (X2), which is exactly what its recurrence would return. */
int gc_fx_block(gc_core *c, const int32_t *echo_in, const int32_t *space_in,
                const int32_t *chorus_in, int32_t *out, unsigned n, const gc_mctl *mc) {
  int32_t r[GC_SEG];
  uint32_t q1[GC_SEG], q2[GC_SEG]; /* plate read offsets of each tank tick */
  unsigned k, m, tk = 0;
  int on = 0, ch, pl = 0;
  /* A silence clear, and a frame on which the reverb size still moves, are
   * blocks of one frame. */
  if (n > 1u && ((!c->fx.eclr && c->fx.ezero + n >= CLEAR_FRAMES) ||
                 (!c->fx.cclr && c->fx.czero + n >= CLEAR_FRAMES) ||
                 (!c->fx.rclr && c->fx.rzero + n >= PLATE_CLEAR_FRAMES) ||
                 (mc->st && (mc->m[GC_MR_REVERB_FB][0] != mc->m[GC_MR_REVERB_FB][n - 1u] ||
                             mc->m[GC_MR_REVERB_FB][0] != c->fx.pkey)))) {
    for (k = 0; k < n; k++) {
      gc_mctl one;
      for (m = 0; m < (unsigned)GC_MR_RAMPS; m++) {
        one.m[m] = mc->m[m] + k * mc->st;
      }
      one.st = 0;
      on |= gc_fx_block(c, echo_in ? echo_in + k : 0, space_in ? space_in + k : 0,
                        chorus_in ? chorus_in + k : 0, out + k, 1u, &one);
    }
    return on;
  }
  for (k = 0; k < n; k++) {
    out[k] = 0;
  }
  chorus_rate(c);
  if (fx_echo(c, echo_in, r, n, mc)) {
    GC_FAR(fx_add)(out, r, n);
    on = 1;
  }
  ch = 0;
  if (silent(&c->fx.czero, &c->fx.cclr, chorus_in, n, CLEAR_FRAMES)) {
    clear_chorus(c);
  } else if (!c->fx.cq || c->fx.czero < n) {
    c->fx.cq = 0;
    ch = on = 1;
    for (k = 0; k < n; k++) {
      r[k] = 0;
    }
  }
  if (silent(&c->fx.rzero, &c->fx.rclr, space_in, n, PLATE_CLEAR_FRAMES)) {
    clear_plate(c);
  } else if (!c->fx.rq || c->fx.rzero < n) {
    c->fx.rq = 0;
    pl = on = 1;
  }
  for (k = 0; k < n; k += m) {
    unsigned kk = c->fx.kk, i;
    if (kk == 0u) { /* control tick: LFO-derived values (GC_KRATE) */
#if GC_FX_ENSEMBLE
      chorus_targets(c, mc->m[GC_MR_CHORUS_DEPTH][k * mc->st]);
#endif
      c->fx.poff1 = (GC_PLATE_SMEAR_C << 16) +
                    GC_PLATE_SMEAR_A * (uint32_t)(32768 + gc_sin32(c->fx.pl1));
      c->fx.poff2 = (GC_PLATE_MOD_C << 16) +
                    GC_PLATE_MOD_A * (uint32_t)(32768 + gc_sin32(c->fx.pl2));
    }
    m = GC_KRATE - kk;
    m = m < n - k ? m : n - k;
    c->fx.kk = (uint8_t)((kk + m) & (GC_KRATE - 1u));
#if GC_FX_ENSEMBLE
    if (ch) {
      chorus_taps(c, r + k, k, m);
    }
    for (i = 0; i < 3u; i++) {
      c->fx.ctap[i] += (int32_t)m * c->fx.cstep[i];
    }
    c->fx.clfo2 += m * c->fx.cinc2;
#else
    if (ch) {
      chorus_tap(c, r + k, k, m, mc->m[GC_MR_CHORUS_DEPTH] + k * mc->st, mc->st);
    }
#endif
    c->fx.clfo += m * c->fx.cinc;
    c->fx.pl1 += m * GC_PLATE_LFO1_INC;
    c->fx.pl2 += m * GC_PLATE_LFO2_INC;
    if (pl) { /* the tank ticks on the frames whose parity pp ^ frame is 1 */
      for (i = tk; i < (k + m + c->fx.pp) >> 1; i++) {
        q1[i] = c->fx.poff1;
        q2[i] = c->fx.poff2;
      }
      tk = i;
    }
  }
  if (ch) {
    chorus_write(c, chorus_in, r, n);
    GC_FAR(fx_add)(out, r, n);
  }
  if (pl) {
    plate_law(c, *mc->m[GC_MR_REVERB_FB]);
    fx_plate(c, space_in, out, q1, q2, tk, n);
  }
  c->fx.pp ^= n & 1u;
  return on;
}

#ifdef GC_HOST_TEST
int32_t gc_fx_process(gc_core *c, int32_t echo_in, int32_t space_in, int32_t chorus_in,
                      uint32_t *sat) {
  gc_mctl mc;
  int32_t y;
  unsigned i;
  (void)sat; /* no internal S18 stage in these processors */
  for (i = 0; i < (unsigned)GC_MR_RAMPS; i++) {
    mc.m[i] = &c->mramp[i].cur;
  }
  mc.st = 0;
  (void)gc_fx_block(c, &echo_in, &space_in, &chorus_in, &y, 1u, &mc);
  return y;
}
#endif

/* Mixer and master output chain (SPEC/20-effects.md "Mix, controls and
 * safety"): voices in slot order -> per-track sum -> track gain -> R(total,4);
 * sends likewise; wet return from the effects lane; then master filter ->
 * drive -> DC -> master level -> soft ceiling. */
#include "gc_internal.h"
#include "tables.h"

void gc_master_clear(gc_core *c) {
  c->msvf[0] = 0;
  c->msvf[1] = 0;
  c->dc_x = 0;
  c->dc_y = 0;
}

/* Performance ramps (SPEC/01 D07): cur = start + R((target-start)*k,64) for
 * k = 1..64, then still. Writes n values of one ramp; returns nonzero while
 * it still moves after them. */
static unsigned run_ramp(gc_ramp *r, uint16_t *o, unsigned n) {
  int32_t d = (int32_t)r->target - r->start;
  unsigned k = r->k;
  uint16_t cur = r->cur;
  if (k >= 64u) { /* still: one of the track's others moves */
    do {
      *o++ = cur;
    } while (--n);
    return 0;
  }
  do {
    if (k < 64u) {
      k++;
      cur = (uint16_t)(r->start + gc_Rp2s(d * (int32_t)k, 6u));
    }
    *o++ = cur;
  } while (--n);
  r->k = (uint8_t)k;
  r->cur = cur;
  return k < 64u;
}

/* Soft ceiling C(x) of SPEC/20, K=16384, H=29204, memoryless. The rational
 * part is one 32-bit division: n=(H-K)(a-K)+floor(d/2) < 2^32, d < 2^18. */
GC_INLINE int32_t ceiling(int32_t x, uint32_t *clips) {
  const int32_t K = 16384, H = 29204;
  int32_t a = x < 0 ? -x : x, y;
  if (a <= K) {
    return x;
  }
  (*clips)++;
  {
    uint32_t e = (uint32_t)(a - K), d = e + (uint32_t)(H - K);
    y = K + (int32_t)(((uint32_t)(H - K) * e + (d >> 1)) / d);
  }
  if (y > H) {
    y = H;
  }
  return x < 0 ? -y : y;
}
int32_t gc_ceiling(int32_t x, uint32_t *clips) { return ceiling(x, clips); }

/* ---- block loops ---- */

#if defined(__PI32V2__) && !defined(GC_C_ONLY)
#include "mix_pi32.h"
#define GC_MIX_ASM 1
#else
#define GC_MIX_ASM 0
#endif

/* bus += y, or bus = y (put) */
GC_HOT static void mix_add(int32_t *bus, const int32_t *y, unsigned n, int put) {
#if GC_MIX_ASM
  mxa_add(bus, y, n, put);
#else
  do {
    *bus = (put ? 0 : *bus) + *y++;
    bus++;
  } while (--n);
#endif
}
/* bus += G(y,send), y S15; send steps with st */
GC_HOT static void mix_send(int32_t *bus, const int32_t *y, const uint16_t *send, unsigned st,
                            unsigned n, int put) {
#if GC_MIX_ASM
  if (!st) {
    mxa_send(bus, y, *send, n, put);
    return;
  }
#endif
  do {
    *bus = (put ? 0 : *bus) + gc_G15(*y++, *send);
    bus++;
    send += st;
  } while (--n);
}
/* bus += G(x,gain) for a track sum |x| <= 2^18 */
GC_HOT static void mix_gain(int32_t *bus, const int32_t *x, const uint16_t *g, unsigned st,
                            unsigned n, int put) {
#if GC_MIX_ASM
  if (!st) {
    mxa_gain(bus, x, *g, n, put);
    return;
  }
#endif
  do {
    int32_t v = *x++;
    int32_t m = (int32_t)gc_Gw((uint32_t)(v < 0 ? -v : v), gc_g32(*g));
    g += st;
    *bus = (put ? 0 : *bus) + (v < 0 ? -m : m);
    bus++;
  } while (--n);
}
/* x = S15(R(x,4)): a send bus as the effects take it. */
GC_HOT static void mix_bus(int32_t *x, unsigned n) {
#if GC_MIX_ASM
  mxa_bus(x, n);
#else
  do {
    *x = gc_S15i(gc_Rp2s(*x, 2u));
    x++;
  } while (--n);
#endif
}
/* o = S18(R(x,4) + G(wet,gain)); returns the OR of the results. */
GC_HOT static uint32_t mix_wet(int32_t *o, const int32_t *x, const int32_t *wet, const uint16_t *g,
                               unsigned st, unsigned n, uint32_t *sat) {
  uint32_t any = 0;
#if GC_MIX_ASM
  if (st == 0u && !mxa_wet(o, x, wet, *g, n, &any)) {
    return any;
  }
  any = 0;
#endif
  do {
    int32_t w = *wet++;
    int32_t m = (int32_t)gc_Gw((uint32_t)(w < 0 ? -w : w), gc_g32(*g));
    g += st;
    w = gc_S18i(gc_Rp2s(*x++, 2u) + (w < 0 ? -m : m), sat);
    any |= (uint32_t)w;
    *o++ = w;
  } while (--n);
  return any;
}

/* DC blocker (SPEC/20, clarified by CHANGES-1.1.2 C1), master level, soft
 * ceiling. The output history keeps 16 extra fractional bits:
 * Y=(x-prev_x)*2^16+T(prev_Y*c,2^30) with c=GC_DC_LEAK=R(995*2^30,1000) and T
 * truncating toward zero, then y=S18(R(Y,2^16)). T(|Y|*c,2^30) =
 * |Y|-ceil(|Y|*(2^30-c)/2^30) keeps the product inside int64. Under R on the
 * 15-bit state every |y|<=100 was a fixed point, so a residual offset never
 * decayed. Y is clamped to S18*2^16, so R(Y,2^16) needs no further clamp. */
GC_HOT static void mix_master(gc_core *c, const int32_t *x, int16_t *out, const uint16_t *lev,
                              unsigned st, unsigned n, uint32_t *sat, uint32_t *clips) {
  const uint32_t dl = 1073741824u - GC_DC_LEAK;
  int32_t px = c->dc_x;
  int64_t Y = c->dc_y;
#if GC_MIX_ASM
  if (st == 0u) {
    int32_t t[GC_SEG], *y = t;
    if (!mxa_dc(t, x, &c->dc_x, &c->dc_y, dl, *lev, n)) {
      do {
        *out++ = (int16_t)ceiling(*y++, clips);
      } while (--n);
      return;
    }
  }
#endif
  do {
    uint64_t ym = gc_mag64(Y);
    int64_t lm = (int64_t)(ym - ((ym * dl + 1073741823u) >> 30));
    int32_t v = *x++, m;
    Y = (int64_t)(v - px) * 65536 + (Y < 0 ? -lm : lm);
    px = v;
    if (Y > (int64_t)262143 * 65536) {
      Y = (int64_t)262143 * 65536;
      (*sat)++;
    } else if (Y < (int64_t)-262144 * 65536) {
      Y = (int64_t)-262144 * 65536;
      (*sat)++;
    }
    v = (int32_t)((Y + 32768 + (Y >> 63)) >> 16);
    m = (int32_t)gc_Gw((uint32_t)(v < 0 ? -v : v), gc_g32(*lev));
    lev += st;
    *out++ = (int16_t)ceiling(v < 0 ? -m : m, clips);
  } while (--n);
  c->dc_x = px;
  c->dc_y = Y;
}

/* Drive: y=R(x*(65535+4d)*32768, 65535*32768+4d|x|); d=0 returns x.
 * R(n,D) = sign(x)*floor((|n|+floor(D/2))/D) with |n| < 2^52, D in
 * [2^31-2^15, 2^37) and |y| <= 5|x| < 2^21: the exact Newton-estimate divide
 * (gc_udiv_nr), no divide instruction. */
static int32_t drive(int32_t x, uint32_t b) {
  uint32_t ax = x < 0 ? (uint32_t)0 - (uint32_t)x : (uint32_t)x, q;
  uint64_t dd = 65535ULL * 32768u + 4ULL * b * ax;
  if (b == 0u || x == 0) {
    return x;
  }
  q = gc_udiv_nr((uint64_t)ax * ((65535u + 4u * b) * 32768ULL) + (dd >> 1), dd);
  return x < 0 ? -(int32_t)q : (int32_t)q;
}

/* The four sums of a segment: dry, echo, space, chorus. Bit i of `on`: sum
 * i holds samples; one that is off is all zero and not even cleared: what
 * comes first is written, not added. */
typedef struct {
  int32_t b[4][GC_SEG];
  unsigned on;
} gc_sums;
/* Sum i takes m of n samples: 1 when they are to be written (the rest is
 * cleared here), 0 when they are added. */
static int sum_put(gc_sums *s, unsigned i, unsigned m, unsigned n) {
  if (s->on & (1u << i)) {
    return 0;
  }
  s->on |= 1u << i;
  for (; m < n; m++) {
    s->b[i][m] = 0;
  }
  return 1;
}

/* One voice into the sums of its track. */
static void mix_voice(gc_voice *v, const gc_ctl *q, gc_sums *s, unsigned n, uint32_t *sat) {
  int32_t y[GC_SEG];
  unsigned xf = v->h.flags & GC_VF_XFADE, drums = v->h.engine == GC_DRUMS, m, i;
  switch (v->h.engine) {
  case GC_DRUMS:
    m = gc_drums_block(v, q, y, n, sat);
    break;
  case GC_FM:
    m = gc_fm_block(v, q, y, n, sat);
    break;
  case GC_GNOME:
    m = gc_gnome_block(v, q, y, n, sat);
    break;
  case GC_SAMPLE:
    m = gc_sample_block(v, q, y, n, sat);
    break;
  default:
    m = gc_va_block(v, q, y, n, sat);
    break;
  }
  if (xf) {
    /* Steal transition: R(old*(31-k)+new*(k+1),32), k=0..31 (S15 terms),
     * not applied to the frame on which a voice ends. */
    unsigned e = v->h.flags ? m : m - 1u;
    for (i = 0; i < e && v->h.xf_k < 32u; i++) {
      int32_t k = v->h.xf_k++;
      y[i] = gc_Rp2s(v->h.xf_old * (31 - k) + y[i] * (k + 1), 5u);
    }
    if (v->h.xf_k >= 32u) {
      v->h.flags &= (uint8_t)~GC_VF_XFADE;
    }
  }
  v->h.prev_sample = (int16_t)y[m - 1u];
  GC_FAR(mix_add)(s->b[0], y, m, sum_put(s, 0, m, n));
  for (i = 0; i < 3u; i++) {
    const uint16_t *e = q->c[3u + i];
    uint16_t es[GC_SEG];
    unsigned j;
    if (drums) { /* the pad's own send scales the track's */
      for (j = 0; j < (q->st ? m : 1u); j++) {
        es[j] = gc_drums_send(v, i, e[j]);
      }
      e = es;
    }
    if (q->st || *e != 0u) { /* else G(y,0) = 0 */
      GC_FAR(mix_send)(s->b[1u + i], y, e, q->st, m, sum_put(s, 1u + i, m, n));
    }
  }
}

void gc_mix_block(gc_core *c, int16_t *out, unsigned n, uint32_t *sat, uint32_t *clips) {
  /* Track sums: at most eight S15 voices, so every sum is below 2^19 and
   * every R(.,4) below is a 32-bit operation. */
  gc_sums bus, trk;
  uint16_t r[GC_TR_RAMPS][GC_SEG];
  gc_mctl mc;
  int32_t *x;
  unsigned i, t, k, busy = c->ramp_busy, still = 0;
  uint32_t any = 0;
  bus.on = 0;

  for (t = 0; t < GC_TRACKS; t++) {
    const uint16_t *g = &c->tramp[t][GC_TR_GAIN].cur;
    gc_sums *dst = &trk;
    gc_ctl q;
    for (i = 0; i < 6u; i++) {
      q.c[i] = &c->tctl[t][i];
    }
    q.st = 0;
    if (busy & (1u << t)) { /* exact: idle ramps (k == 64) never change, so
                             * only the tracks flagged as moving step */
      unsigned mv = 0;
      for (i = 0; i < GC_TR_RAMPS; i++) {
        mv |= run_ramp(&c->tramp[t][i], r[i], n);
      }
      for (i = 0; i < 6u; i++) {
        c->tctl[t][i] = c->tramp[t][GC_TR_LEVEL + i].cur;
        q.c[i] = r[GC_TR_LEVEL + i];
      }
      g = r[GC_TR_GAIN];
      q.st = 1;
      still |= mv << t;
    }
    trk.on = 0;
    if (!q.st && *g == 65535u) {
      dst = &bus; /* G(x,65535) = x: straight to the buses */
    }
    for (i = 0; i < GC_VOICES; i++) {
      gc_voice *v = &c->voice[i];
      if (!(v->h.flags & GC_VF_ACTIVE) || v->h.track != t) {
        continue;
      }
      if (v->h.flags & GC_VF_ATTACHED) {
        mix_voice(v, &q, dst, n, sat);
      } else { /* frozen snapshot */
        gc_ctl d;
        d.c[0] = &v->p[0];
        for (k = 1; k < 6u; k++) {
          d.c[k] = &v->p[4u + k];
        }
        d.st = 0;
        mix_voice(v, &d, dst, n, sat);
      }
    }
    for (i = 0; i < 4u; i++) {
      if (trk.on & (1u << i)) {
        GC_FAR(mix_gain)(bus.b[i], trk.b[i], g, q.st, n, sum_put(&bus, i, n, n));
      }
    }
  }

  for (i = 0; i < GC_MR_RAMPS; i++) {
    mc.m[i] = &c->mramp[i].cur;
  }
  mc.st = 0;
  if (busy & GC_RAMPS_MASTER) {
    unsigned mv = 0;
    for (i = 0; i < GC_MR_RAMPS; i++) {
      mv |= run_ramp(&c->mramp[i], r[i], n);
      mc.m[i] = r[i];
    }
    mc.st = 1;
    still |= mv << 4;
  }
  c->ramp_busy = (uint8_t)still;

  for (i = 1; i < 4u; i++) {
    if (bus.on & (1u << i)) {
      GC_FAR(mix_bus)(bus.b[i], n);
    }
  }
  x = trk.b[0];
  if (gc_fx_block(c, bus.on & 2u ? bus.b[1] : 0, bus.on & 4u ? bus.b[2] : 0,
                  bus.on & 8u ? bus.b[3] : 0, x, n, &mc) ||
      (bus.on & 1u)) {
    (void)sum_put(&bus, 0, 0, n);
    any = GC_FAR(mix_wet)(trk.b[2], bus.b[0], x, mc.m[GC_MR_WET], mc.st, n, sat);
    x = trk.b[2];
  } /* else x is all zero */

  /* Master low-pass: 8000 Hz is an exact bypass that zeros histories.
   * Coefficients are cached on the integer cutoff/resonance steps. */
  if (c->mstep[GC_MS_CUTOFF] >= 8000u) {
    c->msvf[0] = 0;
    c->msvf[1] = 0;
  } else {
    if (c->mstep[GC_MS_CUTOFF] != c->mkc || c->mstep[GC_MS_RES] != c->mkr) {
      c->mkc = c->mstep[GC_MS_CUTOFF];
      c->mkr = c->mstep[GC_MS_RES];
      c->mF = gc_svf_f(c->mkc);
      c->mQ = gc_svf_q(c->mkr);
    }
    gc_svf_block(c->msvf, x, trk.b[1], c->mF, c->mQ, n, 0, sat);
    x = trk.b[1];
    any = 1u;
  }
  if (mc.st || *mc.m[GC_MR_DRIVE] != 0u) {
    for (k = 0; k < n; k++) {
      x[k] = drive(x[k], mc.m[GC_MR_DRIVE][k * mc.st]);
    }
  }
  if (any == 0u && c->dc_x == 0 && c->dc_y == 0) { /* silence stays silence */
    for (k = 0; k < n; k++) {
      out[k] = 0;
    }
    return;
  }
  GC_FAR(mix_master)(c, x, out, mc.m[GC_MR_LEVEL], mc.st, n, sat, clips);
}

#ifdef GC_HOST_TEST
int16_t gc_mix_frame(gc_core *c, uint32_t *sat, uint32_t *clips) {
  int16_t y = 0;
  gc_mix_block(c, &y, 1u, sat, clips);
  return y;
}
#endif

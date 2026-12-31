/* Shared primitives: sine lookup, cents-to-ratio X(), ms conversion,
 * CRC32C, linear ADSR stepper. SPEC/02-fixed-point.md. */
#include "gc_internal.h"
#include "tables.h"

/* Quarter-sine lookup (SPEC/02 "Sine lookup"); body in gc_internal.h. */
int32_t gc_sin32(uint32_t p) { return gc_sin32i(p); }

/* X(K,c) (SPEC/02): clamp cents to +-4800, split into octave q and remainder,
 * interpolate the exp2 table in 1/1200 steps, then one final rounding of
 * K*e by 2^(30-q). K < 2^32 and e <= 2^31 keep the product below 2^63. */
/* The K-independent part of X: e=L(E2[idx],E2[idx+1],u,1200) and the shift
 * s=30-q of the clamped cents (callers with one cents value and several K
 * evaluate it once via gc_X_e). */
static inline uint32_t x_e(int32_t c, unsigned *shift) {
  uint32_t cc, q4, r, rr, idx, u, e0, e;
  if (c < -4800) {
    c = -4800;
  } else if (c > 4800) {
    c = 4800;
  }
  /* q=floor(c/1200) via cc=c+4800 in 0..9600; idx=floor(r*256/1200).
   * floor(x/1200)=(x*3579140)>>32 exactly for x < 2^32/704 (both cases). */
  cc = (uint32_t)(c + 4800);
  q4 = (uint32_t)(((uint64_t)cc * 3579140u) >> 32); /* q + 4 */
  r = cc - 1200u * q4;
  rr = r * 256u;
  idx = (uint32_t)(((uint64_t)rr * 3579140u) >> 32);
  u = rr - idx * 1200u;
  e0 = gc_exp2[idx];
  {
    /* floor(y/1200), y=(e1-e0)*u+600 < 2^33: 2^32 = 1200*3579139+496 folds
     * the high bit (y = hi*2^32+lo), then t=lo2*3579139>>32 is the quotient
     * or one less (gc_fdivk, inline and without the general loop). */
    uint64_t y = (uint64_t)(gc_exp2[idx + 1u] - e0) * u + 600u;
    uint32_t hi = (uint32_t)(y >> 32), q = hi * 3579139u;
    uint64_t y2 = (uint64_t)hi * 496u + (uint32_t)y;
    uint32_t lo, t;
    if (y2 >> 32) { /* at most once more: y2 < 2^32 + 496 */
      q += 3579139u;
      y2 = 496u + (uint32_t)y2;
    }
    lo = (uint32_t)y2;
    t = (uint32_t)(((uint64_t)lo * 3579139u) >> 32);
    lo -= t * 1200u;
    e = e0 + q + t + (lo >= 1200u ? 1u : 0u);
  }
  *shift = 34u - q4; /* 30 - q */
  return e;
}

uint32_t gc_X_e(int32_t c, unsigned *shift) { return x_e(c, shift); }

uint64_t gc_X(uint32_t k, int32_t c) {
  unsigned s;
  uint32_t e = x_e(c, &s);
  /* one final rounding of K*e by 2^(30-q): R of a nonnegative product */
  return ((uint64_t)k * (uint64_t)e + ((uint64_t)1 << (s - 1u))) >> s;
}

/* Restoring division, quotient below 2^bits (1 <= bits <= 32, d << (bits-1)
 * fits 64 bits for every caller): the divisor shifts right one place per
 * step instead of being re-shifted left (same quotient, fewer operations). */
int64_t gc_Rv(int64_t n, uint64_t d, unsigned bits) {
  uint64_t x = gc_mag64(n) + (d >> 1), dd = d << (bits - 1u);
  uint32_t q = 0;
  while (bits-- > 0u) {
    q <<= 1;
    if (x >= dd) {
      x -= dd;
      q |= 1u;
    }
    dd >>= 1;
  }
  return n < 0 ? -(int64_t)q : (int64_t)q;
}

/* floor(n/d) for 2^30 <= d < 2^38, n < 2^53 and quotient < 2^32, without a
 * division: d is normalized to dt in [2^31,2^32) (n shifted alike), 1/dt is
 * estimated in Q30 by Newton-Raphson from the linear seed 48/17-32/17*d'
 * (three steps, relative error far below 2^-28), the quotient estimated from
 * the high product, and then corrected exactly against the remainder
 * n-q*d. The result is exact for any estimate; the estimate only bounds the
 * correction loop (a few steps). Exhaustive-boundary test prim_udiv_nr. */
uint32_t gc_udiv_nr(uint64_t n, uint64_t d) {
  uint64_t nn = n, dd = d;
  uint32_t dt, x, q;
  int64_t rem;
  int it;
  if (dd < 2147483648u) { /* 2^30 <= d < 2^31: scale both up by 2 */
    dd <<= 1;
    nn <<= 1;
  }
  while (dd >> 32) { /* at most 6 halvings; truncation only perturbs q */
    dd >>= 1;
    nn >>= 1;
  }
  dt = (uint32_t)dd;
  x = 3031741621u - (uint32_t)(((uint64_t)dt * 2021161081u) >> 32);
  for (it = 0; it < 3; it++) {
    uint32_t t = (uint32_t)(((uint64_t)dt * x) >> 32); /* d'*x, Q30 */
    x = (uint32_t)(((uint64_t)x * (2147483648u - t)) >> 30);
  }
  {
    uint64_t hi = (nn >> 32) * x + (((nn & 0xffffffffu) * x) >> 32);
    q = (uint32_t)(hi >> 30);
  }
  rem = (int64_t)n - (int64_t)((uint64_t)q * d);
  while (rem < 0) {
    q--;
    rem += (int64_t)d;
  }
  while (rem >= (int64_t)d) {
    q++;
    rem -= (int64_t)d;
  }
  return q;
}

void gc_recip_init(gc_recip *k, uint32_t d) {
  uint64_t r = 0, m = d > 1u ? gc_udivmod64(4294967296ULL, d, &r) : 0u;
  k->d = d;
  k->m = (uint32_t)m;
  k->r = (uint32_t)r;
}

/* m=floor(2^32/d), r=2^32 mod d for 2^16 < d < 2^19 (m < 2^16): 16-step
 * 32-bit restoring division of 2^32-1, then the +1 (CORE-PERF; exhaustive
 * test prim_recip19). */
void gc_recip19(uint32_t d, uint32_t *m, uint32_t *r) {
  uint32_t rem = 0xffffffffu, q = 0;
  int b;
  for (b = 15; b >= 0; b--) {
    if (d <= (0xffffffffu >> b) && rem >= (d << b)) {
      rem -= d << b;
      q |= 1u << b;
    }
  }
  if (rem + 1u == d) {
    q++;
    rem = 0;
  } else {
    rem++;
  }
  *m = q;
  *r = rem;
}

uint64_t gc_fdiv_recip(uint64_t y, const gc_recip *k) {
  return k->d > 1u ? gc_fdivk(y, k->d, k->m, k->r) : y;
}

/* N = max(1, R(ms*44100, 1000)). */
uint32_t gc_ms_frames(uint32_t ms) {
  uint32_t n = (ms * 44100u + 500u) / 1000u;
  return n ? n : 1u;
}

/* floor(n/d) and n mod d for any d >= 1 without a 64-bit divide helper
 * (__udivdi3 / __aeabi_uldivmod are absent on the firmware toolchain):
 * align the divisor under the dividend, then restoring shift-and-subtract.
 * Exact for all 64-bit inputs; used only at event/init rate. */
/* (hi:lo)/d for hi < d, two 16-bit digits of the 32-bit divide (Knuth D). */
static uint32_t udiv6432(uint32_t hi, uint32_t lo, uint32_t d, uint32_t *rem) {
  uint32_t s = gc_clz(d), dh, dl, q, w = 0, r, t;
  unsigned k;
  if (s) {
    d <<= s;
    hi = hi << s | lo >> (32u - s);
    lo <<= s;
  }
  dh = d >> 16;
  dl = d & 0xffffu;
  for (k = 0; k < 2u; k++) {
    uint32_t next = k ? lo & 0xffffu : lo >> 16;
    q = hi / dh;
    r = hi - q * dh;
    while (q > 0xffffu || q * dl > (r << 16 | next)) { /* at most twice */
      q--;
      r += dh;
      if (r > 0xffffu) {
        break;
      }
    }
    t = hi << 16 | next;
    hi = t - q * d; /* below d: the true difference fits */
    w = w << 16 | q;
  }
  *rem = hi >> s;
  return w;
}

uint64_t gc_udivmod64(uint64_t n, uint64_t d, uint64_t *rem) {
  uint64_t q = 0, bit = 1;
  if (d > n) {
    *rem = n;
    return 0;
  }
  if (!(d >> 32)) { /* every divisor on the note path */
    uint32_t e = (uint32_t)d, hi = (uint32_t)(n >> 32), lo = (uint32_t)n, r;
    uint32_t qh = hi / e, ql;
    hi -= qh * e;
    if (hi) {
      ql = udiv6432(hi, lo, e, &r);
    } else {
      ql = lo / e;
      r = lo - ql * e;
    }
    *rem = r;
    return (uint64_t)qh << 32 | ql;
  }
  while (!(d & 0x8000000000000000ULL) && (d << 1) <= n) {
    d <<= 1;
    bit <<= 1;
  }
  while (bit) {
    if (n >= d) {
      n -= d;
      q |= bit;
    }
    d >>= 1;
    bit >>= 1;
  }
  *rem = n;
  return q;
}

int64_t gc_R(int64_t n, uint64_t d) {
  uint64_t m = gc_mag64(n), r;
  uint64_t q = gc_udivmod64(m, d, &r);
  q += (r >= d - (d >> 1)) ? 1u : 0u; /* remainder vs ceil(d/2) */
  if (n < 0 && q == (UINT64_C(1) << 63)) return INT64_MIN;
  return n < 0 ? -(int64_t)q : (int64_t)q;
}

/* R(hz*2^32,176400) = 24347*hz + R(156496*hz,176400) (2^32 = 176400*24347
 * + 156496); for hz <= 11000 (every caller clamps) y=156496*hz+88200 < 2^31
 * and floor(y/176400) is the 32-bit reciprocal estimate plus one compare. */
int32_t gc_svf_f(uint32_t hz) {
  uint32_t ph;
  int32_t s;
  if (hz <= 11000u) {
    uint32_t y = 156496u * hz + 88200u;
    uint32_t t = (uint32_t)(((uint64_t)y * 24347u) >> 32);
    t += (y - t * 176400u >= 176400u) ? 1u : 0u;
    ph = 24347u * hz + t;
  } else {
    ph = (uint32_t)GC_RK((int64_t)hz * 4294967296LL, 176400u);
  }
  s = gc_sin32i(ph);
  return (int32_t)(2 * gc_qsin30(s));
}

/* R(res*3*2^30, 131070) = floor((t+32767)/65535) with t = res*3*2^29 (the
 * denominator 2*65535, 65535 odd), i.e. the G form |G(3*2^29, res)|
 * (exhaustive test prim_svf_q). */
int32_t gc_svf_q(uint32_t res) {
  int64_t q = 2147483648LL - (int64_t)gc_Gm(1610612736u, res);
  return (int32_t)(q > 2147483647LL ? 2147483647LL : q);
}

int32_t gc_svf_run(int32_t *st, int32_t x, int32_t f, int32_t q, uint32_t *sat) {
  return gc_svf_runi(st, x, f, q, sat);
}

/* CRC32C, reflected polynomial 0x82F63B78, init/final 0xffffffff, a nibble
 * a step. With skip_crc_field the record bytes 12..15 count as zero. */
uint32_t gc_crc32c(const uint8_t *p, uint32_t n, int skip_crc_field) {
  static const uint32_t tab[16] = {
      0x00000000u, 0x105ec76fu, 0x20bd8edeu, 0x30e349b1u, 0x417b1dbcu, 0x5125dad3u,
      0x61c69362u, 0x7198540du, 0x82f63b78u, 0x92a8fc17u, 0xa24bb5a6u, 0xb21572c9u,
      0xc38d26c4u, 0xd3d3e1abu, 0xe330a81au, 0xf36e6f75u};
  uint32_t crc = 0xffffffffu;
  uint32_t i;
  for (i = 0; i < n; i++) {
    crc ^= (skip_crc_field && i >= 12u && i < 16u) ? 0u : p[i];
    crc = (crc >> 4) ^ tab[crc & 15u];
    crc = (crc >> 4) ^ tab[crc & 15u];
  }
  return crc ^ 0xffffffffu;
}

#if defined(__GNUC__) || defined(__clang__)
typedef uint32_t __attribute__((__may_alias__)) gc_word;
#else
typedef uint8_t gc_word; /* bytes only */
#endif
void gc_zero(void *p, uint32_t n) {
  uint8_t *d = (uint8_t *)p;
  if (((uintptr_t)d & 3u) == 0u) { /* words, eight at a time */
    gc_word *w = (gc_word *)p;
    for (; n >= 8u * sizeof(*w); n -= 8u * (uint32_t)sizeof(*w)) {
      w[0] = w[1] = w[2] = w[3] = 0;
      w[4] = w[5] = w[6] = w[7] = 0;
      w += 8;
    }
    d = (uint8_t *)w;
  }
  while (n--) {
    *d++ = 0;
  }
}

void gc_copy(void *dst, const void *src, uint32_t n) {
  uint8_t *d = (uint8_t *)dst;
  const uint8_t *s = (const uint8_t *)src;
  if ((((uintptr_t)d | (uintptr_t)s) & 3u) == 0u) {
    gc_word *w = (gc_word *)dst;
    const gc_word *v = (const gc_word *)src;
    for (; n >= 4u * sizeof(*w); n -= 4u * (uint32_t)sizeof(*w)) {
      w[0] = v[0];
      w[1] = v[1];
      w[2] = v[2];
      w[3] = v[3];
      w += 4;
      v += 4;
    }
    d = (uint8_t *)w;
    s = (const uint8_t *)v;
  }
  while (n--) {
    *d++ = *s++;
  }
}

/* Envelope segment from the current level to `to` over `frames` samples:
 * sample k outputs L(A,B,k,N) through h/r/q accumulation (SPEC/02 B18). */
void gc_env_segment(gc_env *e, uint16_t to, uint32_t frames, uint8_t stage) {
  uint16_t from = gc_env_level(e);
  uint32_t a = to >= from ? (uint32_t)(to - from) : (uint32_t)(from - to);
  e->neg = (uint8_t)(to < from);
  e->cur = from;
  e->n = frames;
  e->q = (uint16_t)(a / frames);
  e->r = a - (uint32_t)e->q * frames;
  e->h = frames / 2u;
  e->k = 0;
  e->stage = stage;
}

/* Enter the stage that follows a completed attack (decay, latching P2/P3 on
 * its own first sample) or decay (sustain). Inline gc_env_step calls this
 * only on the sample after a stage ends. */
void gc_env_next(gc_env *e, const uint16_t *p) {
  if (e->stage == GC_ENV_ATTACK) {
    gc_env_segment(e, p[3], gc_ms_frames(p[2]), GC_ENV_DECAY);
  } else if (e->stage == GC_ENV_DECAY) {
    e->stage = GC_ENV_SUSTAIN;
  }
}

/* ------------------------------------------------------------------------
 * Block loops shared by the engines (gc_internal.h). Results equal the
 * one-frame recurrences above, frame by frame. */

/* One moving stretch of the envelope: the B18 stepper with the direction
 * folded into the two increments. */
GC_HOT static void env_steps(gc_env *e, uint16_t *o, unsigned n) {
  uint32_t h = e->h, r = e->r, len = e->n;
  int32_t cur = e->cur, d1 = e->neg ? -1 : 1, dq = e->neg ? -(int32_t)e->q : (int32_t)e->q;
  do {
    h += r;
    cur += dq;
    if (h >= len) {
      h -= len;
      cur += d1;
    }
    *o++ = (uint16_t)cur;
  } while (--n);
  e->h = h;
  e->cur = (uint16_t)cur;
}

unsigned gc_env_run(gc_env *e, const uint16_t *p, uint16_t *o, unsigned n) {
  unsigned left = n;
  while (left) {
    unsigned m;
    if (e->k == e->n && (e->stage == GC_ENV_ATTACK || e->stage == GC_ENV_DECAY)) {
      gc_env_next(e, p); /* the previous sample ended a stage */
    }
    if (!gc_env_moving(e->stage)) {
      uint16_t cur = e->cur;
      if (e->stage == GC_ENV_IDLE) {
        *o = cur;
        return n - left + 1u;
      }
      do {
        *o++ = cur;
      } while (--left);
      return n;
    }
    m = e->n - e->k < left ? e->n - e->k : left;
    GC_FAR(env_steps)(e, o, m);
    e->k += m;
    o += m;
    left -= m;
    if (e->stage == GC_ENV_RELEASE && e->k == e->n) {
      e->stage = GC_ENV_IDLE; /* complete: the slot frees after this sample */
      return n - left;
    }
  }
  return n;
}

#if defined(__PI32V2__) && !defined(GC_C_ONLY)
#include "prims_pi32.h"
#define GC_PRIMS_ASM(x) x
#else
#define GC_PRIMS_ASM(x)
#endif

/* The shared SVF without its S18 clamps; returns nonzero when any of them
 * (or the clamp of 3*low) would have acted, st then being useless. */
GC_INLINE uint32_t svf_fast(int32_t *st, const int32_t *x, int32_t *y, int32_t f, int32_t q,
                            unsigned n, int tr3) {
  const uint32_t off = 262144u;
  int32_t low = st[0], band = st[1], high;
  uint32_t bad = 0;
  do {
    int32_t s = gc_shl(band, 2u);
    low = (int32_t)((uint32_t)low + (uint32_t)gc_mulr(s, f));
    high = (int32_t)((uint32_t)*x - (uint32_t)low - (uint32_t)gc_mulr(s, q));
    bad |= ((uint32_t)low + off) | ((uint32_t)high + off);
    band = (int32_t)((uint32_t)band + (uint32_t)gc_mulr(gc_shl(high, 2u), f));
    bad |= (uint32_t)band + off;
    s = gc_shl(band, 2u);
    low = (int32_t)((uint32_t)low + (uint32_t)gc_mulr(s, f));
    high = (int32_t)((uint32_t)*x++ - (uint32_t)low - (uint32_t)gc_mulr(s, q));
    bad |= ((uint32_t)low + off) | ((uint32_t)high + off);
    band = (int32_t)((uint32_t)band + (uint32_t)gc_mulr(gc_shl(high, 2u), f));
    bad |= (uint32_t)band + off;
    if (tr3) {
      s = (int32_t)(3u * (uint32_t)low);
      bad |= (uint32_t)s + off;
      *y++ = s;
    } else {
      *y++ = low;
    }
  } while (--n);
  st[0] = low;
  st[1] = band;
  return bad >> 19;
}
GC_HOT static uint32_t svf_fast1(int32_t *st, const int32_t *x, int32_t *y, int32_t f, int32_t q,
                                 unsigned n) {
  return svf_fast(st, x, y, f, q, n, 0);
}
GC_HOT static uint32_t svf_fast3(int32_t *st, const int32_t *x, int32_t *y, int32_t f, int32_t q,
                                 unsigned n) {
  GC_PRIMS_ASM(return pra_svf3(st, x, y, f, q, n);)
  return svf_fast(st, x, y, f, q, n, 1);
}

/* tr3 (VA): |x| <= 2^15. f = gc_svf_f(.) and q = gc_svf_q(.) are never negative (gc_mulr). */
void gc_svf_block(int32_t *st, const int32_t *x, int32_t *y, int32_t f, int32_t q, unsigned n,
                  int tr3, uint32_t *sat) {
  int32_t s0 = st[0], s1 = st[1];
  if ((tr3 ? GC_FAR(svf_fast3) : GC_FAR(svf_fast1))(st, x, y, f, q, n)) {
    st[0] = s0; /* a clamp acts in this stretch: the exact, counting form */
    st[1] = s1;
    do {
      int32_t v = gc_svf_run(st, *x++, f, q, sat);
      *y++ = tr3 ? gc_S18i(3 * v, sat) : v;
    } while (--n);
  }
}

GC_HOT static void amp_loop(int32_t *y, const uint16_t *env, uint32_t vel, const uint16_t *lev,
                            unsigned st, unsigned n) {
  GC_PRIMS_ASM(if (!st) {
    pra_amp(y, env, vel, *lev, n);
    return;
  })
  vel = gc_g32(vel);
  do {
    int32_t v = *y;
    uint32_t m = gc_Gw(gc_Gw((uint32_t)(v < 0 ? -v : v), gc_g32(*env++)), vel);
    int32_t r = (int32_t)gc_Gw(m, gc_g32(*lev));
    lev += st;
    r = v < 0 ? -r : r;
    r = r > 32767 ? 32767 : r;
    *y++ = r < -32768 ? -32768 : r;
  } while (--n);
}
void gc_amp_block(int32_t *y, const uint16_t *env, uint32_t vel, const uint16_t *lev, unsigned st,
                  unsigned n) {
  GC_FAR(amp_loop)(y, env, vel, lev, st, n);
}

/* Table read (SPEC/02): i = floor(p*N/2^32), u = (p*N) mod 2^32, output
 * L(T[i],T[(i+1) mod N],u,2^32); u = f*2^bits with f the low 32-bits bits. */
GC_HOT static void tab_loop(int32_t *o, const int16_t *t, unsigned bits, uint32_t p, uint32_t inc,
                            unsigned n) {
  GC_PRIMS_ASM(pra_tab(o, t, bits, p, inc, n); return;)
  unsigned sh = 32u - bits;
  uint32_t one = 1u << sh;
  do {
    int32_t a = t[p >> sh];
    int32_t d = t[(p + one) >> sh] - a;
    *o++ = a + gc_mulr(gc_shl(d, bits), (int32_t)(p & (one - 1u)));
    p += inc;
  } while (--n);
}
void gc_tab_block(int32_t *o, const int16_t *t, unsigned bits, uint32_t p, uint32_t inc,
                  unsigned n) {
  GC_FAR(tab_loop)(o, t, bits, p, inc, n);
}

GC_HOT static void sin_loop(int32_t *o, uint32_t p, uint32_t inc, unsigned n) {
  do {
    *o++ = gc_sin32i(p);
    p += inc;
  } while (--n);
}
void gc_sin_block(int32_t *o, uint32_t p, uint32_t inc, unsigned n) {
  GC_FAR(sin_loop)(o, p, inc, n);
}

GC_HOT static uint32_t noise_loop(int32_t *o, uint32_t v, unsigned n) {
  GC_PRIMS_ASM(return pra_noise(o, v, n);)
  if (o) {
    do {
      *o++ = gc_noise(&v);
    } while (--n);
  } else {
    do {
      (void)gc_noise(&v);
    } while (--n);
  }
  return v;
}
void gc_noise_block(int32_t *o, uint32_t *rng, unsigned n) {
  *rng = GC_FAR(noise_loop)(o, *rng, n);
}

GC_HOT static void addg_loop(int32_t *a, const int32_t *b, uint32_t g, unsigned n) {
  GC_PRIMS_ASM(mxa_send(a, b, g, n, 0); return;)
  do {
    *a++ += gc_G15(*b++, g);
  } while (--n);
}
void gc_addg_block(int32_t *a, const int32_t *b, uint32_t g, unsigned n) {
  GC_FAR(addg_loop)(a, b, g, n);
}

GC_HOT static void blend_loop(int32_t *a, const int32_t *b, uint32_t g, unsigned n) {
  GC_PRIMS_ASM(pra_blend(a, b, g, n); return;)
  g = gc_g32(g);
  do {
    int32_t d = *b++ - *a;
    int32_t m = (int32_t)(((uint64_t)(uint32_t)(d < 0 ? -d : d) * g + 0x80008000u) >> 32);
    *a++ += d < 0 ? -m : m;
  } while (--n);
}
void gc_blend_block(int32_t *a, const int32_t *b, uint32_t g, unsigned n) {
  GC_FAR(blend_loop)(a, b, g, n);
}

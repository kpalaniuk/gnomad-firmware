/* The engines' shared inner loops for the FM-1's processor (JieLi pi32v2),
 * bit for bit the C loops of prims.c, va.c and gnome_voice.c
 * (tests/pi32/prims_rig.c, on the device). n >= 1 everywhere. */
#ifndef GC_PRIMS_PI32_H
#define GC_PRIMS_PI32_H
#include "mix_pi32.h"

#define PRA_R(t, n, r) register t n __asm__(r)

/* The shared SVF, output 3*low, |x| <= 2^15. Works while |low|, |band| <
 * 2^16 (then |high| < 2^15 + 2^16 + 2*2^16 and 3*low are inside S18, so none
 * of the clamps can act: q < 2^31); returns nonzero otherwise, st unchanged.
 * low += mulr(s,f) is one multiply-add over a low word of 2^31, x-low-
 * mulr(s,q) one multiply-subtract over 2^31-1: gc_mulr but for negative
 * exact halves, which need an f with 11 or a q with 13 trailing zeros (s = 4
 * times a value below 2^18 and 2^16): refused, too. */
#define PRA_SVF_HALF                                                         \
  "r4 = r11 << 2\nr8 = 0x80000000\nr9_r8 += r4 * r2 (s)\nr13 = r5 - r9\n"    \
  "r12 = %7\nr13_r12 -= r4 * r3 (s)\nr10 = 0x80000000\nr4 = r13 << 2\n"      \
  "r11_r10 += r4 * r2 (s)\nr6 = r9 + 0x10000\nr7 |= r6\nr6 = r11 + 0x10000\nr7 |= r6\n"
#define PRA_SVF "r5 = [%0++=4]\n" PRA_SVF_HALF PRA_SVF_HALF "r4 = r9 * 3\n[%1++=4] = r4\n"
#define PRA_SVF_RUN(ticks)                                                   \
  __asm__ volatile(ticks                                                     \
                   : "+r"(i), "+r"(o), "+r"(bad), "+r"(low), "+r"(band)      \
                   : "r"(ff), "r"(qq), "r"(c)                                \
                   : "memory", "r4", "r5", "r6", "r8", "r10", "r12", "r13");
GC_INLINE uint32_t pra_svf3(int32_t *st, const int32_t *x, int32_t *y, int32_t f, int32_t q,
                            unsigned n) {
  PRA_R(const int32_t *, i, "r0") = x;
  PRA_R(int32_t *, o, "r1") = y;
  PRA_R(int32_t, ff, "r2") = f;
  PRA_R(int32_t, qq, "r3") = q;
  PRA_R(uint32_t, bad, "r7") = ((uint32_t)st[0] + 65536u) | ((uint32_t)st[1] + 65536u) |
                               ((uint32_t)!((uint32_t)f << 21) | (uint32_t)!((uint32_t)q << 19)) << 17;
  PRA_R(int32_t, low, "r9") = st[0];
  PRA_R(int32_t, band, "r11") = st[1];
  PRA_R(uint32_t, c, "r14") = 0x7fffffffu;
  if (n & 1u) {
    PRA_SVF_RUN(PRA_SVF)
  }
  for (n >>= 1; n; n--) {
    PRA_SVF_RUN(PRA_SVF PRA_SVF)
  }
  if (bad >> 17) {
    return 1u;
  }
  st[0] = low;
  st[1] = band;
  return 0;
}

/* S15(G(G(G(y,env),vel),lev)): magnitudes, gc_Gw as the high word plus the
 * carry of low + (high + 2^31-1), the sign back at the end. a is lost. */
#define PRA_GW(hi, lo, a, g)                                                 \
  hi "_" lo " = " a " * " g " (u)\n" a " = " hi " + r9\n"                    \
  lo " += " a "\n" hi " = " hi " + r10 + c\n"
#define PRA_AMP                                                              \
  "r4 = [%0+0]\nr5 = h[%1++=2] (u)\nr8 = r4 >>> 31\nr4 = abs(r4)\nr5 = r5 * 0x10001\n"   \
  PRA_GW("r7", "r6", "r4", "r5") PRA_GW("r5", "r4", "r7", "r2") PRA_GW("r7", "r6", "r5", "r3") \
  "r7 = r7 ^ r8\nr7 = r7 - r8\nr7 = sat16(r7) (s)\n[%0++=4] = r7\n"
#define PRA_AMP_RUN(ticks)                                                   \
  __asm__ volatile(ticks                                                     \
                   : "+r"(o), "+r"(e)                                        \
                   : "r"(vg), "r"(lg), "r"(z), "r"(n), "r"(c)                \
                   : "memory", "r4", "r5", "r6", "r7", "r8");
GC_INLINE void pra_amp(int32_t *y, const uint16_t *env, uint32_t vel, uint32_t lev, unsigned n) {
  PRA_R(int32_t *, o, "r0") = y;
  PRA_R(const uint16_t *, e, "r1") = env;
  PRA_R(uint32_t, vg, "r2") = gc_g32(vel);
  PRA_R(uint32_t, lg, "r3") = gc_g32(lev);
  PRA_R(uint32_t, z, "r10") = 0;
  PRA_R(uint32_t, c, "r9") = 0x7fffffffu;
  for (; n >= 4u; n -= 4u) {
    PRA_AMP_RUN(PRA_AMP PRA_AMP PRA_AMP PRA_AMP)
  }
  for (; n; n--) {
    PRA_AMP_RUN(PRA_AMP)
  }
}

/* Table read of 2^bits words: a + mulr((b-a)<<bits, p's fraction). r8 holds
 * 2^31: the low word is 2^31 - (b < a), as in gc_mulr. */
#define PRA_TAB(ib, fb, sh)                                                  \
  "r4 = uextra(%1, p:" fb ", l:" ib ")\nr5 = %1 + %4\nr7 = h[%3+r4<<1] (s)\n" \
  "r5 = uextra(r5, p:" fb ", l:" ib ")\nr5 = h[%3+r5<<1] (s)\n" \
  "r4 = uextra(%1, p:0, l:" fb ")\n%1 += %5\nr5 -= r7\nr6 = r5 >>> 31\nr6 ^= r8\nr5 <<= " sh "\nr7_r6 += r5 * r4 (s)\n" \
  "[%0++=4] = r7\n"
#define PRA_TAB_RUN(ticks)                                                   \
  __asm__ volatile(ticks                                                     \
                   : "+r"(d), "+r"(ph), "+r"(n)                              \
                   : "r"(tt), "r"(one), "r"(in), "r"(c)                      \
                   : "memory", "r4", "r5", "r6", "r7");
#define PRA_TAB_LOOP(tick)                                                   \
  for (; n >= 4u; n -= 4u) {                                                 \
    PRA_TAB_RUN(tick tick tick tick)                                         \
  }                                                                          \
  for (; n; n--) {                                                           \
    PRA_TAB_RUN(tick)                                                        \
  }
GC_INLINE void pra_tab(int32_t *o, const int16_t *t, unsigned bits, uint32_t p, uint32_t inc,
                       unsigned n) {
  PRA_R(int32_t *, d, "r0") = o;
  PRA_R(uint32_t, ph, "r1") = p;
  PRA_R(const int16_t *, tt, "r2") = t;
  PRA_R(uint32_t, in, "r3") = inc;
  PRA_R(uint32_t, c, "r8") = 0x80000000u;
  uint32_t one = 1u << (32u - bits);
  if (bits == 8u) {
    PRA_TAB_LOOP(PRA_TAB("8", "24", "8"))
  } else { /* 7 */
    PRA_TAB_LOOP(PRA_TAB("7", "25", "7"))
  }
}

/* x = mulr(x, 0x55555556) */
GC_INLINE void pra_third(int32_t *x, unsigned n) {
  PRA_R(uint32_t, k, "r2") = n;
  PRA_R(int32_t *, a, "r0") = x;
  PRA_R(const int32_t *, i, "r1") = x;
  PRA_R(int32_t, c, "r3") = 0x55555556;
  __asm__ volatile("r4 = [%2++=4]\n1:\nrep %0 {\nr6 = 0x80000000\nr7 = 0\nr7_r6 += r4 * %3 (s)\n"
                   "r4 = [%2++=4]\n[%1++=4] = r7\n}\nif (%0 != 0) goto 1b\n"
                   : "+r"(k), "+r"(a), "+r"(i)
                   : "r"(c)
                   : "memory", "r4", "r6", "r7");
}

/* a += G(b-a,g), as mxa_gain: |b-a| < 2^17 */
GC_INLINE void pra_blend(int32_t *a, const int32_t *b, uint32_t g, unsigned n) {
  uint32_t gg = gc_g32(g), m = gg << 11 | gg >> 21;
  PRA_R(uint32_t, k, "r8") = n;
  PRA_R(int32_t *, o, "r0") = a;
  PRA_R(const int32_t *, i, "r1") = b;
  PRA_R(uint32_t, h, "r2") = gg >> 1;
  PRA_R(uint32_t, l, "r3") = m & 4095u;
  PRA_R(uint32_t, r, "r9") = 1024u;
  __asm__ volatile("1:\nrep %0 {\nr5 = [%1+0]\nr4 = [%2++=4]\nr4 -= r5\nr6 = r4 << 12\n"
                   "r7_r6 = r6 * %3 (s)\nr7_r6 += r4 * %4 (s)\nr7 += %5\nr7 = r7 >>> 11\n"
                   "r5 += r7\n[%1++=4] = r5\n}\nif (%0 != 0) goto 1b\n"
                   : "+r"(k), "+r"(o), "+r"(i)
                   : "r"(h), "r"(l), "r"(r)
                   : "memory", "r4", "r5", "r6", "r7");
}

/* gc_noise n times: the values, or (o = 0) the state alone */
#define PRA_XS "r4 = %1 << 13\n%1 ^= r4\nr4 = %1 >> 17\n%1 ^= r4\nr4 = %1 << 5\n%1 ^= r4\n"
GC_INLINE uint32_t pra_noise(int32_t *o, uint32_t v, unsigned n) {
  PRA_R(uint32_t, k, "r2") = n;
  PRA_R(uint32_t, x, "r1") = v;
  PRA_R(int32_t *, d, "r0") = o;
  PRA_R(uint32_t, c, "r3") = 32768u;
  if (o) {
    __asm__ volatile("1:\nrep %0 {\n" PRA_XS "r4 = %1 >> 16\nr4 -= %3\n[%2++=4] = r4\n}\n"
                     "if (%0 != 0) goto 1b\n"
                     : "+r"(k), "+r"(x), "+r"(d)
                     : "r"(c)
                     : "memory", "r4");
  } else {
    __asm__ volatile("1:\nrep %0 {\n" PRA_XS "}\nif (%0 != 0) goto 1b\n"
                     : "+r"(k), "+r"(x)
                     :
                     : "r4");
  }
  return x;
}

/* One resonator (gn_reson) while |f| < 2^18: nonzero when that fails, y
 * unchanged. R(acc,2^30) = (acc + 2^29 + sign) >> 30. r4, r5 take turns as
 * the newest output. */
#define PRA_RES(y1, y2)                                                      \
  "r8 = [%1++=4]\nr7_r6 = r8 * r3 (s)\nr7_r6 += " y1 " * r2 (s)\nr7_r6 -= " y2 " * r11 (s)\n" \
  y2 " = r7 >>> 31\nr6 += " y2 "\nr7 = r7 + " y2 " + c\nr6 += r9\nr7 = r7 + r10 + c\n"        \
  "r7_r6 >>>= 30\nr8 = r6 + 0x40000\n%2 |= r8\n[%0++=4] = r6\n" y2 " = r6\n"
#define PRA_RES_RUN(ticks)                                                   \
  __asm__ volatile(ticks                                                     \
                   : "+r"(o), "+r"(i), "+r"(bad), "+r"(y1), "+r"(y2)         \
                   : "r"(ka), "r"(kb), "r"(kd), "r"(half), "r"(zero)         \
                   : "memory", "r6", "r7", "r8");
GC_INLINE uint32_t pra_reson(int32_t *y, const int32_t *dx, int32_t *f, const int32_t *abd,
                             unsigned n) {
  PRA_R(int32_t *, o, "r0") = f;
  PRA_R(const int32_t *, i, "r1") = dx;
  PRA_R(int32_t, y1, "r4") = y[0];
  PRA_R(int32_t, y2, "r5") = y[1];
  PRA_R(int32_t, ka, "r2") = abd[0];
  PRA_R(int32_t, kb, "r3") = abd[1];
  PRA_R(int32_t, kd, "r11") = abd[2];
  PRA_R(int32_t, half, "r9") = 1 << 29;
  PRA_R(uint32_t, zero, "r10") = 0;
  PRA_R(uint32_t, bad, "r12") = 0;
  unsigned odd = n & 1u;
  for (n >>= 1; n; n--) {
    PRA_RES_RUN(PRA_RES("r4", "r5") PRA_RES("r5", "r4"))
  }
  if (odd) {
    PRA_RES_RUN(PRA_RES("r4", "r5"))
  }
  if (bad >> 19) {
    return 1u;
  }
  y[odd] = y1;
  y[odd ^ 1u] = y2;
  return 0;
}

/* z = 4*(z + t), nonzero when |z + t| >= 2^16 came up (z is then lost) */
GC_INLINE uint32_t pra_trim4(int32_t *z, const int32_t *t, unsigned n) {
  PRA_R(uint32_t, k, "r8") = n;
  PRA_R(int32_t *, o, "r0") = z;
  PRA_R(const int32_t *, i, "r1") = t;
  PRA_R(uint32_t, bad, "r2") = 0;
  PRA_R(uint32_t, off, "r3") = 65536u;
  __asm__ volatile("r5 = [%2++=4]\n1:\nrep %0 {\nr4 = [%1+0]\nr4 += r5 #\nr5 = [%2++=4]\n"
                   "r6 = r4 + %4\n%3 |= r6\nr4 <<= 2\n[%1++=4] = r4\n}\nif (%0 != 0) goto 1b\n"
                   : "+r"(k), "+r"(o), "+r"(i), "+r"(bad)
                   : "r"(off)
                   : "memory", "r4", "r5", "r6");
  return bad >> 17;
}
#endif /* GC_PRIMS_PI32_H */

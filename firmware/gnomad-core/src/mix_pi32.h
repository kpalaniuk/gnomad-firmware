/* The mixer's inner loops for the FM-1's processor (JieLi pi32v2): hardware
 * loops (`rep`, a body of at most 24 bytes, no cost per turn). The C loops of
 * mixer.c compute the same, bit for bit (tests/pi32/mix_rig.c, on the
 * device). put 1 writes the bus, 0 adds to it; n >= 1. */
#ifndef GC_MIX_PI32_H
#define GC_MIX_PI32_H

#define MXA_R(t, n, r) register t n __asm__(r)
#define MXA_REP(body) "1:\nrep %0 {\n" body "}\nif (%0 != 0) goto 1b\n"
/* Every loop loads the next sample while it finishes this one: the word after
 * the last one is read (never used), and no turn waits for a load. */
#define MXA_LOOP(old, calc, ...)                                             \
  if (put) {                                                                 \
    __asm__ volatile("r4 = [%2++=4]\n" MXA_REP(calc "[%1++=4] = r5\n")       \
                     : "+r"(k), "+r"(b), "+r"(y) : __VA_ARGS__               \
                     : "memory", "r4", "r5", "r6", "r7");                    \
  } else {                                                                   \
    __asm__ volatile("r4 = [%2++=4]\n" MXA_REP(old "[%1++=4] = r5\n")        \
                     : "+r"(k), "+r"(b), "+r"(y) : __VA_ARGS__               \
                     : "memory", "r4", "r5", "r6", "r7");                    \
  }
#define MXA_IN                                                               \
  MXA_R(uint32_t, k, "r8") = n;                                              \
  MXA_R(int32_t *, b, "r0") = bus;                                           \
  MXA_R(const int32_t *, y, "r1") = x;
#define MXA_NEXT "#\nr4 = [%2++=4]\n"

/* two samples a turn */
GC_INLINE void mxa_add(int32_t *bus, const int32_t *x, unsigned n, int put) {
  MXA_R(uint32_t, k, "r8") = n >> 1;
  MXA_R(int32_t *, b, "r0") = bus;
  MXA_R(const int32_t *, y, "r1") = x;
  if (k) {
    if (put) {
      __asm__ volatile(MXA_REP("r7_r6 = d[%2++=8]\nd[%1++=8] = r7_r6\n")
                       : "+r"(k), "+r"(b), "+r"(y)
                       :
                       : "memory", "r6", "r7");
    } else {
      __asm__ volatile(MXA_REP("r7_r6 = d[%2++=8]\nr5_r4 = d[%1+0]\nr6 += r4\nr7 += r5\n"
                               "d[%1++=8] = r7_r6\n")
                       : "+r"(k), "+r"(b), "+r"(y)
                       :
                       : "memory", "r4", "r5", "r6", "r7");
    }
  }
  if (n & 1u) {
    *b = (put ? 0 : *b) + *y;
  }
}
/* G(x,g), x S15: gc_G15 */
GC_INLINE void mxa_send(int32_t *bus, const int32_t *x, uint32_t g, unsigned n, int put) {
  MXA_IN
  MXA_R(uint32_t, gg, "r2") = g;
  MXA_R(uint32_t, h, "r3") = 32768u;
  MXA_LOOP("r4 *= %3\nr5 = [%1+0]\nr6 = r4 >>> 16\nr4 += r6\nr4 += %4\nr4 = r4 >>> 16\n"
           "r5 += r4 " MXA_NEXT,
           "r4 *= %3\nr6 = r4 >>> 16\nr4 += r6\nr4 += %4\nr5 = r4 >>> 16 " MXA_NEXT,
           "r"(gg), "r"(h))
}
/* G(x,g), |x| < 2^19: with M = floor(g*2^43/65535) (43 bits, h its top 31, l
 * the low 12), x*M/2^43 is off by less than 2^-24, and x*g/65535 is never
 * closer than 2^-17 to a half. The product's high word needs 11 more bits. */
GC_INLINE void mxa_gain(int32_t *bus, const int32_t *x, uint32_t g, unsigned n, int put) {
  uint32_t gg = gc_g32(g), m = gg << 11 | gg >> 21;
  MXA_IN
  MXA_R(uint32_t, h, "r2") = gg >> 1;
  MXA_R(uint32_t, l, "r3") = m & 4095u;
  MXA_R(uint32_t, r, "r9") = 1024u;
  MXA_LOOP("r5 = r4 << 12\nr7_r6 = r5 * %3 (s)\nr5 = [%1+0]\nr7_r6 += r4 * %4 (s)\nr4 = [%2++=4]\n"
           "r7 += %5\nr7 = r7 >>> 11\nr5 += r7\n",
           "r5 = r4 << 12\nr7_r6 = r5 * %3 (s)\nr7_r6 += r4 * %4 (s)\nr4 = [%2++=4]\n"
           "r7 += %5\nr5 = r7 >>> 11\n",
           "r"(h), "r"(l), "r"(r))
}
/* x = S15(R(x,4)) */
GC_INLINE void mxa_bus(int32_t *x, unsigned n) {
  MXA_R(uint32_t, k, "r2") = n;
  MXA_R(int32_t *, b, "r0") = x;
  MXA_R(int32_t *, y, "r1") = x;
  __asm__ volatile("r4 = [%2++=4]\n" MXA_REP(
                       "r5 = r4 >>> 31\nr5 += r4\nr5 += 2\nr5 = r5 >>> 2 " MXA_NEXT
                       "r5 = sat16(r5) (s)\n[%1++=4] = r5\n")
                   : "+r"(k), "+r"(b), "+r"(y)
                   :
                   : "memory", "r4", "r5");
}
/* o = R(x,4) + G(wet,g), |wet| < 2^19; *any |= the results. Nonzero when one
 * was outside S18 (o is then not to be used). */
#define MXA_WET                                                              \
  "r4 = [%1++=4]\nr5 = [%2++=4]\nr6 = r4 >>> 31\nr4 += r6\nr10 = r5 << 12\n" \
  "r7_r6 = r10 * %5 (s)\nr4 += 2\nr7_r6 += r5 * %6 (s)\nr4 = r4 >>> 2\nr7 += %7\n" \
  "r7 = r7 >>> 11\nr7 += r4\nr5 = r7 + 262144\n%3 |= r7\n%4 |= r5\n[%0++=4] = r7\n"
#define MXA_WET_RUN(body)                                                    \
  __asm__ volatile(body : "+r"(o), "+r"(a), "+r"(b), "+r"(all), "+r"(bad)    \
                   : "r"(h), "r"(l), "r"(r)                                  \
                   : "memory", "r4", "r5", "r6", "r7", "r10");
GC_INLINE uint32_t mxa_wet(int32_t *y, const int32_t *x, const int32_t *wet, uint32_t g,
                           unsigned n, uint32_t *any) {
  uint32_t gg = gc_g32(g), m = gg << 11 | gg >> 21;
  MXA_R(int32_t *, o, "r0") = y;
  MXA_R(const int32_t *, a, "r1") = x;
  MXA_R(const int32_t *, b, "r2") = wet;
  MXA_R(uint32_t, h, "r3") = gg >> 1;
  MXA_R(uint32_t, l, "r8") = m & 4095u;
  MXA_R(uint32_t, r, "r9") = 1024u;
  MXA_R(uint32_t, all, "r11") = 0;
  MXA_R(uint32_t, bad, "r12") = 0;
  for (; n >= 4u; n -= 4u) {
    MXA_WET_RUN(MXA_WET MXA_WET MXA_WET MXA_WET)
  }
  for (; n; n--) {
    MXA_WET_RUN(MXA_WET)
  }
  *any = all;
  return bad >> 19;
}
/* mix_master up to the ceiling: o = G(R(Y,2^16), g) with the blocker
 * Y = (x-px)*2^16 + T(Y*c, 2^30): T(Y*c) = Y + D, D = floor((b - Y*dl)/2^30),
 * b = 2^30-1 for Y < 0, else 0 (dl = 2^30-c < 2^23, so |D| < 2^27).
 * Nonzero when |Y| >= 2^33 came up (nothing is then stored but o). */
#define MXA_DC                                                               \
  "r6 = r11 >>> 31\nr6 >>= 2\nr7 = r11 * r8\nr7 = 0 - r7\nr7_r6 -= r10 * r8 (u)\n" \
  "r4 = [%1++=4]\nr7_r6 >>>= 30\nr5 = r4 - r9\nr9 = r4\nr4 = r5 << 16\nr5 = r5 >>> 16\n" \
  "r7 = r6 >>> 31\nr4 += r6\nr5 = r5 + r7 + c\nr10 += r4\nr11 = r11 + r5 + c\n" \
  "r4 = r11 >>> 31\nr4 = r4 + 32768\nr5 = 0\nr4 = r4 + r10\nr5 = r11 + r5 + c\nr6 = r11 + 2\n" \
  "r5_r4 >>>= 16\nr12 |= r6\nr5 = r4 << 12\nr7_r6 = r5 * r2 (s)\nr7_r6 += r4 * r3 (s)\n" \
  "r7 = r7 + 1024\nr7 = r7 >>> 11\n[%0++=4] = r7\n"
#define MXA_DC_RUN(body)                                                     \
  __asm__ volatile(body : "+r"(o), "+r"(i), "+r"(p), "+r"(yl), "+r"(yh), "+r"(bad) \
                   : "r"(h), "r"(l), "r"(d)                                  \
                   : "memory", "r4", "r5", "r6", "r7");
GC_INLINE uint32_t mxa_dc(int32_t *y, const int32_t *x, int32_t *dcx, int64_t *dcy, uint32_t dl,
                          uint32_t g, unsigned n) {
  uint32_t gg = gc_g32(g), m = gg << 11 | gg >> 21;
  MXA_R(int32_t *, o, "r0") = y;
  MXA_R(const int32_t *, i, "r1") = x;
  MXA_R(uint32_t, h, "r2") = gg >> 1;
  MXA_R(uint32_t, l, "r3") = m & 4095u;
  MXA_R(uint32_t, d, "r8") = dl;
  MXA_R(int32_t, p, "r9") = *dcx;
  MXA_R(uint32_t, yl, "r10") = (uint32_t)*dcy;
  MXA_R(int32_t, yh, "r11") = (int32_t)(*dcy >> 32);
  MXA_R(uint32_t, bad, "r12") = (uint32_t)(yh + 2);
  for (; n >= 2u; n -= 2u) {
    MXA_DC_RUN(MXA_DC MXA_DC)
  }
  if (n) {
    MXA_DC_RUN(MXA_DC)
  }
  if (bad >> 2) {
    return 1;
  }
  *dcx = p;
  *dcy = (int64_t)((uint64_t)(uint32_t)yh << 32 | yl);
  return 0;
}
#endif /* GC_MIX_PI32_H */

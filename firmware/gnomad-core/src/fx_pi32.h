/* The effects' inner loops for the FM-1's processor (JieLi pi32v2), bit for
 * bit the C loops of fx.c and fx_plate.h (tests/pi32/fx_rig.c, on the
 * device). The callers make sure that no pointer wraps in the block. */
#ifndef GC_FX_PI32_H
#define GC_FX_PI32_H

#define FXA_R(t, n, r) register t n __asm__(r)
/* rd = trunc(rs*5/8) (KAP is 5/8, asserted in fx_plate.h), rs S16; t a scratch register */
#define FXA_KAP(rd, rs, t) \
  rd " = " rs " * 5\n" t " = " rd " >> 29\n" rd " += " t "\n" rd " = " rd " >>> 3\n"
/* One tick of an allpass: op1/op2 as in plate_ap (+=, -=) or plate_an. */
#define FXA_AP(op1, op2)                                                     \
  "r4 = h[%1++=-2] (s)\n" FXA_KAP("r5", "r4", "r6") "r7 = [%0+0]\n"          \
  "r7 " op1 " r5\nr7 = sat16(r7) (s)\n" FXA_KAP("r5", "r7", "r6")           \
  "r4 " op2 " r5 #\nh[%2++=-2] = r7\n[%0++=4] = r4\n"
#define FXA_AP4(op1, op2) FXA_AP(op1, op2) FXA_AP(op1, op2) FXA_AP(op1, op2) FXA_AP(op1, op2)
#define FXA_AP_RUN(op1, op2)                                                 \
  FXA_R(int32_t *, a, "r0") = acc;                                           \
  FXA_R(const int16_t *, r, "r1") = rd;                                      \
  FXA_R(int16_t *, w, "r2") = wr;                                            \
  for (; n >= 4u; n -= 4u) {                                                 \
    __asm__ volatile(FXA_AP4(op1, op2)                                       \
                     : "+r"(a), "+r"(r), "+r"(w)                             \
                     :                                                       \
                     : "memory", "r4", "r5", "r6", "r7");                    \
  }                                                                          \
  for (; n; n--) {                                                           \
    __asm__ volatile(FXA_AP(op1, op2)                                        \
                     : "+r"(a), "+r"(r), "+r"(w)                             \
                     :                                                       \
                     : "memory", "r4", "r5", "r6", "r7");                    \
  }
GC_INLINE void fxa_ap(int32_t *acc, const int16_t *rd, int16_t *wr, unsigned n) {
  FXA_AP_RUN("+=", "-=")
}
GC_INLINE void fxa_an(int32_t *acc, const int16_t *rd, int16_t *wr, unsigned n) {
  FXA_AP_RUN("-=", "+=")
}
/* rd += trunc((z[1]-z[0])*f/2^15): rd = z[0] on entry, d = z[1] */
#define FXA_LERP(rd, d, f, t) \
  d " -= " rd "\n" d " *= " f "\n" t " = " d " >>> 31\n" t " = " t " >> 17\n" d " += " t "\n" \
  d " = " d " >>> 15\n" rd " += " d "\n"
/* plate_ap1: the line's words W (smear) and 66 (tail) above the pointer */
#define FXA_AP1                                                              \
  "r5 = [%2++=4]\nr6 = r5 >> 16\nr6 <<= 1\nr6 += %1\nr5 = uextra(r5, p:1, l:15)\n" \
  "r4 = h[r6+0] (s)\nr6 = h[r6+2] (s)\n" FXA_LERP("r4", "r6", "r5", "r7")    \
  "h[%1+%4] = r4\nr4 = h[%1+132] (s)\n" FXA_KAP("r5", "r4", "r6")            \
  "r7 = [%0+0]\nr7 += r5\nr7 = sat16(r7) (s)\n" FXA_KAP("r5", "r7", "r6")    \
  "r4 -= r5 #\nh[%1++=-2] = r7\n[%0++=4] = r4\n"
GC_INLINE void fxa_ap1(int32_t *acc, int16_t *wr, const uint32_t *q, unsigned n) {
  FXA_R(int32_t *, a, "r0") = acc;
  FXA_R(int16_t *, w, "r1") = wr;
  FXA_R(const uint32_t *, qq, "r2") = q;
  if (n & 1u) {
    __asm__ volatile(FXA_AP1 : "+r"(a), "+r"(w), "+r"(qq), "+r"(n)
                     : "i"(2 * GC_PLATE_SMEAR_W) : "memory", "r4", "r5", "r6", "r7");
  }
  for (n >>= 1; n; n--) {
    __asm__ volatile(FXA_AP1 FXA_AP1 : "+r"(a), "+r"(w), "+r"(qq), "+r"(n)
                     : "i"(2 * GC_PLATE_SMEAR_W) : "memory", "r4", "r5", "r6", "r7");
  }
}
/* plate_mod */
#define FXA_MOD                                                              \
  "r5 = [%2++=4]\nr6 = r5 >> 16\nr6 <<= 1\nr6 += %1\nr5 = uextra(r5, p:1, l:15)\n" \
  "r4 = h[r6+0] (s)\nr6 = h[r6+2] (s)\n%1 += -2\n" FXA_LERP("r4", "r6", "r5", "r7") \
  "[%0++=4] = r4\n"
GC_INLINE void fxa_mod(int32_t *o, const int16_t *wr, const uint32_t *q, unsigned n) {
  FXA_R(int32_t *, a, "r0") = o;
  FXA_R(const int16_t *, w, "r1") = wr;
  FXA_R(const uint32_t *, qq, "r2") = q;
  if (n & 1u) {
    __asm__ volatile(FXA_MOD : "+r"(a), "+r"(w), "+r"(qq)
                     :: "memory", "r4", "r5", "r6", "r7");
  }
  for (n >>= 1; n; n--) {
    __asm__ volatile(FXA_MOD FXA_MOD : "+r"(a), "+r"(w), "+r"(qq)
                     :: "memory", "r4", "r5", "r6", "r7");
  }
}
/* plate_st: rep, 9 instructions */
GC_INLINE void fxa_st(const int32_t *acc, int32_t *o, int16_t *wr, unsigned n) {
  FXA_R(const int32_t *, a, "r0") = acc;
  FXA_R(int32_t *, b, "r1") = o;
  FXA_R(int16_t *, w, "r2") = wr;
  FXA_R(unsigned, k, "r3") = n;
  __asm__ volatile("r4 = [%1++=4]\n1:\nrep %0 {\nr5 = [%2+0]\nr4 = sat16(r4) (s)\nr5 += r4 #\n"
                   "h[%3++=-2] = r4\nr4 = [%1++=4]\n[%2++=4] = r5\n}\nif (%0 != 0) goto 1b\n"
                   : "+r"(k), "+r"(a), "+r"(b), "+r"(w)
                   :
                   : "memory", "r4", "r5");
}
/* o += r */
GC_INLINE void fxa_add(int32_t *o, const int32_t *r, unsigned n) {
  FXA_R(int32_t *, a, "r0") = o;
  FXA_R(const int32_t *, b, "r1") = r;
  FXA_R(unsigned, k, "r2") = n;
  __asm__ volatile("r4 = [%2++=4]\n1:\nrep %0 {\nr5 = [%1+0]\nr5 += r4 #\nr4 = [%2++=4]\n"
                   "[%1++=4] = r5\n}\nif (%0 != 0) goto 1b\n"
                   : "+r"(k), "+r"(a), "+r"(b)
                   :
                   : "memory", "r4", "r5");
}
/* plate_down: s = 3(x0+x10) - 25(x2+x8) + 150(x4+x6) + 256 x5, R(s,512) */
#define FXA_DOWN                                                             \
  "r2 = h[%1+0] (s)\nr3 = h[%1+20] (s)\nr4 = h[%1+4] (s)\nr5 = h[%1+16] (s)\n" \
  "r2 += r3\nr4 += r5\nr2 *= 3\nr6 = h[%1+8] (s)\nr3 = h[%1+12] (s)\nr4 *= 25\n" \
  "r5 = h[%1+10] (s)\nr6 += r3\nr2 -= r4\nr6 *= 150\nr5 <<= 8\nr2 += r6\nr2 += r5\n" \
  "r3 = r2 >>> 31\nr2 += r3\nr2 += 256\nr2 = r2 >>> 9\n%1 += 4\n[%0++=4] = r2\n"
GC_INLINE void fxa_down(int32_t *u, const int16_t *x, unsigned n) {
  FXA_R(int32_t *, o, "r0") = u;
  FXA_R(const int16_t *, i, "r1") = x;
  if (n & 1u) {
    __asm__ volatile(FXA_DOWN : "+r"(o), "+r"(i) :: "memory", "r2", "r3", "r4", "r5", "r6");
  }
  for (n >>= 1; n; n--) {
    __asm__ volatile(FXA_DOWN FXA_DOWN : "+r"(o), "+r"(i)
                     :: "memory", "r2", "r3", "r4", "r5", "r6");
  }
}
/* plate_up, two frames: the tick frame, then the plain one. o += S15(2y) */
#define FXA_UPA(d)                                                           \
  "r2 = [%1+0]\nr3 = [%1+-20]\nr4 = [%1+-4]\nr5 = [%1+-16]\nr2 += r3\nr4 += r5\n" \
  "r2 *= 3\nr6 = [%1+-8]\nr3 = [%1+-12]\nr4 *= 25\nr6 += r3\nr2 -= r4\nr6 *= 150\n" \
  "r2 += r6\nr3 = r2 >>> 31\nr2 += r3\nr2 += 128\nr2 = r2 >>> 8\nr2 <<= 1\n"  \
  "r3 = [%0+" d "]\nr2 = sat16(r2) (s)\nr3 += r2\n[%0+" d "] = r3\n"
#define FXA_UPB(d)                                                           \
  "r2 = [%1+-8]\nr3 = [%0+" d "]\nr2 <<= 1\nr2 = sat16(r2) (s)\nr3 += r2\n%1 += 4\n" \
  "[%0+" d "] = r3\n"
GC_INLINE void fxa_up(int32_t *o, const int32_t *t, unsigned tick, unsigned n) {
  FXA_R(int32_t *, a, "r0") = o;
  FXA_R(const int32_t *, b, "r1") = t;
  if (!tick) {
    __asm__ volatile(FXA_UPB("0") "%0 += 4\n" : "+r"(a), "+r"(b)
                     :: "memory", "r2", "r3", "r4", "r5", "r6");
    n--;
  }
  for (; n >= 2u; n -= 2u) {
    __asm__ volatile(FXA_UPA("0") FXA_UPB("4") "%0 += 8\n" : "+r"(a), "+r"(b)
                     :: "memory", "r2", "r3", "r4", "r5", "r6");
  }
  if (n) {
    __asm__ volatile(FXA_UPA("0") : "+r"(a), "+r"(b)
                     :: "memory", "r2", "r3", "r4", "r5", "r6");
  }
}
/* plate_lp: x = in + trunc(line*krt/2^15), lp = x - floor-to-zero((x-lp)*oml17
 * / 2^32) */
#define FXA_LP                                                               \
  "r4 = h[%1++=-2] (s)\nr4 *= r8\nr5 = r4 >>> 31\nr5 >>= 17\nr4 += r5\nr4 = r4 >>> 15\n" \
  "r5 = [%2++=4]\nr4 += r5\nr5 = r4 - %3\nr6 = r5 >>> 31\nr7 = 0\nr7_r6 += r5 * r9 (s)\n" \
  "%3 = r4 - r7\n[%0++=4] = %3\n"
#define FXA_LP_RUN(body)                                                     \
  __asm__ volatile(body : "+r"(a), "+r"(r), "+r"(x), "+r"(l) : "r"(kk), "r"(o) \
                   : "memory", "r4", "r5", "r6", "r7");
GC_INLINE int32_t fxa_lp(int32_t *acc, const int32_t *in, const int16_t *rd, uint32_t krt,
                         int32_t oml17, int32_t lp, unsigned n) {
  FXA_R(int32_t *, a, "r0") = acc;
  FXA_R(const int16_t *, r, "r1") = rd;
  FXA_R(const int32_t *, x, "r2") = in;
  FXA_R(int32_t, l, "r3") = lp;
  FXA_R(uint32_t, kk, "r8") = krt;
  FXA_R(int32_t, o, "r9") = oml17;
  if (n & 1u) {
    FXA_LP_RUN(FXA_LP)
  }
  for (n >>= 1; n; n--) {
    FXA_LP_RUN(FXA_LP FXA_LP)
  }
  return l;
}
/* chorus_read: o += lerp at Q16 position p (its index below 1024 for all n);
 * the low word 2^31 - (d < 0) rounds as gc_mulr. */
#define FXA_CH                                                               \
  "r6 = %1 >> 16\nr6 <<= 1\nr6 += %3\nr4 = h[r6+0] (s)\nr5 = h[r6+2] (s)\n"  \
  "r10 = uextra(%1, p:0, l:16)\nr5 -= r4\nr6 = r5 >>> 31\nr6 ^= r8\nr10 <<= 1\nr5 <<= 15\n" \
  "r7 = 0\nr7_r6 += r5 * r10 (s)\nr5 = [%0+0]\nr4 += r7\nr5 += r4\n%1 += %2\n[%0++=4] = r5\n"
GC_INLINE void fxa_chorus(int32_t *o, const int16_t *line, uint32_t p, uint32_t step, unsigned n) {
  FXA_R(int32_t *, a, "r0") = o;
  FXA_R(uint32_t, pp, "r1") = p;
  FXA_R(uint32_t, s, "r2") = step;
  FXA_R(const int16_t *, l, "r3") = line;
  FXA_R(uint32_t, c, "r8") = 0x80000000u;
  if (n & 1u) {
    __asm__ volatile(FXA_CH : "+r"(a), "+r"(pp) : "r"(s), "r"(l), "r"(c)
                     : "memory", "r4", "r5", "r6", "r7", "r10");
  }
  for (n >>= 1; n; n--) {
    __asm__ volatile(FXA_CH FXA_CH : "+r"(a), "+r"(pp) : "r"(s), "r"(l), "r"(c)
                     : "memory", "r4", "r5", "r6", "r7", "r10");
  }
}
/* echo_read, no wrap */
GC_INLINE void fxa_eread(int32_t *o, const uint8_t *line, const uint16_t *tab, unsigned n) {
  FXA_R(int32_t *, a, "r0") = o;
  FXA_R(const uint8_t *, l, "r1") = line;
  FXA_R(const uint16_t *, t, "r3") = tab;
  FXA_R(unsigned, k, "r2") = n;
  __asm__ volatile("1:\nrep %0 {\nr4 = b[%2++=1] (u)\nr5 = uextra(r4, p:0, l:7)\nr4 <<= 24\n"
                   "r5 = h[%3+r5<<1] (u)\nr4 = r4 >>> 31\nr5 ^= r4\nr5 -= r4\n[%1++=4] = r5\n}\n"
                   "if (%0 != 0) goto 1b\n"
                   : "+r"(k), "+r"(a), "+r"(l)
                   : "r"(t)
                   : "memory", "r4", "r5");
}
/* echo_write, no wrap, the feedback g at rest; IN adds the input. */
#define FXA_EW(IN)                                                           \
  "r4 = [%0++=4]\nr4 *= r9\nr5 = r4 >>> 16\nr4 += r5\nr4 = r4 + 32768\nr4 = r4 >>> 16\n" IN \
  "r4 = sat16(r4) (s)\nr4 += r8\nr4 = sat16(r4) (s)\nr5 = abs(r4)\nr6 = r5 * 3968\n" \
  "r6 >>= 16\nr7 = r6 | 16\nr7 = clz(r7)\nr7 = 27 - r7\nr6 >>= r7\nr7 <<= 4\nr6 += r7\n" \
  "r7 = 126\nr6 = smin(r6, r7)\nr7 = r6 << 1\nr7 += r3\nr11 = h[r7+0] (u)\nr12 = h[r7+2] (u)\n" \
  "r5 <<= 1\nr5 = r5 - r11\nr7 = r4 >>> 31\nif (r5 > r12) {\nr6 += 1\nr11 = r12\n}\n" \
  "r5 = r7 & 128\nr11 = r11 ^ r7\nr11 = r11 - r7\nr8 = r4 - r11\nif (r6 != 0) {\nr6 |= r5\n}\n" \
  "b[%2++=1] = r6\n"
#define FXA_EW_RUN(IN)                                                       \
  do {                                                                       \
    __asm__ volatile(FXA_EW(IN) : "+r"(rr), "+r"(i), "+r"(l), "+r"(e)        \
                     : "r"(t), "r"(g)                                        \
                     : "memory", "r4", "r5", "r6", "r7", "r11", "r12");      \
  } while (--n);
GC_INLINE int32_t fxa_ewrite(uint8_t *line, const uint16_t *tab, const int32_t *r,
                             const int32_t *in, uint32_t fb, int32_t err, unsigned n) {
  FXA_R(const int32_t *, rr, "r0") = r;
  FXA_R(const int32_t *, i, "r1") = in;
  FXA_R(uint8_t *, l, "r2") = line;
  FXA_R(const uint16_t *, t, "r3") = tab;
  FXA_R(int32_t, e, "r8") = err;
  FXA_R(uint32_t, g, "r9") = fb;
  if (in) {
    FXA_EW_RUN("r5 = [%1++=4]\nr4 += r5\n")
  } else {
    FXA_EW_RUN("")
  }
  return e;
}
#endif /* GC_FX_PI32_H */

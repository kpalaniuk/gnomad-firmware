/* The FM operator loops for the FM-1's processor (JieLi pi32v2), hand
 * scheduled: the C loops of fm_ops.h compute the same, bit for bit
 * (tests/pi32/fm_rig.c runs both on the device and compares).
 *
 * All 16 samples are unrolled, two at a time, so that the wait states of one
 * sample's table read and multiplies hold the other's work. `#` pairs an
 * arithmetic instruction with a 16-bit load or store in the same cycle.
 * Register use: r0 phase, r1 its step, r2 gain, r3 its step, r4 output,
 * r5 (r14) input(s), r8 the sine table of (slope, value) pairs. */
#ifndef GC_FM_PI32_H
#define GC_FM_PI32_H

#define FMA_R(t, n, r) register t n __asm__(r)
#define FMA_X7(a) a a a a a a a
#define FMA_IN                                                               \
  FMA_R(uint32_t, a0, "r0") = ph;                                            \
  FMA_R(uint32_t, a1, "r1") = inc;                                           \
  FMA_R(int32_t, a2, "r2") = g;                                              \
  FMA_R(int32_t, a3, "r3") = dg;                                             \
  FMA_R(int32_t *, a4, "r4") = dst;                                          \
  FMA_R(const int32_t *, a8, "r8") = msfa_sin;
#define FMA_OUTS "+r"(a0), "+r"(a2), "+r"(a4)
#define FMA_INS "r"(a1), "r"(a3), "r"(a8)
#define FMA_CLOB "memory", "r6", "r7", "r9", "r10", "r11", "r12", "r13"

/* the sample before is stored next to the instruction A */
#define FMA_ST(A) A "#\n[r4++=4] = r6\n"
/* r9, r10: the low 14 phase bits of the two samples; (r6, r7) and (r12, r13)
 * their table pairs. Leaves the second product in (r6, r7), not yet shifted. */
#define FMA_TWO                                                              \
  "r9 = r9 * r6\n"                                                           \
  "r2 += r3\n"                                                               \
  "r10 = r10 * r12\n"                                                        \
  "r9 = r9 >>> 14\n"                                                         \
  "r9 = r9 + r7\n"                                                           \
  "r10 = r10 >>> 14\n"                                                       \
  "r7_r6 = r9 * r2 (s)\n"                                                    \
  "r2 += r3\n"                                                               \
  "r10 = r10 + r13\n"                                                        \
  "r7_r6 >>>= 24\n" FMA_ST("r7_r6 = r10 * r2 (s) ")

#define FMA_PURE(SHIFT, STORE)                                               \
  "r9 = uextra(r0, p:0, l:14)\n" SHIFT STORE("r7 = uextra(r0, p:14, l:10) ") \
  "r0 += r1\n"                                                               \
  "r13 = uextra(r0, p:14, l:10)\n"                                           \
  "r7_r6 = d[r8+r7<<3]\n"                                                    \
  "r10 = uextra(r0, p:0, l:14)\n"                                            \
  "r0 += r1\n"                                                               \
  "r13_r12 = d[r8+r13<<3]\n" FMA_TWO
#define FMA_ONE(SHIFT, STORE)                                                \
  "r13_r12 = d[r5++=8]\n" SHIFT STORE("r12 = r12 + r0 ")                     \
  "r0 += r1\n"                                                               \
  "r7 = uextra(r12, p:14, l:10)\n"                                           \
  "r13 = r13 + r0\n"                                                         \
  "r9 = uextra(r12, p:0, l:14)\n"                                            \
  "r7_r6 = d[r8+r7<<3]\n"                                                    \
  "r10 = uextra(r13, p:0, l:14)\n"                                           \
  "r13 = uextra(r13, p:14, l:10)\n"                                          \
  "r0 += r1\n"                                                               \
  "r13_r12 = d[r8+r13<<3]\n" FMA_TWO
#define FMA_BOTH(SHIFT, STORE)                                               \
  "r13_r12 = d[r5++=8]\n" SHIFT "r11_r10 = d[r14++=8]\n"                     \
  STORE("r12 = r12 + r0 ")                                                   \
  "r12 = r12 + r10\n"                                                        \
  "r0 += r1\n"                                                               \
  "r7 = uextra(r12, p:14, l:10)\n"                                           \
  "r13 = r13 + r0\n"                                                         \
  "r9 = uextra(r12, p:0, l:14)\n"                                            \
  "r7_r6 = d[r8+r7<<3]\n"                                                    \
  "r13 = r13 + r11\n"                                                        \
  "r10 = uextra(r13, p:0, l:14)\n"                                           \
  "r13 = uextra(r13, p:14, l:10)\n"                                          \
  "r0 += r1\n"                                                               \
  "r13_r12 = d[r8+r13<<3]\n" FMA_TWO
#define FMA_NOST(A) A "\n"
#define FMA_ALL(M)                                                           \
  M("", FMA_NOST) FMA_X7(M("r7_r6 >>>= 24\n", FMA_ST))                       \
  "r7_r6 >>>= 24\n"                                                          \
  "[r4++=4] = r6\n"

GC_INLINE void fma_pure(int32_t *dst, uint32_t ph, uint32_t inc, int32_t g, int32_t dg) {
  FMA_IN
  __asm__ volatile(FMA_ALL(FMA_PURE) : FMA_OUTS : FMA_INS : FMA_CLOB);
}
GC_INLINE void fma_run(int32_t *dst, const int32_t *in, uint32_t ph, uint32_t inc, int32_t g,
                       int32_t dg) {
  FMA_IN
  FMA_R(const int32_t *, a5, "r5") = in;
  __asm__ volatile(FMA_ALL(FMA_ONE) : FMA_OUTS, "+r"(a5) : FMA_INS : FMA_CLOB);
}
GC_INLINE void fma_run2(int32_t *dst, const int32_t *in, const int32_t *in2, uint32_t ph,
                        uint32_t inc, int32_t g, int32_t dg) {
  FMA_IN
  FMA_R(const int32_t *, a5, "r5") = in;
  FMA_R(const int32_t *, a14, "r14") = in2;
  __asm__ volatile(FMA_ALL(FMA_BOTH) : FMA_OUTS, "+r"(a5), "+r"(a14) : FMA_INS : FMA_CLOB);
}

/* Feedback: r9, r10 the last two outputs, r11 = fbm >> 2, r14 = fbm & 3:
 * floor(S*fbm/2^33) = high word of (4S*(fbm>>2) + S*(fbm&3)), halved. Signed,
 * so fbm < 2^33: the index Jk is at most 2048 (fm_block), jm 21361415 and fbm
 * 65535*jm/256 < 2^32.4. */
#define FMA_FB(IN)                                                           \
  "r6 = r9 + r10\n"                                                          \
  "r9 = r10\n"                                                               \
  "r7 = r6 << 2\n"                                                           \
  "r2 += r3\n"                                                               \
  "r13_r12 = r7 * r11 (s)\n"                                                 \
  "r13_r12 += r6 * r14 (s)\n" IN                                             \
  "r13 = r13 >>> 1\n"                                                        \
  "r13 = r13 + r0\n"                                                         \
  "r0 += r1\n"                                                               \
  "r7 = uextra(r13, p:14, l:10)\n"                                           \
  "r12 = uextra(r13, p:0, l:14)\n"                                           \
  "r7_r6 = d[r8+r7<<3]\n"                                                    \
  "r12 = r12 * r6\n"                                                         \
  "r12 = r12 >>> 14\n"                                                       \
  "r12 = r12 + r7\n"                                                         \
  "r7_r6 = r12 * r2 (s)\n"                                                   \
  "r7_r6 >>>= 24\n" FMA_ST("r10 = r6 ")
#define FMA_FBIN                                                             \
  "r7 = [r5++=4]\n"                                                          \
  "r7 += r7\n"                                                               \
  "r13 = r13 + r7\n"
#define FMA_FBREG                                                            \
  FMA_R(int32_t, a9, "r9") = s->fb0;                                         \
  FMA_R(int32_t, a10, "r10") = s->fb1;                                       \
  FMA_R(uint32_t, a11, "r11") = (uint32_t)(fbm >> 2);                        \
  FMA_R(uint32_t, a14, "r14") = (uint32_t)fbm & 3u;
GC_INLINE void fma_run_fb(int32_t *dst, const int32_t *in, gc_fm_state *s, uint32_t ph,
                          uint32_t inc, int32_t g, int32_t dg, uint64_t fbm) {
  FMA_IN
  FMA_FBREG
  if (in) {
    FMA_R(const int32_t *, a5, "r5") = in;
    __asm__ volatile(FMA_X7(FMA_FB(FMA_FBIN)) FMA_X7(FMA_FB(FMA_FBIN))
                         FMA_FB(FMA_FBIN) FMA_FB(FMA_FBIN)
                     : FMA_OUTS, "+r"(a5), "+r"(a9), "+r"(a10)
                     : FMA_INS, "r"(a11), "r"(a14)
                     : "memory", "r6", "r7", "r12", "r13");
  } else {
    __asm__ volatile(FMA_X7(FMA_FB("")) FMA_X7(FMA_FB("")) FMA_FB("") FMA_FB("")
                     : FMA_OUTS, "+r"(a9), "+r"(a10)
                     : FMA_INS, "r"(a11), "r"(a14)
                     : "memory", "r6", "r7", "r12", "r13");
  }
  s->fb0 = a9;
  s->fb1 = a10;
}

/* fmc_gain. With x = level: y0 and y1 of the table in one load; the step
 * between them times the low 14 bits is a multiply-add onto y0 (the factor
 * scaled by 2^18: the high word is the floor). A shift of 32 and more gives
 * 0, as one of 31 does (y < 2^31). Then gc_Gw. */
GC_INLINE int32_t fma_gain(int32_t x, uint32_t lev) {
  FMA_R(int32_t, r, "r7");
  FMA_R(int32_t, xx, "r0") = x;
  FMA_R(uint32_t, l, "r1") = gc_g32(lev);
  FMA_R(const uint32_t *, t, "r2") = msfa_exp2;
  __asm__("r6 = uextra(%1, p:14, l:10)\nr3 = r6 << 2\nr3 += %3\nr5_r4 = d[r3+0]\n"
          "if (r6 == 1023) {\nr5 = 0x80000000\n}\n"
          "r3 = %1 << 18\nr7 = r4\nr5 -= r4\nr6 = 0\nr7_r6 += r5 * r3 (u)\n"
          "%1 = %1 >>> 24\n%1 = 6 - %1\nr3 = 31\n%1 = smin(%1, r3)\nr7 >>= %1\n"
          "r5_r4 = r7 * %2 (u)\nr6 = 0x7fffffff\nr6 += r5\nr4 += r6\nr6 = 0\nr7 = r5 + r6 + c\n"
          : "=r"(r), "+r"(xx)
          : "r"(l), "r"(t)
          : "r3", "r4", "r5", "r6");
  return r;
}
/* The carrier mean, four samples a turn: the sum of 1..3 computed carriers,
 * R(.,512), R(.,ncar), S15. R(x,3) = floor((x*1431655765 + 2^31)/2^32). */
#define FMA_L1 "r0 = [r4++=4]\n"
#define FMA_L2 "r0 = [r4++=4]\nr1 = [r5++=4]\nr0 += r1\n"
#define FMA_L3 "r0 = [r4++=4]\nr1 = [r5++=4]\nr6 = [r8++=4]\nr0 += r1\nr0 += r6\n"
#define FMA_R512 "r1 = r0 >>> 31\nr0 += r1\nr0 += r3\nr0 = r0 >>> 9\n"
#define FMA_D1 ""
#define FMA_D2 "r1 = r0 >>> 31\nr0 += r1\nr0 += 1\nr0 = r0 >>> 1\n"
#define FMA_D3 "r7_r6 = r0 * r9 (s)\nr6 = r6 >> 31\nr0 = r7 + r6\n"
#define FMA_MEAN1(L, D) L FMA_R512 D "r0 = sat16(r0) (s)\nh[r2++=2] = r0\n"
#define FMA_MEAN(L, D)                                                       \
  __asm__ volatile("1:\n" FMA_MEAN1(L, D) FMA_MEAN1(L, D) FMA_MEAN1(L, D)    \
                       FMA_MEAN1(L, D) "if (--r10 != 0) goto 1b\n"           \
                   : "+r"(o), "+r"(i), "+r"(i2), "+r"(i3), "+r"(n)           \
                   : "r"(c), "r"(t)                                          \
                   : "memory", "r0", "r1", "r6", "r7");
GC_INLINE void fma_blk(int16_t *b, const int32_t *const *car, unsigned nc, unsigned ncar) {
  FMA_R(int16_t *, o, "r2") = b;
  FMA_R(int32_t, c, "r3") = 256;
  FMA_R(const int32_t *, i, "r4") = car[0];
  FMA_R(const int32_t *, i2, "r5") = nc > 1u ? car[1] : 0;
  FMA_R(const int32_t *, i3, "r8") = nc > 2u ? car[2] : 0;
  FMA_R(int32_t, t, "r9") = 1431655765;
  FMA_R(uint32_t, n, "r10") = GC_FM_BLOCK / 4u;
  if (nc == 1u) {
    if (ncar == 1u) {
      FMA_MEAN(FMA_L1, FMA_D1)
    } else if (ncar == 2u) {
      FMA_MEAN(FMA_L1, FMA_D2)
    } else {
      FMA_MEAN(FMA_L1, FMA_D3)
    }
  } else if (ncar == 2u) {
    FMA_MEAN(FMA_L2, FMA_D2)
  } else if (nc == 2u) {
    FMA_MEAN(FMA_L2, FMA_D3)
  } else {
    FMA_MEAN(FMA_L3, FMA_D3)
  }
}
/* fm_out's 16 samples at one Level: G(G(b,vel),lev), each gc_G15. */
#define FMA_G15(g) "r4 *= " g "\nr5 = r4 >>> 16\nr4 += r5\nr4 += r8\nr4 = r4 >>> 16\n"
#define FMA_OUT1 "r4 = h[r1++=2] (s)\n" FMA_G15("r2") FMA_G15("r3") "[r0++=4] = r4\n"
GC_INLINE void fma_out(int32_t *y, const int16_t *b, uint32_t vel, uint32_t lev) {
  FMA_R(int32_t *, o, "r0") = y;
  FMA_R(const int16_t *, i, "r1") = b;
  FMA_R(uint32_t, g, "r2") = vel;
  FMA_R(uint32_t, h, "r3") = lev;
  FMA_R(uint32_t, c, "r8") = 32768u;
  FMA_R(uint32_t, n, "r6") = GC_FM_BLOCK / 4u;
  __asm__ volatile("1:\n" FMA_OUT1 FMA_OUT1 FMA_OUT1 FMA_OUT1 "if (--r6 != 0) goto 1b\n"
                   : "+r"(o), "+r"(i), "+r"(n)
                   : "r"(g), "r"(h), "r"(c)
                   : "memory", "r4", "r5");
}
#endif /* GC_FM_PI32_H */

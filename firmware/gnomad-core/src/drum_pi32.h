/* Written by tools/drum_pi32_gen.py: change the loops there. */
/* The drum models' inner loops for the FM-1's processor (JieLi pi32v2),
 * several samples a turn, in the order tools/pi32_sched.py found. The C loops
 * of drums.c compute the same, bit for bit (tests/pi32/drum_rig.c); n >= 1.
 * Clip is sat16 and then the floor of -32767. A compare of a register with a
 * constant is written `<=` or `>=`: the assembler takes a signed `>` and
 * emits the unsigned one. */
#ifndef GC_DRUM_PI32_H
#define GC_DRUM_PI32_H

#define DRA_R(t, n, r) register t n __asm__(r)

/* dr_svf over x, the band-pass out */
GC_INLINE void dra_band(gc_dr_svf *b, int32_t *x, unsigned n) {
  DRA_R(int32_t *, p, "r0") = x;
  DRA_R(int32_t, bp, "r1") = b->bp;
  DRA_R(int32_t, lp, "r2") = b->lp;
  DRA_R(int32_t, f, "r3") = b->f * 32768;
  DRA_R(int32_t, lo, "r10") = -32767;
  DRA_R(int32_t, d, "r11") = (int32_t)((uint32_t)b->damp << 15);
  DRA_R(uint32_t, k, "r12") = n / 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r1 << 2 #\n"
                   "r4 = [r0+0]\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r4 = r4 - r7\n"
                   "r4 = r4 - r2\n"
                   "r4 = r4 << 2\n"
                   "r7_r6 = r4 * r3 (s) #\n"
                   "r4 = [r0+4]\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2 #\n"
                   "[r0+0] = r1\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r4 = r4 - r7\n"
                   "r4 = r4 - r2\n"
                   "r4 = r4 << 2\n"
                   "r7_r6 = r4 * r3 (s) #\n"
                   "r4 = [r0+8]\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2 #\n"
                   "[r0+4] = r1\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r4 = r4 - r7\n"
                   "r4 = r4 - r2\n"
                   "r4 = r4 << 2\n"
                   "r7_r6 = r4 * r3 (s) #\n"
                   "r4 = [r0+12]\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2 #\n"
                   "[r0+8] = r1\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r4 = r4 - r7\n"
                   "r4 = r4 - r2\n"
                   "r4 = r4 << 2\n"
                   "r7_r6 = r4 * r3 (s)\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r0 += 16 #\n"
                   "[r0+12] = r1\n"
                   "if (--r12 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(bp), "+r"(lp)
                   : "r"(f), "r"(d), "r"(lo)
                   : "memory", "r4", "r5", "r6", "r7", "r8", "r9");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r1 << 2 #\n"
                   "r4 = [r0+0]\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r4 = r4 - r7\n"
                   "r4 = r4 - r2\n"
                   "r4 = r4 << 2\n"
                   "r7_r6 = r4 * r3 (s)\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r1\n"
                   "if (--r12 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(bp), "+r"(lp)
                   : "r"(f), "r"(d), "r"(lo)
                   : "memory", "r4", "r5", "r6", "r7", "r8", "r9");
  }
  b->lp = lp;
  b->bp = bp;
}
/* two passes a sample, the band-passes added, clipped to [vlo, 32767] */
GC_INLINE void dra_band2(gc_dr_svf *b, int32_t *x, int32_t vlo, unsigned n) {
  DRA_R(int32_t *, p, "r0") = x;
  DRA_R(int32_t, bp, "r1") = b->bp;
  DRA_R(int32_t, lp, "r2") = b->lp;
  DRA_R(int32_t, f, "r3") = b->f * 32768;
  DRA_R(int32_t, lo, "r10") = -32767;
  DRA_R(int32_t, d, "r11") = (int32_t)((uint32_t)b->damp << 15);
  DRA_R(int32_t, v, "r13") = vlo;
  DRA_R(uint32_t, k, "r12") = n / 2u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r1 << 2 #\n"
                   "r4 = [r0+0]\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7\n"
                   "r14 = r14 - r2\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7 #\n"
                   "r4 = [r0+4]\n"
                   "r14 = r14 - r2\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "r15 = r1\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7\n"
                   "r14 = r14 - r2\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "r15 += r1\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r15 = sat16(r15) (s)\n"
                   "r5 = r1 << 2\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7\n"
                   "r14 = r14 - r2\n"
                   "r15 = smax(r15, r13)\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "[r0+0] = r15\n"
                   "r15 = r1\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r15 += r1\n"
                   "r15 = sat16(r15) (s)\n"
                   "r15 = smax(r15, r13)\n"
                   "[r0+4] = r15\n"
                   "r0 += 8\n"
                   "if (--r12 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(bp), "+r"(lp)
                   : "r"(f), "r"(d), "r"(lo), "r"(v)
                   : "memory", "r14", "r15", "r4", "r5", "r6", "r7", "r8", "r9");
  }
  k = n % 2u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r1 << 2 #\n"
                   "r4 = [r0+0]\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7\n"
                   "r14 = r14 - r2\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7\n"
                   "r14 = r14 - r2\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "r15 = r1\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r15 += r1\n"
                   "r15 = sat16(r15) (s)\n"
                   "r15 = smax(r15, r13)\n"
                   "[r0+0] = r15\n"
                   "r0 += 4\n"
                   "if (--r12 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(bp), "+r"(lp)
                   : "r"(f), "r"(d), "r"(lo), "r"(v)
                   : "memory", "r14", "r15", "r4", "r5", "r6", "r7", "r8", "r9");
  }
  b->lp = lp;
  b->bp = bp;
}
/* two passes a sample at damping 65534, the high-passes added */
GC_INLINE void dra_high2(gc_dr_svf *b, int32_t *x, unsigned n) {
  DRA_R(int32_t *, p, "r0") = x;
  DRA_R(int32_t, bp, "r1") = b->bp;
  DRA_R(int32_t, lp, "r2") = b->lp;
  DRA_R(int32_t, f, "r3") = b->f * 32768;
  DRA_R(int32_t, lo, "r10") = -32767;
  DRA_R(int32_t, d, "r11") = 65534 << 15;
  DRA_R(uint32_t, k, "r12") = n / 2u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r1 << 2 #\n"
                   "r4 = [r0+0]\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7\n"
                   "r14 = r14 - r2\n"
                   "r13 = r14\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7 #\n"
                   "r4 = [r0+4]\n"
                   "r14 = r14 - r2\n"
                   "r13 += r14\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "[r0+0] = r13\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7\n"
                   "r14 = r14 - r2\n"
                   "r13 = r14\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7\n"
                   "r14 = r14 - r2\n"
                   "r13 += r14\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "[r0+4] = r13\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r0 += 8\n"
                   "if (--r12 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(bp), "+r"(lp)
                   : "r"(f), "r"(d), "r"(lo)
                   : "memory", "r13", "r14", "r4", "r5", "r6", "r7", "r8", "r9");
  }
  k = n % 2u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r1 << 2 #\n"
                   "r4 = [r0+0]\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7\n"
                   "r14 = r14 - r2\n"
                   "r13 = r14\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r4 - r7\n"
                   "r14 = r14 - r2\n"
                   "r13 += r14\n"
                   "r14 = r14 << 2\n"
                   "r7_r6 = r14 * r3 (s)\n"
                   "[r0+0] = r13\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r0 += 4\n"
                   "if (--r12 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(bp), "+r"(lp)
                   : "r"(f), "r"(d), "r"(lo)
                   : "memory", "r13", "r14", "r4", "r5", "r6", "r7", "r8", "r9");
  }
  b->lp = lp;
  b->bp = bp;
}
/* o += (bp * g) >> 15 of a ringing snare body */
GC_INLINE void dra_body(gc_dr_svf *b, int32_t *o, int32_t fr, int32_t gain, unsigned n) {
  DRA_R(int32_t *, p, "r0") = o;
  DRA_R(int32_t, bp, "r1") = b->bp;
  DRA_R(int32_t, lp, "r2") = b->lp;
  DRA_R(int32_t, f, "r3") = fr * 32768;
  DRA_R(int32_t, lo, "r10") = -32767;
  DRA_R(int32_t, d, "r11") = (int32_t)((uint32_t)b->damp << 15);
  DRA_R(int32_t, g, "r12") = gain;
  DRA_R(int32_t, m, "r13") = -f;
  DRA_R(uint32_t, k, "r15") = n / 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r1 << 2 #\n"
                   "r4 = [r0+0]\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r7 += r2\n"
                   "r7 = r7 << 2\n"
                   "r7_r6 = r7 * r13 (s)\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r5 = r1 << 2\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r1 * r12\n"
                   "r7 += r2\n"
                   "r7 = r7 << 2\n"
                   "r7_r6 = r7 * r13 (s)\n"
                   "r14 = r14 >>> 15\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r4 += r14\n"
                   "r5 = r1 << 2 #\n"
                   "[r0+0] = r4\n"
                   "r9_r8 = r5 * r3 (s) #\n"
                   "r4 = [r0+4]\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r1 * r12\n"
                   "r7 += r2\n"
                   "r7 = r7 << 2\n"
                   "r7_r6 = r7 * r13 (s)\n"
                   "r14 = r14 >>> 15\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r4 += r14\n"
                   "r5 = r1 << 2 #\n"
                   "[r0+4] = r4\n"
                   "r9_r8 = r5 * r3 (s) #\n"
                   "r4 = [r0+8]\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r14 = r1 * r12\n"
                   "r7 += r2\n"
                   "r7 = r7 << 2\n"
                   "r7_r6 = r7 * r13 (s)\n"
                   "r14 = r14 >>> 15\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r4 += r14\n"
                   "r14 = r1 * r12 #\n"
                   "[r0+8] = r4\n"
                   "r4 = [r0+12]\n"
                   "r14 = r14 >>> 15\n"
                   "r4 += r14\n"
                   "r0 += 16 #\n"
                   "[r0+12] = r4\n"
                   "if (--r15 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(bp), "+r"(lp)
                   : "r"(f), "r"(d), "r"(lo), "r"(g), "r"(m)
                   : "memory", "r14", "r4", "r5", "r6", "r7", "r8", "r9");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r1 << 2 #\n"
                   "r4 = [r0+0]\n"
                   "r9_r8 = r5 * r3 (s)\n"
                   "r7_r6 = r5 * r11 (s)\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r7 += r2\n"
                   "r7 = r7 << 2\n"
                   "r7_r6 = r7 * r13 (s)\n"
                   "r1 += r7\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r14 = r1 * r12\n"
                   "r14 = r14 >>> 15\n"
                   "r4 += r14\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r4\n"
                   "if (--r15 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(bp), "+r"(lp)
                   : "r"(f), "r"(d), "r"(lo), "r"(g), "r"(m)
                   : "memory", "r14", "r4", "r5", "r6", "r7", "r8", "r9");
  }
  b->lp = lp;
  b->bp = bp;
}
/* o += ((bp + (x >> 4)) * g) >> 15 of a body under the pulses x */
GC_INLINE void dra_hit(gc_dr_svf *b, int32_t *o, const int32_t *x, int32_t fr, int32_t gain, unsigned n) {
  DRA_R(int32_t *, p, "r0") = o;
  DRA_R(const int32_t *, y, "r1") = x;
  DRA_R(int32_t, lo, "r10") = -32767;
  DRA_R(int32_t, d, "r11") = (int32_t)((uint32_t)b->damp << 15);
  DRA_R(int32_t, g, "r12") = gain;
  DRA_R(int32_t, f, "r13") = fr * 32768;
  DRA_R(int32_t, bp, "r14") = b->bp;
  DRA_R(int32_t, lp, "r15") = b->lp;
  DRA_R(uint32_t, k, "r5") = n / 2u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = r14 << 2 #\n"
                   "r2 = [r1+0]\n"
                   "r9_r8 = r4 * r13 (s) #\n"
                   "r3 = [r0+0]\n"
                   "r7_r6 = r4 * r11 (s)\n"
                   "r15 += r9\n"
                   "r15 = sat16(r15) (s)\n"
                   "r15 = smax(r15, r10)\n"
                   "r7 = r2 - r7\n"
                   "r7 = r7 - r15\n"
                   "r7 = r7 << 2\n"
                   "r7_r6 = r7 * r13 (s)\n"
                   "r2 = r2 >>> 4\n"
                   "r14 += r7\n"
                   "r14 = sat16(r14) (s)\n"
                   "r14 = smax(r14, r10)\n"
                   "r2 += r14\n"
                   "r2 = r2 * r12\n"
                   "r4 = r14 << 2\n"
                   "r2 = r2 >>> 15\n"
                   "r3 += r2 #\n"
                   "r2 = [r1+4]\n"
                   "r9_r8 = r4 * r13 (s) #\n"
                   "[r0+0] = r3\n"
                   "r7_r6 = r4 * r11 (s) #\n"
                   "r3 = [r0+4]\n"
                   "r15 += r9\n"
                   "r15 = sat16(r15) (s)\n"
                   "r15 = smax(r15, r10)\n"
                   "r7 = r2 - r7\n"
                   "r7 = r7 - r15\n"
                   "r7 = r7 << 2\n"
                   "r7_r6 = r7 * r13 (s)\n"
                   "r2 = r2 >>> 4\n"
                   "r14 += r7\n"
                   "r14 = sat16(r14) (s)\n"
                   "r14 = smax(r14, r10)\n"
                   "r1 += 8\n"
                   "r2 += r14\n"
                   "r2 = r2 * r12\n"
                   "r2 = r2 >>> 15\n"
                   "r3 += r2\n"
                   "r0 += 8 #\n"
                   "[r0+4] = r3\n"
                   "if (--r5 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(y), "+r"(bp), "+r"(lp)
                   : "r"(f), "r"(d), "r"(lo), "r"(g)
                   : "memory", "r2", "r3", "r4", "r6", "r7", "r8", "r9");
  }
  k = n % 2u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = r14 << 2 #\n"
                   "r2 = [r1+0]\n"
                   "r9_r8 = r4 * r13 (s) #\n"
                   "r3 = [r0+0]\n"
                   "r7_r6 = r4 * r11 (s)\n"
                   "r15 += r9\n"
                   "r15 = sat16(r15) (s)\n"
                   "r15 = smax(r15, r10)\n"
                   "r7 = r2 - r7\n"
                   "r7 = r7 - r15\n"
                   "r7 = r7 << 2\n"
                   "r7_r6 = r7 * r13 (s)\n"
                   "r2 = r2 >>> 4\n"
                   "r14 += r7\n"
                   "r14 = sat16(r14) (s)\n"
                   "r14 = smax(r14, r10)\n"
                   "r1 += 4\n"
                   "r2 += r14\n"
                   "r2 = r2 * r12\n"
                   "r2 = r2 >>> 15\n"
                   "r3 += r2\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r3\n"
                   "if (--r5 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(y), "+r"(bp), "+r"(lp)
                   : "r"(f), "r"(d), "r"(lo), "r"(g)
                   : "memory", "r2", "r3", "r4", "r6", "r7", "r8", "r9");
  }
  b->lp = lp;
  b->bp = bp;
}
/* dr_kick_ring: the punch moves f and damp every sample */
GC_INLINE int32_t dra_ring(gc_dr_svf *b, int32_t *o, int32_t out, int32_t fr, int32_t punch, int32_t lpk, unsigned n) {
  DRA_R(int32_t *, p, "r0") = o;
  DRA_R(int32_t, y, "r1") = out;
  DRA_R(int32_t, lp, "r2") = b->lp;
  DRA_R(int32_t, lo, "r10") = -32767;
  DRA_R(int32_t, f, "r11") = fr;
  DRA_R(int32_t, pu, "r12") = punch;
  DRA_R(int32_t, d, "r13") = b->damp - 256;
  DRA_R(int32_t, lk, "r14") = lpk;
  DRA_R(int32_t, bp, "r15") = b->bp;
  DRA_R(uint32_t, k, "r3") = n / 2u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = r2\n"
                   "ifs (r2 <= 4096) {\n"
                   "r4 = 2048\n"
                   "}\n"
                   "r5 = r4 >> 4\n"
                   "r5 = r5 * r12\n"
                   "r4 = r4 >> 3\n"
                   "r5 = r5 >> 9\n"
                   "r5 += r11\n"
                   "r8 = r15 << 2\n"
                   "r5 = r5 << 15\n"
                   "r9_r8 = r8 * r5 (s)\n"
                   "r4 += r13\n"
                   "r2 += r9\n"
                   "r7 = r4 * r15\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r7 = r7 >>> 15\n"
                   "r7 += r2\n"
                   "r7 = 0 - r7\n"
                   "r4 = r2\n"
                   "r7 = r7 << 2\n"
                   "r7_r6 = r7 * r5 (s)\n"
                   "ifs (r2 <= 4096) {\n"
                   "r4 = 2048\n"
                   "}\n"
                   "r5 = r4 >> 4\n"
                   "r5 = r5 * r12\n"
                   "r15 += r7\n"
                   "r5 = r5 >> 9\n"
                   "r5 += r11\n"
                   "r15 = sat16(r15) (s)\n"
                   "r5 = r5 << 15\n"
                   "r15 = smax(r15, r10)\n"
                   "r4 = r4 >> 3\n"
                   "r8 = r15 << 2\n"
                   "r4 += r13\n"
                   "r7 = r4 * r15\n"
                   "r9_r8 = r8 * r5 (s)\n"
                   "r7 = r7 >>> 15\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r6 = r15 - r1\n"
                   "r6 = r6 * r14\n"
                   "r7 += r2\n"
                   "r7 = 0 - r7\n"
                   "r7 = r7 << 2\n"
                   "r6 = r6 >>> 13\n"
                   "r1 += r6\n"
                   "r7_r6 = r7 * r5 (s) #\n"
                   "[r0+0] = r1\n"
                   "r15 += r7\n"
                   "r15 = sat16(r15) (s)\n"
                   "r15 = smax(r15, r10)\n"
                   "r6 = r15 - r1\n"
                   "r6 = r6 * r14\n"
                   "r6 = r6 >>> 13\n"
                   "r1 += r6\n"
                   "r0 += 8 #\n"
                   "[r0+4] = r1\n"
                   "if (--r3 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(y), "+r"(lp), "+r"(bp)
                   : "r"(lo), "r"(f), "r"(pu), "r"(d), "r"(lk)
                   : "memory", "r4", "r5", "r6", "r7", "r8", "r9");
  }
  k = n % 2u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = r2\n"
                   "ifs (r2 <= 4096) {\n"
                   "r4 = 2048\n"
                   "}\n"
                   "r5 = r4 >> 4\n"
                   "r5 = r5 * r12\n"
                   "r8 = r15 << 2\n"
                   "r5 = r5 >> 9\n"
                   "r5 += r11\n"
                   "r5 = r5 << 15\n"
                   "r9_r8 = r8 * r5 (s)\n"
                   "r4 = r4 >> 3\n"
                   "r4 += r13\n"
                   "r7 = r4 * r15\n"
                   "r2 += r9\n"
                   "r2 = sat16(r2) (s)\n"
                   "r2 = smax(r2, r10)\n"
                   "r7 = r7 >>> 15\n"
                   "r7 += r2\n"
                   "r7 = 0 - r7\n"
                   "r7 = r7 << 2\n"
                   "r7_r6 = r7 * r5 (s)\n"
                   "r15 += r7\n"
                   "r15 = sat16(r15) (s)\n"
                   "r15 = smax(r15, r10)\n"
                   "r6 = r15 - r1\n"
                   "r6 = r6 * r14\n"
                   "r6 = r6 >>> 13\n"
                   "r1 += r6\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r1\n"
                   "if (--r3 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(y), "+r"(lp), "+r"(bp)
                   : "r"(lo), "r"(f), "r"(pu), "r"(d), "r"(lk)
                   : "memory", "r4", "r5", "r6", "r7", "r8", "r9");
  }
  b->lp = lp;
  b->bp = bp;
  return y;
}
/* the hat's low-pass and gain */
GC_INLINE int32_t dra_hat_out(int32_t *x, int32_t lpi, int32_t gain, unsigned n) {
  DRA_R(int32_t *, p, "r0") = x;
  DRA_R(int32_t, lp, "r1") = lpi;
  DRA_R(int32_t, g, "r2") = gain;
  DRA_R(int32_t, lo, "r10") = -32767;
  DRA_R(uint32_t, k, "r8") = n / 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = [r0+0]\n"
                   "r4 += r4 #\n"
                   "r6 = [r0+4]\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r6 += r6\n"
                   "r4 = r4 - r1\n"
                   "r5 = r4 + r4\n"
                   "r6 = sat16(r6) (s)\n"
                   "r4 += r5\n"
                   "r6 = smax(r6, r10)\n"
                   "r4 = r4 >>> 2\n"
                   "r1 += r4 #\n"
                   "r4 = [r0+8]\n"
                   "r6 = r6 - r1\n"
                   "r7 = r6 + r6\n"
                   "r5 = r1 * r2\n"
                   "r6 += r7\n"
                   "r4 += r4\n"
                   "r4 = sat16(r4) (s)\n"
                   "r6 = r6 >>> 2\n"
                   "r5 = r5 >>> 12\n"
                   "r5 = sat16(r5) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r5 = smax(r5, r10)\n"
                   "r1 += r6 #\n"
                   "r6 = [r0+12]\n"
                   "r7 = r1 * r2 #\n"
                   "[r0+0] = r5\n"
                   "r4 = r4 - r1\n"
                   "r7 = r7 >>> 12\n"
                   "r5 = r4 + r4\n"
                   "r6 += r6\n"
                   "r7 = sat16(r7) (s)\n"
                   "r4 += r5\n"
                   "r4 = r4 >>> 2\n"
                   "r1 += r4\n"
                   "r6 = sat16(r6) (s)\n"
                   "r6 = smax(r6, r10)\n"
                   "r7 = smax(r7, r10)\n"
                   "r6 = r6 - r1\n"
                   "r5 = r1 * r2 #\n"
                   "[r0+4] = r7\n"
                   "r7 = r6 + r6\n"
                   "r6 += r7\n"
                   "r6 = r6 >>> 2\n"
                   "r1 += r6\n"
                   "r7 = r1 * r2\n"
                   "r5 = r5 >>> 12\n"
                   "r7 = r7 >>> 12\n"
                   "r7 = sat16(r7) (s)\n"
                   "r7 = smax(r7, r10)\n"
                   "r5 = sat16(r5) (s)\n"
                   "r5 = smax(r5, r10) #\n"
                   "[r0+12] = r7\n"
                   "r0 += 16 #\n"
                   "[r0+8] = r5\n"
                   "if (--r8 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(lp)
                   : "r"(g), "r"(lo)
                   : "memory", "r4", "r5", "r6", "r7");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = [r0+0]\n"
                   "r4 += r4\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r4 = r4 - r1\n"
                   "r5 = r4 + r4\n"
                   "r4 += r5\n"
                   "r4 = r4 >>> 2\n"
                   "r1 += r4\n"
                   "r5 = r1 * r2\n"
                   "r5 = r5 >>> 12\n"
                   "r5 = sat16(r5) (s)\n"
                   "r5 = smax(r5, r10)\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r5\n"
                   "if (--r8 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(lp)
                   : "r"(g), "r"(lo)
                   : "memory", "r4", "r5");
  }
  return lp;
}
/* the hat's VCA: x = clip((e >> 17) * x >> 14), e = mulh(e, ed) */
GC_INLINE uint32_t dra_vca(int32_t *x, uint32_t env, uint32_t ed, unsigned n) {
  DRA_R(int32_t *, p, "r0") = x;
  DRA_R(uint32_t, d, "r2") = ed;
  DRA_R(uint32_t, e, "r7") = env;
  DRA_R(int32_t, lo, "r10") = -32767;
  DRA_R(uint32_t, k, "r8") = n / 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r7 >> 17 #\n"
                   "r1 = [r0+4]\n"
                   "r7_r6 = r7 * r2 (u) #\n"
                   "r4 = [r0+0]\n"
                   "r4 = r4 * r5\n"
                   "r3 = r7 >> 17\n"
                   "r4 = r4 >>> 14\n"
                   "r4 = sat16(r4) (s)\n"
                   "r7_r6 = r7 * r2 (u)\n"
                   "r4 = smax(r4, r10)\n"
                   "r5 = r7 >> 17\n"
                   "r1 = r1 * r3 #\n"
                   "[r0+0] = r4\n"
                   "r7_r6 = r7 * r2 (u) #\n"
                   "r4 = [r0+8]\n"
                   "r1 = r1 >>> 14\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r3 = r7 >> 17\n"
                   "r7_r6 = r7 * r2 (u) #\n"
                   "[r0+4] = r1\n"
                   "r4 = r4 * r5 #\n"
                   "r1 = [r0+12]\n"
                   "r1 = r1 * r3\n"
                   "r4 = r4 >>> 14\n"
                   "r1 = r1 >>> 14\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10) #\n"
                   "[r0+12] = r1\n"
                   "r0 += 16 #\n"
                   "[r0+8] = r4\n"
                   "if (--r8 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(e)
                   : "r"(d), "r"(lo)
                   : "memory", "r1", "r3", "r4", "r5", "r6");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r7 >> 17 #\n"
                   "r4 = [r0+0]\n"
                   "r4 = r4 * r5\n"
                   "r7_r6 = r7 * r2 (u)\n"
                   "r4 = r4 >>> 14\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r4\n"
                   "if (--r8 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(e)
                   : "r"(d), "r"(lo)
                   : "memory", "r4", "r5", "r6");
  }
  return e;
}
/* the open hat's: the level falls to 0.3 on a parabola, kk = the samples left of it */
GC_INLINE uint32_t dra_chick(int32_t *x, uint32_t env, uint32_t ed, int32_t kk, unsigned n) {
  DRA_R(int32_t *, p, "r0") = x;
  DRA_R(uint32_t, d, "r2") = ed;
  DRA_R(uint32_t, e, "r7") = env;
  DRA_R(int32_t, j, "r8") = kk;
  DRA_R(uint32_t, c, "r9") = 85620u;
  DRA_R(int32_t, lo, "r10") = -32767;
  DRA_R(int32_t, a, "r11") = 9830;
  DRA_R(int32_t, z, "r12") = 0;
  DRA_R(uint32_t, k, "r13") = n / 2u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r8 * r8 #\n"
                   "r4 = [r0+0]\n"
                   "r8 += -1 #\n"
                   "r1 = [r0+4]\n"
                   "r8 = smax(r8, r12)\n"
                   "r5 = r5 >> 4\n"
                   "r3 = r8 * r8\n"
                   "r5 = r5 * r9\n"
                   "r3 = r3 >> 4\n"
                   "r14 = r7 >> 17\n"
                   "r7_r6 = r7 * r2 (u)\n"
                   "r5 = r5 >> 16\n"
                   "r15 = r7 >> 17\n"
                   "r3 = r3 * r9\n"
                   "r5 += r11\n"
                   "r5 = r5 * r14\n"
                   "r3 = r3 >> 16\n"
                   "r5 = r5 >>> 15\n"
                   "r3 += r11\n"
                   "r4 = r4 * r5\n"
                   "r3 = r3 * r15\n"
                   "r4 = r4 >>> 14\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r3 = r3 >>> 15\n"
                   "r1 = r1 * r3 #\n"
                   "[r0+0] = r4\n"
                   "r8 += -1\n"
                   "r1 = r1 >>> 14\n"
                   "r1 = sat16(r1) (s)\n"
                   "r1 = smax(r1, r10)\n"
                   "r8 = smax(r8, r12)\n"
                   "r7_r6 = r7 * r2 (u) #\n"
                   "[r0+4] = r1\n"
                   "r0 += 8\n"
                   "if (--r13 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(e), "+r"(j)
                   : "r"(d), "r"(c), "r"(lo), "r"(a), "r"(z)
                   : "memory", "r1", "r14", "r15", "r3", "r4", "r5", "r6");
  }
  k = n % 2u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r5 = r8 * r8 #\n"
                   "r4 = [r0+0]\n"
                   "r14 = r7 >> 17\n"
                   "r5 = r5 >> 4\n"
                   "r5 = r5 * r9\n"
                   "r7_r6 = r7 * r2 (u)\n"
                   "r5 = r5 >> 16\n"
                   "r5 += r11\n"
                   "r5 = r5 * r14\n"
                   "r8 += -1\n"
                   "r5 = r5 >>> 15\n"
                   "r4 = r4 * r5\n"
                   "r8 = smax(r8, r12)\n"
                   "r4 = r4 >>> 14\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r4\n"
                   "if (--r13 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(e), "+r"(j)
                   : "r"(d), "r"(c), "r"(lo), "r"(a), "r"(z)
                   : "memory", "r14", "r4", "r5", "r6");
  }
  return e;
}
/* o += (((e >> 17) * snap >> 15) * x) >> 15 */
GC_INLINE uint32_t dra_noise(int32_t *o, const int32_t *x, uint32_t env, uint32_t ed, int32_t snap, unsigned n) {
  DRA_R(int32_t *, p, "r0") = o;
  DRA_R(const int32_t *, y, "r1") = x;
  DRA_R(uint32_t, d, "r2") = ed;
  DRA_R(uint32_t, e, "r7") = env;
  DRA_R(int32_t, s, "r8") = snap;
  DRA_R(uint32_t, k, "r12") = n / 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r9 = r7 >> 17 #\n"
                   "r4 = [r1+0]\n"
                   "r7_r6 = r7 * r2 (u) #\n"
                   "r5 = [r1+4]\n"
                   "r9 = r9 * r8 #\n"
                   "r3 = [r1+8]\n"
                   "r10 = r7 >> 17\n"
                   "r7_r6 = r7 * r2 (u)\n"
                   "r9 = r9 >>> 15\n"
                   "r9 = r9 * r4 #\n"
                   "r4 = [r0+0]\n"
                   "r11 = r7 >> 17\n"
                   "r9 = r9 >>> 15\n"
                   "r4 += r9\n"
                   "r10 = r10 * r8 #\n"
                   "[r0+0] = r4\n"
                   "r7_r6 = r7 * r2 (u) #\n"
                   "r4 = [r1+12]\n"
                   "r11 = r11 * r8\n"
                   "r9 = r7 >> 17\n"
                   "r9 = r9 * r8\n"
                   "r10 = r10 >>> 15\n"
                   "r9 = r9 >>> 15\n"
                   "r9 = r9 * r4 #\n"
                   "r4 = [r0+12]\n"
                   "r11 = r11 >>> 15\n"
                   "r11 = r11 * r3 #\n"
                   "r3 = [r0+8]\n"
                   "r10 = r10 * r5 #\n"
                   "r5 = [r0+4]\n"
                   "r11 = r11 >>> 15\n"
                   "r1 += 16\n"
                   "r9 = r9 >>> 15\n"
                   "r4 += r9\n"
                   "r10 = r10 >>> 15 #\n"
                   "[r0+12] = r4\n"
                   "r5 += r10\n"
                   "r3 += r11 #\n"
                   "[r0+4] = r5\n"
                   "r7_r6 = r7 * r2 (u) #\n"
                   "[r0+8] = r3\n"
                   "r0 += 16\n"
                   "if (--r12 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(y), "+r"(e)
                   : "r"(d), "r"(s)
                   : "memory", "r10", "r11", "r3", "r4", "r5", "r6", "r9");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r9 = r7 >> 17 #\n"
                   "r4 = [r1+0]\n"
                   "r9 = r9 * r8\n"
                   "r7_r6 = r7 * r2 (u)\n"
                   "r9 = r9 >>> 15\n"
                   "r9 = r9 * r4 #\n"
                   "r4 = [r0+0]\n"
                   "r1 += 4\n"
                   "r9 = r9 >>> 15\n"
                   "r4 += r9\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r4\n"
                   "if (--r12 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(y), "+r"(e)
                   : "r"(d), "r"(s)
                   : "memory", "r4", "r6", "r9");
  }
  return e;
}
/* o += (((x * 3 >> 3) + 12288 - o) * mix) >> 15 */
GC_INLINE void dra_hiss(int32_t *o, const int32_t *x, int32_t mix, unsigned n) {
  DRA_R(int32_t *, p, "r0") = o;
  DRA_R(const int32_t *, y, "r1") = x;
  DRA_R(int32_t, m, "r8") = mix;
  DRA_R(int32_t, h, "r9") = 12288;
  DRA_R(uint32_t, k, "r13") = n / 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r3 = [r1+0]\n"
                   "r10 = r3 + r3 #\n"
                   "r2 = [r0+0]\n"
                   "r3 += r10 #\n"
                   "r7 = [r1+8]\n"
                   "r3 = r3 >>> 3 #\n"
                   "r5 = [r1+4]\n"
                   "r3 += r9 #\n"
                   "r4 = [r0+4]\n"
                   "r3 = r3 - r2 #\n"
                   "r6 = [r0+8]\n"
                   "r3 = r3 * r8\n"
                   "r12 = r7 + r7\n"
                   "r3 = r3 >>> 15\n"
                   "r7 += r12\n"
                   "r7 = r7 >>> 3\n"
                   "r7 += r9\n"
                   "r7 = r7 - r6\n"
                   "r2 += r3 #\n"
                   "r3 = [r1+12]\n"
                   "r7 = r7 * r8 #\n"
                   "[r0+0] = r2\n"
                   "r10 = r3 + r3 #\n"
                   "r2 = [r0+12]\n"
                   "r3 += r10\n"
                   "r3 = r3 >>> 3\n"
                   "r3 += r9\n"
                   "r11 = r5 + r5\n"
                   "r5 += r11\n"
                   "r5 = r5 >>> 3\n"
                   "r3 = r3 - r2\n"
                   "r3 = r3 * r8\n"
                   "r5 += r9\n"
                   "r5 = r5 - r4\n"
                   "r3 = r3 >>> 15\n"
                   "r2 += r3\n"
                   "r5 = r5 * r8 #\n"
                   "[r0+12] = r2\n"
                   "r1 += 16\n"
                   "r5 = r5 >>> 15\n"
                   "r4 += r5\n"
                   "r7 = r7 >>> 15 #\n"
                   "[r0+4] = r4\n"
                   "r6 += r7\n"
                   "r0 += 16 #\n"
                   "[r0+8] = r6\n"
                   "if (--r13 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(y)
                   : "r"(m), "r"(h)
                   : "memory", "r10", "r11", "r12", "r2", "r3", "r4", "r5", "r6", "r7");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r1 += 4 #\n"
                   "r3 = [r1+0]\n"
                   "r10 = r3 + r3 #\n"
                   "r2 = [r0+0]\n"
                   "r3 += r10\n"
                   "r3 = r3 >>> 3\n"
                   "r3 += r9\n"
                   "r3 = r3 - r2\n"
                   "r3 = r3 * r8\n"
                   "r3 = r3 >>> 15\n"
                   "r2 += r3\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r2\n"
                   "if (--r13 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(y)
                   : "r"(m), "r"(h)
                   : "memory", "r10", "r2", "r3");
  }
}
/* a clap or shaker after its last burst: o = (o * (burst + (e >> 17))) >> 16 */
GC_INLINE uint32_t dra_tail(int32_t *o, uint32_t env, uint32_t ed, int32_t *burst, int32_t bdec, unsigned n) {
  DRA_R(int32_t *, p, "r0") = o;
  DRA_R(uint32_t, d, "r2") = ed;
  DRA_R(uint32_t, e, "r7") = env;
  DRA_R(int32_t, u, "r8") = *burst;
  DRA_R(int32_t, bd, "r9") = bdec;
  DRA_R(uint32_t, k, "r1") = n / 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r8 = r8 * r9 #\n"
                   "r4 = [r0+0]\n"
                   "r10 = r7 >> 17 #\n"
                   "r5 = [r0+4]\n"
                   "r7_r6 = r7 * r2 (u) #\n"
                   "r3 = [r0+8]\n"
                   "r8 = r8 >>> 12\n"
                   "r10 += r8\n"
                   "r11 = r7 >> 17\n"
                   "r8 = r8 * r9\n"
                   "r7_r6 = r7 * r2 (u)\n"
                   "r8 = r8 >>> 12\n"
                   "r11 += r8\n"
                   "r8 = r8 * r9\n"
                   "r12 = r7 >> 17\n"
                   "r4 = r4 * r10\n"
                   "r8 = r8 >>> 12\n"
                   "r12 += r8\n"
                   "r4 = r4 >>> 16\n"
                   "r7_r6 = r7 * r2 (u) #\n"
                   "[r0+0] = r4\n"
                   "r8 = r8 * r9 #\n"
                   "r4 = [r0+12]\n"
                   "r10 = r7 >> 17\n"
                   "r8 = r8 >>> 12\n"
                   "r5 = r5 * r11\n"
                   "r10 += r8\n"
                   "r4 = r4 * r10\n"
                   "r5 = r5 >>> 16\n"
                   "r3 = r3 * r12 #\n"
                   "[r0+4] = r5\n"
                   "r4 = r4 >>> 16\n"
                   "r3 = r3 >>> 16 #\n"
                   "[r0+12] = r4\n"
                   "r7_r6 = r7 * r2 (u) #\n"
                   "[r0+8] = r3\n"
                   "r0 += 16\n"
                   "if (--r1 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(e), "+r"(u)
                   : "r"(d), "r"(bd)
                   : "memory", "r10", "r11", "r12", "r3", "r4", "r5", "r6");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r8 = r8 * r9 #\n"
                   "r4 = [r0+0]\n"
                   "r10 = r7 >> 17\n"
                   "r8 = r8 >>> 12\n"
                   "r10 += r8\n"
                   "r4 = r4 * r10\n"
                   "r7_r6 = r7 * r2 (u)\n"
                   "r4 = r4 >>> 16\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r4\n"
                   "if (--r1 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(e), "+r"(u)
                   : "r"(d), "r"(bd)
                   : "memory", "r10", "r4", "r6");
  }
  *burst = u;
  return e;
}
/* the metallic source */
GC_INLINE void dra_metal(int32_t *o, uint32_t *ph, const uint32_t *inc, unsigned n) {
  DRA_R(int32_t *, p, "r0") = o;
  DRA_R(uint32_t, a, "r1") = ph[0];
  DRA_R(uint32_t, b, "r2") = ph[1];
  DRA_R(uint32_t, c, "r3") = ph[2];
  DRA_R(uint32_t, d, "r4") = ph[3];
  DRA_R(uint32_t, e, "r5") = ph[4];
  DRA_R(uint32_t, f, "r6") = ph[5];
  DRA_R(uint32_t, i0, "r8") = inc[0];
  DRA_R(uint32_t, i1, "r9") = inc[1];
  DRA_R(uint32_t, i2, "r10") = inc[2];
  DRA_R(uint32_t, i3, "r11") = inc[3];
  DRA_R(uint32_t, i4, "r12") = inc[4];
  DRA_R(uint32_t, i5, "r13") = inc[5];
  DRA_R(uint32_t, k, "r15") = n / 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r1 += r8\n"
                   "r2 += r9\n"
                   "r7 = r1 >> 31\n"
                   "r14 = r2 >> 31\n"
                   "r7 += r14\n"
                   "r3 += r10\n"
                   "r14 = r3 >> 31\n"
                   "r7 += r14\n"
                   "r4 += r11\n"
                   "r14 = r4 >> 31\n"
                   "r7 += r14\n"
                   "r5 += r12\n"
                   "r14 = r5 >> 31\n"
                   "r7 += r14\n"
                   "r6 += r13\n"
                   "r14 = r6 >> 31\n"
                   "r7 += r14\n"
                   "r7 = r7 << 12\n"
                   "r1 += r8 #\n"
                   "[r0+0] = r7\n"
                   "r2 += r9\n"
                   "r7 = r1 >> 31\n"
                   "r14 = r2 >> 31\n"
                   "r7 += r14\n"
                   "r3 += r10\n"
                   "r14 = r3 >> 31\n"
                   "r7 += r14\n"
                   "r4 += r11\n"
                   "r14 = r4 >> 31\n"
                   "r7 += r14\n"
                   "r5 += r12\n"
                   "r14 = r5 >> 31\n"
                   "r7 += r14\n"
                   "r6 += r13\n"
                   "r14 = r6 >> 31\n"
                   "r7 += r14\n"
                   "r7 = r7 << 12\n"
                   "r1 += r8 #\n"
                   "[r0+4] = r7\n"
                   "r2 += r9\n"
                   "r7 = r1 >> 31\n"
                   "r14 = r2 >> 31\n"
                   "r7 += r14\n"
                   "r3 += r10\n"
                   "r14 = r3 >> 31\n"
                   "r7 += r14\n"
                   "r4 += r11\n"
                   "r14 = r4 >> 31\n"
                   "r7 += r14\n"
                   "r5 += r12\n"
                   "r14 = r5 >> 31\n"
                   "r7 += r14\n"
                   "r6 += r13\n"
                   "r14 = r6 >> 31\n"
                   "r7 += r14\n"
                   "r7 = r7 << 12\n"
                   "r1 += r8 #\n"
                   "[r0+8] = r7\n"
                   "r2 += r9\n"
                   "r7 = r1 >> 31\n"
                   "r14 = r2 >> 31\n"
                   "r7 += r14\n"
                   "r3 += r10\n"
                   "r14 = r3 >> 31\n"
                   "r7 += r14\n"
                   "r4 += r11\n"
                   "r14 = r4 >> 31\n"
                   "r7 += r14\n"
                   "r5 += r12\n"
                   "r14 = r5 >> 31\n"
                   "r7 += r14\n"
                   "r6 += r13\n"
                   "r14 = r6 >> 31\n"
                   "r7 += r14\n"
                   "r7 = r7 << 12\n"
                   "r0 += 16 #\n"
                   "[r0+12] = r7\n"
                   "if (--r15 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(a), "+r"(b), "+r"(c), "+r"(d), "+r"(e), "+r"(f)
                   : "r"(i0), "r"(i1), "r"(i2), "r"(i3), "r"(i4), "r"(i5)
                   : "memory", "r14", "r7");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r1 += r8\n"
                   "r2 += r9\n"
                   "r7 = r1 >> 31\n"
                   "r14 = r2 >> 31\n"
                   "r7 += r14\n"
                   "r3 += r10\n"
                   "r14 = r3 >> 31\n"
                   "r7 += r14\n"
                   "r4 += r11\n"
                   "r14 = r4 >> 31\n"
                   "r7 += r14\n"
                   "r5 += r12\n"
                   "r14 = r5 >> 31\n"
                   "r7 += r14\n"
                   "r6 += r13\n"
                   "r14 = r6 >> 31\n"
                   "r7 += r14\n"
                   "r7 = r7 << 12\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r7\n"
                   "if (--r15 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(a), "+r"(b), "+r"(c), "+r"(d), "+r"(e), "+r"(f)
                   : "r"(i0), "r"(i1), "r"(i2), "r"(i3), "r"(i4), "r"(i5)
                   : "memory", "r14", "r7");
  }
  ph[0] = a;
  ph[1] = b;
  ph[2] = c;
  ph[3] = d;
  ph[4] = e;
  ph[5] = f;
}
/* dr_out and dr_level in one, at one Bright and one Level, where nothing can
 * leave S15 (dr_outl): returns the tilt */
GC_INLINE int32_t dra_outl(int32_t *o, int32_t tl, int32_t b, int32_t trim, int32_t gain, int32_t lev, unsigned n) {
  DRA_R(int32_t *, p, "r0") = o;
  DRA_R(int32_t, tilt, "r1") = tl;
  DRA_R(int32_t, h, "r2") = 32768;
  DRA_R(int32_t, m, "r8") = trim;
  DRA_R(int32_t, g, "r9") = gain;
  DRA_R(int32_t, lo, "r10") = -32767;
  DRA_R(int32_t, c, "r11") = b < 32768 ? b >> 4 : (b - 32768) >> 4;
  DRA_R(int32_t, l, "r12") = lev;
  DRA_R(uint32_t, k, "r13") = n / 4u;
  if (b < 32768) {
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = [r0+0]\n"
                   "r4 = r4 * r8 #\n"
                   "r6 = [r0+4]\n"
                   "r6 = r6 * r8 #\n"
                   "r3 = [r0+8]\n"
                   "r4 = r4 >>> 12\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r6 = r6 >>> 12\n"
                   "r5 = r4 - r1\n"
                   "r5 = r5 >>> 2\n"
                   "r1 += r5\n"
                   "r4 = r4 - r1\n"
                   "r4 = r4 * r11\n"
                   "r6 = sat16(r6) (s)\n"
                   "r4 = r4 >>> 11\n"
                   "r4 += r1\n"
                   "r4 = r4 * r9\n"
                   "r6 = smax(r6, r10)\n"
                   "r4 = r4 >>> 14\n"
                   "r4 = r4 * r12\n"
                   "r7 = r6 - r1\n"
                   "r5 = r4 >>> 16\n"
                   "r4 += r5\n"
                   "r7 = r7 >>> 2\n"
                   "r1 += r7\n"
                   "r4 += r2\n"
                   "r6 = r6 - r1\n"
                   "r4 = r4 >>> 16\n"
                   "r3 = r3 * r8 #\n"
                   "[r0+0] = r4\n"
                   "r6 = r6 * r11 #\n"
                   "r4 = [r0+12]\n"
                   "r3 = r3 >>> 12\n"
                   "r3 = sat16(r3) (s)\n"
                   "r3 = smax(r3, r10)\n"
                   "r6 = r6 >>> 11\n"
                   "r14 = r3 - r1\n"
                   "r14 = r14 >>> 2\n"
                   "r6 += r1\n"
                   "r1 += r14\n"
                   "r4 = r4 * r8\n"
                   "r3 = r3 - r1\n"
                   "r3 = r3 * r11\n"
                   "r4 = r4 >>> 12\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r3 = r3 >>> 11\n"
                   "r3 += r1\n"
                   "r5 = r4 - r1\n"
                   "r5 = r5 >>> 2\n"
                   "r1 += r5\n"
                   "r4 = r4 - r1\n"
                   "r4 = r4 * r11\n"
                   "r3 = r3 * r9\n"
                   "r6 = r6 * r9\n"
                   "r4 = r4 >>> 11\n"
                   "r4 += r1\n"
                   "r4 = r4 * r9\n"
                   "r6 = r6 >>> 14\n"
                   "r3 = r3 >>> 14\n"
                   "r4 = r4 >>> 14\n"
                   "r3 = r3 * r12\n"
                   "r4 = r4 * r12\n"
                   "r14 = r3 >>> 16\n"
                   "r3 += r14\n"
                   "r5 = r4 >>> 16\n"
                   "r3 += r2\n"
                   "r3 = r3 >>> 16\n"
                   "r6 = r6 * r12 #\n"
                   "[r0+8] = r3\n"
                   "r4 += r5\n"
                   "r4 += r2\n"
                   "r4 = r4 >>> 16\n"
                   "r7 = r6 >>> 16 #\n"
                   "[r0+12] = r4\n"
                   "r6 += r7\n"
                   "r6 += r2\n"
                   "r6 = r6 >>> 16\n"
                   "r0 += 16 #\n"
                   "[r0+4] = r6\n"
                   "if (--r13 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(tilt)
                   : "r"(h), "r"(m), "r"(g), "r"(lo), "r"(c), "r"(l)
                   : "memory", "r14", "r3", "r4", "r5", "r6", "r7");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = [r0+0]\n"
                   "r4 = r4 * r8\n"
                   "r4 = r4 >>> 12\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r5 = r4 - r1\n"
                   "r5 = r5 >>> 2\n"
                   "r1 += r5\n"
                   "r4 = r4 - r1\n"
                   "r4 = r4 * r11\n"
                   "r4 = r4 >>> 11\n"
                   "r4 += r1\n"
                   "r4 = r4 * r9\n"
                   "r4 = r4 >>> 14\n"
                   "r4 = r4 * r12\n"
                   "r5 = r4 >>> 16\n"
                   "r4 += r5\n"
                   "r4 += r2\n"
                   "r4 = r4 >>> 16\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r4\n"
                   "if (--r13 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(tilt)
                   : "r"(h), "r"(m), "r"(g), "r"(lo), "r"(c), "r"(l)
                   : "memory", "r4", "r5");
  }
  } else if (c) {
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = [r0+0]\n"
                   "r4 = r4 * r8 #\n"
                   "r6 = [r0+4]\n"
                   "r6 = r6 * r8 #\n"
                   "r3 = [r0+8]\n"
                   "r4 = r4 >>> 12\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r6 = r6 >>> 12\n"
                   "r5 = r4 - r1\n"
                   "r5 = r5 >>> 2\n"
                   "r1 += r5\n"
                   "r5 = r1 * r11\n"
                   "r6 = sat16(r6) (s)\n"
                   "r5 = r5 >>> 12\n"
                   "r4 = r4 - r5\n"
                   "r4 = r4 * r9\n"
                   "r6 = smax(r6, r10)\n"
                   "r4 = r4 >>> 14\n"
                   "r4 = r4 * r12\n"
                   "r7 = r6 - r1\n"
                   "r5 = r4 >>> 16\n"
                   "r4 += r5\n"
                   "r4 += r2\n"
                   "r4 = r4 >>> 16\n"
                   "r3 = r3 * r8 #\n"
                   "[r0+0] = r4\n"
                   "r7 = r7 >>> 2 #\n"
                   "r4 = [r0+12]\n"
                   "r3 = r3 >>> 12\n"
                   "r3 = sat16(r3) (s)\n"
                   "r3 = smax(r3, r10)\n"
                   "r1 += r7\n"
                   "r14 = r3 - r1\n"
                   "r14 = r14 >>> 2\n"
                   "r4 = r4 * r8\n"
                   "r7 = r1 * r11\n"
                   "r1 += r14\n"
                   "r4 = r4 >>> 12\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r14 = r1 * r11\n"
                   "r5 = r4 - r1\n"
                   "r14 = r14 >>> 12\n"
                   "r5 = r5 >>> 2\n"
                   "r1 += r5\n"
                   "r5 = r1 * r11\n"
                   "r3 = r3 - r14\n"
                   "r5 = r5 >>> 12\n"
                   "r4 = r4 - r5\n"
                   "r4 = r4 * r9\n"
                   "r7 = r7 >>> 12\n"
                   "r6 = r6 - r7\n"
                   "r6 = r6 * r9\n"
                   "r3 = r3 * r9\n"
                   "r6 = r6 >>> 14\n"
                   "r3 = r3 >>> 14\n"
                   "r6 = r6 * r12\n"
                   "r3 = r3 * r12\n"
                   "r7 = r6 >>> 16\n"
                   "r6 += r7\n"
                   "r4 = r4 >>> 14\n"
                   "r14 = r3 >>> 16\n"
                   "r3 += r14\n"
                   "r6 += r2\n"
                   "r6 = r6 >>> 16\n"
                   "r4 = r4 * r12 #\n"
                   "[r0+4] = r6\n"
                   "r3 += r2\n"
                   "r5 = r4 >>> 16\n"
                   "r4 += r5\n"
                   "r4 += r2\n"
                   "r4 = r4 >>> 16\n"
                   "r3 = r3 >>> 16 #\n"
                   "[r0+12] = r4\n"
                   "r0 += 16 #\n"
                   "[r0+8] = r3\n"
                   "if (--r13 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(tilt)
                   : "r"(h), "r"(m), "r"(g), "r"(lo), "r"(c), "r"(l)
                   : "memory", "r14", "r3", "r4", "r5", "r6", "r7");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = [r0+0]\n"
                   "r4 = r4 * r8\n"
                   "r4 = r4 >>> 12\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r5 = r4 - r1\n"
                   "r5 = r5 >>> 2\n"
                   "r1 += r5\n"
                   "r5 = r1 * r11\n"
                   "r5 = r5 >>> 12\n"
                   "r4 = r4 - r5\n"
                   "r4 = r4 * r9\n"
                   "r4 = r4 >>> 14\n"
                   "r4 = r4 * r12\n"
                   "r5 = r4 >>> 16\n"
                   "r4 += r5\n"
                   "r4 += r2\n"
                   "r4 = r4 >>> 16\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r4\n"
                   "if (--r13 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(tilt)
                   : "r"(h), "r"(m), "r"(g), "r"(lo), "r"(c), "r"(l)
                   : "memory", "r4", "r5");
  }
  } else {
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = [r0+0]\n"
                   "r4 = r4 * r8 #\n"
                   "r6 = [r0+4]\n"
                   "r6 = r6 * r8 #\n"
                   "r3 = [r0+8]\n"
                   "r4 = r4 >>> 12\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r6 = r6 >>> 12\n"
                   "r5 = r4 - r1\n"
                   "r5 = r5 >>> 2\n"
                   "r4 = r4 * r9\n"
                   "r6 = sat16(r6) (s)\n"
                   "r4 = r4 >>> 14\n"
                   "r4 = r4 * r12\n"
                   "r6 = smax(r6, r10)\n"
                   "r1 += r5\n"
                   "r5 = r4 >>> 16\n"
                   "r4 += r5\n"
                   "r4 += r2\n"
                   "r7 = r6 - r1\n"
                   "r4 = r4 >>> 16\n"
                   "r6 = r6 * r9 #\n"
                   "[r0+0] = r4\n"
                   "r3 = r3 * r8 #\n"
                   "r4 = [r0+12]\n"
                   "r4 = r4 * r8\n"
                   "r3 = r3 >>> 12\n"
                   "r3 = sat16(r3) (s)\n"
                   "r3 = smax(r3, r10)\n"
                   "r7 = r7 >>> 2\n"
                   "r1 += r7\n"
                   "r14 = r3 - r1\n"
                   "r3 = r3 * r9\n"
                   "r4 = r4 >>> 12\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r3 = r3 >>> 14\n"
                   "r14 = r14 >>> 2\n"
                   "r1 += r14\n"
                   "r5 = r4 - r1\n"
                   "r4 = r4 * r9\n"
                   "r6 = r6 >>> 14\n"
                   "r4 = r4 >>> 14\n"
                   "r6 = r6 * r12\n"
                   "r5 = r5 >>> 2\n"
                   "r1 += r5\n"
                   "r7 = r6 >>> 16\n"
                   "r6 += r7\n"
                   "r6 += r2\n"
                   "r6 = r6 >>> 16\n"
                   "r4 = r4 * r12 #\n"
                   "[r0+4] = r6\n"
                   "r3 = r3 * r12\n"
                   "r5 = r4 >>> 16\n"
                   "r14 = r3 >>> 16\n"
                   "r4 += r5\n"
                   "r3 += r14\n"
                   "r3 += r2\n"
                   "r3 = r3 >>> 16\n"
                   "r4 += r2 #\n"
                   "[r0+8] = r3\n"
                   "r4 = r4 >>> 16\n"
                   "r0 += 16 #\n"
                   "[r0+12] = r4\n"
                   "if (--r13 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(tilt)
                   : "r"(h), "r"(m), "r"(g), "r"(lo), "r"(c), "r"(l)
                   : "memory", "r14", "r3", "r4", "r5", "r6", "r7");
  }
  k = n % 4u;
  if (k) {
    __asm__ volatile("1:\n"
                   "r4 = [r0+0]\n"
                   "r4 = r4 * r8\n"
                   "r4 = r4 >>> 12\n"
                   "r4 = sat16(r4) (s)\n"
                   "r4 = smax(r4, r10)\n"
                   "r5 = r4 - r1\n"
                   "r4 = r4 * r9\n"
                   "r5 = r5 >>> 2\n"
                   "r4 = r4 >>> 14\n"
                   "r4 = r4 * r12\n"
                   "r1 += r5\n"
                   "r5 = r4 >>> 16\n"
                   "r4 += r5\n"
                   "r4 += r2\n"
                   "r4 = r4 >>> 16\n"
                   "r0 += 4 #\n"
                   "[r0+0] = r4\n"
                   "if (--r13 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p), "+r"(tilt)
                   : "r"(h), "r"(m), "r"(g), "r"(lo), "r"(c), "r"(l)
                   : "memory", "r4", "r5");
  }
  }
  return tilt;
}
/* n steps of an envelope */
GC_INLINE uint32_t dra_walk(uint32_t env, uint32_t ed, unsigned n) {
  DRA_R(uint32_t, d, "r2") = ed;
  DRA_R(uint32_t, k, "r3") = n;
  DRA_R(uint32_t, e, "r7") = env;
  __asm__ volatile("1:\nrep %0 {\nr7_r6 = r7 * r2 (u)\n}\nif (%0 != 0) goto 1b\n"
                   : "+r"(k), "+r"(e)
                   : "r"(d)
                   : "r6");
  return e;
}
GC_INLINE void dra_zero(int32_t *o, unsigned n) {
  DRA_R(int32_t *, p, "r0") = o;
  DRA_R(uint32_t, k, "r3") = n;
  DRA_R(int32_t, z, "r1") = 0;
  __asm__ volatile("1:\nrep %0 {\n[%1++=4] = %2\n}\nif (%0 != 0) goto 1b\n"
                   : "+r"(k), "+r"(p)
                   : "r"(z)
                   : "memory");
}
#endif /* GC_DRUM_PI32_H */

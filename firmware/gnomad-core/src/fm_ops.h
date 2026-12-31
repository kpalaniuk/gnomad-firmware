/* Gnomad FM: one block of the six operators on our G6 routes, driven by the
 * msfa operator kernel (third_party/msfa/adapted/msfa_kernel.h), op-major as
 * msfa's FmCore: every operator reads only earlier operators' outputs.
 * Shared by src/fm.c (the engine's block) and tests/msfa_ref (the bit-exact
 * comparison against upstream msfa), so the comparison exercises the
 * engine's own operator code.
 *
 * Requires gc_internal.h, the FM tables and msfa_kernel.h. */
#ifndef GC_FM_OPS_H
#define GC_FM_OPS_H

/* dst = operator output over one block: phase ph + in, running gain g
 * (msfa FmOpKernel `gain`), stepped by dg before use. */
GC_INLINE void fmc_run(int32_t *dst, const int32_t *in, uint32_t ph, uint32_t inc, int32_t g,
                       int32_t dg) {
  unsigned n = GC_FM_BLOCK;
  do {
    g += dg;
    *dst++ = msfa_mulq24(msfa_sin_lookup(ph + (uint32_t)*in++), g);
    ph += inc;
  } while (--n);
}
/* The same with the sum of two inputs. */
GC_INLINE void fmc_run2(int32_t *dst, const int32_t *in, const int32_t *in2, uint32_t ph,
                        uint32_t inc, int32_t g, int32_t dg) {
  unsigned n = GC_FM_BLOCK;
  do {
    g += dg;
    *dst++ = msfa_mulq24(msfa_sin_lookup(ph + (uint32_t)*in++ + (uint32_t)*in2++), g);
    ph += inc;
  } while (--n);
}
/* The same without an input (msfa compute_pure). */
GC_INLINE void fmc_pure(int32_t *dst, uint32_t ph, uint32_t inc, int32_t g, int32_t dg) {
  unsigned n = GC_FM_BLOCK;
  do {
    g += dg;
    *dst++ = msfa_mulq24(msfa_sin_lookup(ph), g);
    ph += inc;
  } while (--n);
}
/* The feedback operator (msfa compute_fb): fbm is the Q32 multiplier; in may
 * be 0. */
GC_INLINE void fmc_run_fb(int32_t *dst, const int32_t *in, gc_fm_state *s, uint32_t ph,
                          uint32_t inc, int32_t g, int32_t dg, uint64_t fbm) {
  int32_t y0 = s->fb0, y1 = s->fb1;
  unsigned n = GC_FM_BLOCK;
  do {
    int32_t f = msfa_fb_in(y0, y1, fbm);
    if (in) {
      f += *in++;
    }
    g += dg;
    y0 = y1;
    y1 = msfa_mulq24(msfa_sin_lookup(ph + (uint32_t)f), g);
    *dst++ = y1;
    ph += inc;
  } while (--n);
  s->fb0 = y0;
  s->fb1 = y1;
}
/* A gain: G(2^(x/2^24) in Q24, lev). */
GC_INLINE int32_t fmc_gain(int32_t x, uint32_t lev) {
  return (int32_t)gc_Gw((uint32_t)msfa_exp2_lookup(x), gc_g32(lev));
}
/* S15(R(R(x,512),ncar)) of the Q24 sum x of the nc computed carriers: ncar is
 * 1, 2 or 3 (fm_carr); R(.,3) = R(.*R(2^32,3),2^32), an odd factor, so never
 * a tie. */
GC_INLINE void fmc_blk(int16_t *b, const int32_t *const *car, unsigned nc, unsigned ncar) {
  unsigned k, i;
  for (k = 0; k < GC_FM_BLOCK; k++) {
    int32_t v = car[0][k];
    for (i = 1; i < nc; i++) {
      v += car[i][k];
    }
    v = gc_Rp2s(v, 9u);
    if (ncar == 2u) {
      v = gc_Rp2s(v, 1u);
    } else if (ncar == 3u) {
      v = gc_mulr(v, 1431655765);
    }
    b[k] = (int16_t)gc_S15i(v);
  }
}
/* The FM-1's processor has the same loops in assembly (fm_pi32.h). */
#if defined(__PI32V2__) && !defined(GC_C_ONLY)
#include "fm_pi32.h"
#define FM_KERNEL(f) fma_##f
#else
#define FM_KERNEL(f) fmc_##f
#endif

/* One operator's block into dst: phase ph and inc, gain g at its start and dg
 * its step; on: bit k set = operator k (an earlier one) was computed this
 * block, its output in out[k]. Every operator has at most two sources
 * (fm_in, latched in op.in). fbm: Q32 feedback multiplier when it is the
 * feedback operator (fb), whose history moves only when it is computed (msfa
 * fb_buf). */
GC_INLINE void fm_op(gc_fm_state *s, const gc_fm_op *o, int32_t (*out)[GC_FM_BLOCK], int32_t *dst,
                     uint32_t ph, uint32_t inc, int32_t g, int32_t dg, uint32_t on, uint32_t fb,
                     uint64_t fbm) {
  unsigned a = o->in & 7u, b = o->in >> 3, na = (on >> a) & 1u, nb = (on >> b) & 1u, k;
  if (!na) {
    a = b;
    na = nb;
    nb = 0;
  }
  if (fb) {
    const int32_t *x = na ? out[a] : 0;
    if (nb) { /* route 6 only: the sum of the two, in place of dst */
      for (k = 0; k < GC_FM_BLOCK; k++) {
        dst[k] = x[k] + out[b][k];
      }
      x = dst;
    }
    FM_KERNEL(run_fb)(dst, x, s, ph, inc, g, dg, fbm);
  } else if (!na) {
    FM_KERNEL(pure)(dst, ph, inc, g, dg);
  } else if (!nb) {
    FM_KERNEL(run)(dst, out[a], ph, inc, g, dg);
  } else {
    FM_KERNEL(run2)(dst, out[a], out[b], ph, inc, g, dg);
  }
}

#endif /* GC_FM_OPS_H */

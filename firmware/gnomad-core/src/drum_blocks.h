// Copyright 2013 Emilie Gillet.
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
// Gnomad drum building blocks: a C99 port of the integer state-variable
// filter, the pulse excitation and the six-square metallic source of the
// eurorack "peaks/drums" models (files svf.h, excitation.h, bass_drum.cc,
// snare_drum.cc, high_hat.cc, fm_drum.cc of github.com/pichenettes/eurorack
// at commit d8f473915232af74347762b6365202bfd26f73f6, MIT, header above).
//
// Changes made for the Gnomad sound core (2026-10-11), see PROVENANCE.md:
// classes became static inline C functions with new names; coefficients are
// computed per hit for 44.1 kHz (no upstream lookup table is copied; the
// cutoff and damping laws are evaluated by the engine); signed right shifts
// are arithmetic (asserted in gc_internal.h) and written dr_asr;
// the pulse delay counters are replaced by comparisons with the hit age; for
// noise/metal inputs the filter's f*hp product is split so it cannot leave
// int32 (dr_svf_w).
// The model topologies that use these blocks are in src/drums.c.
#ifndef GC_DRUM_BLOCKS_H
#define GC_DRUM_BLOCKS_H

#include "gc_internal.h"

#ifndef GC_DRUMS_ASM /* a loop's assembly twin (src/drum_pi32.h) where there is one */
#define GC_DRUMS_ASM(x)
#endif

/* Note-on helpers stay out of line: the firmware's target cost counts every
 * instruction of the engine's functions, so one copy beats six inlined. */
#if defined(__GNUC__) || defined(__clang__)
#define DR_NOINLINE __attribute__((noinline))
#else
#define DR_NOINLINE
#endif

/* floor(x / 2^s): the arithmetic right shift of the upstream code. */
GC_INLINE int32_t dr_asr(int32_t x, unsigned s) { return x >> s; }

/* CLIP of the upstream code: [-32767, 32767]. */
GC_INLINE int32_t dr_clip(int32_t x) {
  return x < -32767 ? -32767 : (x > 32767 ? 32767 : x);
}

/* One step of the upstream two-pole state-variable filter (Svf::Process):
 * notch = in - bp*damp; lp += f*bp; hp = notch - lp; bp += f*hp (Q15, both
 * states clipped). Returns the high-pass output; band and low pass are in
 * lp and bp. f and damp are passed in so callers can modulate them. The
 * product f*hp is formed in 64 bits (upstream's would overflow for noise and
 * metal inputs at high cutoffs; equal to it whenever that fits):
 * floor(f*hp/2^15) = floor((f*2^16)*(hp*2)/2^32), f < 2^15, |hp| < 2^19. */
GC_INLINE int32_t dr_svf(int32_t *lp, int32_t *bp, int32_t in, int32_t f, int32_t damp) {
  int32_t b = *bp, hp;
  *lp = dr_clip(*lp + dr_asr(f * b, 15));
  hp = in - dr_asr(b * damp, 15) - *lp;
  *bp = dr_clip(b + (int32_t)(((int64_t)(f * 65536) * (hp * 2)) >> 32));
  return hp;
}

/* The upstream filter's "punch": while the low-pass state is loud it raises
 * the frequency (a pitch sweep that follows the level) and the damping (a
 * faster initial decay). punch is the squared amount (0..255). */
GC_INLINE void dr_svf_punch(int32_t *lp, int32_t *bp, int32_t in, int32_t f, int32_t damp,
                            int32_t punch) {
  uint32_t ps = *lp > 4096 ? (uint32_t)*lp : 2048u;
  (void)dr_svf(lp, bp, in, f + (int32_t)((ps >> 4) * (uint32_t)punch >> 9),
               damp + (int32_t)((ps - 2048u) >> 3));
}

/* Excitation::Process with the level added on the trigger sample:
 * state = state * decay / 4096 (decay Q12, state >= 0). */
GC_INLINE int32_t dr_exc(int32_t state, int32_t decay) {
  return dr_asr(state * decay, 12);
}

/* The six square oscillators of the metallic source (HighHat::Process):
 * n sums of their sign bits, scaled by 4096 (0..24576). */
GC_HOT static void dr_metal(int32_t *o, uint32_t *ph, const uint32_t *inc, unsigned n) {
  uint32_t a = ph[0], b = ph[1], c = ph[2], d = ph[3], e = ph[4], f = ph[5];
  GC_DRUMS_ASM(dra_metal(o, ph, inc, n); return;)
  do {
    uint32_t k;
    a += inc[0];
    b += inc[1];
    c += inc[2];
    k = (a >> 31) + (b >> 31) + (c >> 31);
    d += inc[3];
    e += inc[4];
    f += inc[5];
    k += (d >> 31) + (e >> 31) + (f >> 31);
    *o++ = (int32_t)(k << 12);
  } while (--n);
  ph[0] = a;
  ph[1] = b;
  ph[2] = c;
  ph[3] = d;
  ph[4] = e;
  ph[5] = f;
}

#endif /* GC_DRUM_BLOCKS_H */

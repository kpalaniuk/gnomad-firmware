/* Gnomad VA, engine 0 (SPEC/10-va.md, revision 1.1.1).
 *
 * Band-limited oscillators are generated harmonic-limited wavetables (D08),
 * the public wavetable method of J. O. Smith, Spectral Audio Signal
 * Processing, "Wavetable Synthesis":
 * https://mail.dsprelated.com/freebooks/sasp/Wavetable_Synthesis.html
 * The low-pass is the twice-iterated Chamberlin state-variable recurrence of
 * SPEC/02; filter family identified by Lazzarini/Timoney 2021,
 * https://arxiv.org/abs/2111.05592 . All arithmetic is SPEC/02 integer. */
#include "gc_internal.h"
#define GC_TABLES_DEFINE_VA
#include "tables.h"
#if defined(__PI32V2__) && !defined(GC_C_ONLY)
#include "prims_pi32.h"
#endif

/* P0..P23 domains (P11 reserved; P22 Pitch envelope and P23 Motion depth
 * since revision 1.1.6, SPEC/CHANGES-1.1.6 C4). lo is signed, hi unsigned. */
/* Domains are generated with the waveform tables from SPEC/10. */

int gc_va_param_range(unsigned pid, int32_t *lo, int32_t *hi, int *sgn) {
  if (pid >= 24u || pid == 11u) {
    return 0; /* reserved: must stay zero */
  }
  *lo = va_lo[pid];
  *hi = va_hi[pid];
  *sgn = (pid == 10u || pid == 20u || pid == 22u);
  return 1;
}

/* Words that reach attached sounding voices: envelope times/sustain (latched
 * at next stage entry), Tune, Width, Blend, Sub, Noise, Cutoff, Resonance. */
int gc_va_param_live(unsigned pid) {
  return (pid >= 1u && pid <= 4u) || pid == 10u || pid == 13u ||
         (pid >= 15u && pid <= 19u);
}

/* Largest bank H=2^(i+1)-1 with H*inc <= floor(0.45*2^32), else H=1.
 * Shared with the Gnome excitation (SPEC/13 reuses the VA saw banks). */
uint8_t gc_saw_bank(uint8_t key, int32_t cents) {
  uint32_t inc = gc_cap_inc(gc_X(gc_note_inc[key], cents));
  uint8_t i = 6;
  while (i > 0 && (uint64_t)((2u << i) - 1u) * inc > GC_INC_CAP) {
    i--;
  }
  return i;
}

/* Motion depth: P23 cents, 0 = the 1.1 law of 25 cents (C4). */
static inline uint32_t va_depth(const uint16_t *p) {
  return p[23] ? (uint32_t)p[23] : 25u;
}

/* Bank limit must cover both oscillators: osc1 at tune+pitch env+wob, osc2
 * at tune+Detune+pitch env+wob. Use the maximum wobble (the Motion depth),
 * only positive Detune and only a positive Pitch envelope (its largest
 * offset is at full envelope). */
static int32_t va_bank_cents(int32_t tune, const uint16_t *p) {
  int32_t pe = gc_s16(p[22]);
  return tune + (p[14] > 0u ? (int32_t)p[14] : 0) + (pe > 0 ? pe : 0) +
         (int32_t)va_depth(p);
}

void gc_va_note_on(gc_core *c, gc_voice *v) {
  gc_va_state *s = &v->u.va;
  uint16_t hz;
  (void)c;
  /* Zero per-note state only. Do not clear the SVF coefficient cache and then
   * leave it empty: seed from patch Cutoff so the first rendered sample is
   * filtered at P18, not the 20 Hz clamp floor / F=0 silence path. */
  s->ph1 = 0;
  s->ph2 = 0;
  s->phs = 0;
  s->lfo = 0;
  s->svf[0] = 0;
  s->svf[1] = 0;
  gc_zero(&s->env, sizeof(s->env));

  hz = (uint16_t)gc_clamp32((int64_t)v->p[18], 20, 11000);
  s->cF = gc_svf_f(hz);
  s->inc1 = s->inc2 = 0;
  s->width = 0;
  s->spare = 0;
  gc_env_segment(&s->env, 65535u, gc_ms_frames(v->p[1]), GC_ENV_ATTACK);
  s->bank = gc_saw_bank(v->h.key, va_bank_cents(gc_s16(v->p[10]), v->p));
}

void gc_va_note_off(gc_voice *v) {
  gc_va_state *s = &v->u.va;
  if (s->env.stage != GC_ENV_RELEASE && s->env.stage != GC_ENV_IDLE) {
    gc_env_segment(&s->env, 0u, gc_ms_frames(v->p[4]), GC_ENV_RELEASE);
  }
}

/* Live Tune edit: H=min(H,H_new) so pitch moves never switch to a richer
 * bank mid-note (SPEC/10 N4). */
void gc_va_tune_edit(gc_voice *v, uint16_t raw_tune) {
  uint8_t b = gc_saw_bank(v->h.key, va_bank_cents(gc_s16(raw_tune), v->p));
  if (b < v->u.va.bank) {
    v->u.va.bank = b;
  }
}

uint16_t gc_va_amp(const gc_voice *v) { return gc_env_level(&v->u.va.env); }

/* Table lookup at length 2^bits: i=floor(p*N/2^32), u=(p*N) mod 2^32,
 * output L(T[i],T[(i+1) mod N],u,2^32). */
static int32_t va_table(const int16_t *t, uint32_t p, unsigned bits) {
  uint32_t i = p >> (32u - bits);
  uint32_t u = p << bits;
  int32_t a = t[i];
  int32_t b = t[(i + 1u) & ((1u << bits) - 1u)];
  return a + (int32_t)gc_Rp2((int64_t)(b - a) * (int64_t)u, 32u);
}

int32_t gc_saw_at(uint8_t bank, uint32_t p) {
  return va_table(gc_saw[bank], p, 8u);
}

/* n outputs of one oscillator; off is the pulse phase offset
 * R(width*2^32,65535). */
static void va_osc(int32_t *o, unsigned wave, uint8_t bank, uint32_t p, uint32_t inc, uint32_t off,
                   unsigned n) {
  if (wave == 0u) {
    gc_sin_block(o, p, inc, n);
  } else if (wave < 3u) {
    gc_tab_block(o, gc_saw[bank], 8u, p, inc, n);
    if (wave == 2u) { /* pulse: half the difference of two saws, S15 */
      int32_t b[GC_SUB];
      unsigned i;
      gc_tab_block(b, gc_saw[bank], 8u, p + off, inc, n);
      for (i = 0; i < n; i++) {
        o[i] = gc_clampi(gc_Rp2s(o[i] - b[i], 1u), -32768, 32767);
      }
    }
  } else {
    gc_tab_block(o, gc_tri[bank > 5u ? 5u : bank], 7u, p, inc, n);
  }
}

/* Trim of the source mix: R(x,3) = floor((x+1)/3), |x| < 2^18, as the high
 * word of a product; S15 holds because no input exceeds S16. */
GC_HOT static void va_third(int32_t *x, unsigned n) {
#if defined(__PI32V2__) && !defined(GC_C_ONLY)
  pra_third(x, n);
  return;
#endif
  do {
    *x = (int32_t)(((int64_t)*x * 0x55555556 + 2147483648LL) >> 32);
    x++;
  } while (--n);
}

/* Control tick: LFO, increments, pulse width (the cutoff follows once the
 * envelope of this frame is known). */
static void va_tick(gc_voice *v, uint32_t wobble) {
  gc_va_state *s = &v->u.va;
  const uint16_t *p = v->p;
  int32_t lfo = gc_sin32(s->lfo);
  /* R(depth*P6*sin,65535*32767); plus the Pitch envelope G(P22,env) */
  int32_t wob = gc_Rwk(va_depth(p), wobble, lfo) + gc_Gs(gc_s16(p[22]), gc_env_level(&s->env));
  int32_t tune = gc_s16(p[10]) + wob;
  uint32_t k = gc_note_inc[v->h.key];
  s->inc1 = gc_cap_inc(gc_X(k, tune));
  s->inc2 = p[14] ? gc_cap_inc(gc_X(k, tune + (int32_t)p[14])) : s->inc1;
  /* Width raw = clamp(P13+R(3*P6*sin32(lfo),20*32767),6554,58981) */
  s->width = (uint16_t)gc_clampi((int32_t)p[13] + gc_Rw3(wobble, lfo), 6554, 58981);
  /* P21 is next-note; the LFO phase advances GC_KRATE increments */
  s->lfo += (uint32_t)GC_KRATE * (uint32_t)GC_RK((int64_t)p[21] * 4294967296LL, 4410000u);
}

/* Cutoff coefficient from Bright and this frame's envelope level. */
static void va_cutoff(gc_voice *v, uint32_t bright, uint32_t env) {
  gc_va_state *s = &v->u.va;
  int32_t fc = gc_clampi(gc_Rp2s(2400 * ((int32_t)bright - 32768), 15u) +
                             gc_Gs(gc_s16(v->p[20]), env),
                         -4800, 4800);
  s->cF = gc_svf_f((uint32_t)gc_clamp32((int64_t)gc_X(v->p[18], fc), 20, 11000));
}

unsigned gc_va_block(gc_voice *v, const gc_ctl *q, int32_t *y, unsigned n, uint32_t *sat) {
  gc_va_state *s = &v->u.va;
  const uint16_t *p = v->p;
  unsigned k = 0;
  while (k < n) {
    int32_t a[GC_SUB], b[GC_SUB];
    uint16_t env[GC_SUB];
    uint32_t off, half;
    int tick;
    unsigned st = q->st, m = gc_kspan(&v->h, n - k, &tick);
    if (tick) {
      va_tick(v, q->c[2][k * st]);
    }
    m = gc_env_run(&s->env, p, env, m); /* shorter when the release ends */
    if (tick) {
      va_cutoff(v, q->c[1][k * st], env[0]);
    }
    off = gc_va_off(s->width);
    half = s->inc1 >> 1;
    va_osc(a, p[12], s->bank, s->ph1, s->inc1, off, m);
    if (p[15] != 0u) { /* L(o1,o2,P15,65535) */
      va_osc(b, p[12], s->bank, s->ph2, s->inc2, off, m);
      gc_blend_block(a, b, p[15], m);
    }
    if (p[16] != 0u) {
      gc_sin_block(b, s->phs, half, m);
      gc_addg_block(a, b, p[16], m);
    }
    gc_noise_block(p[17] ? b : 0, &v->h.rng, m); /* one draw per frame */
    if (p[17] != 0u) {
      gc_addg_block(a, b, p[17], m);
    }
    GC_FAR(va_third)(a, m);
    /* SVF, trim 3/1 (S18), then ADSR, velocity, Level, final S15. */
    gc_svf_block(s->svf, a, y + k, s->cF, gc_svf_q(p[19]), m, 1, sat);
    gc_amp_block(y + k, env, v->h.vel_gain, q->c[0] + k * st, st, m);
    s->ph1 += m * s->inc1;
    s->ph2 += m * s->inc2;
    s->phs += m * half;
    k += m;
    if (s->env.stage == GC_ENV_IDLE) {
      v->h.flags = 0; /* release complete: slot idle from the next sample */
      break;
    }
  }
  return k;
}
#ifdef GC_HOST_TEST
GC_ONE_FRAME(va)
#endif

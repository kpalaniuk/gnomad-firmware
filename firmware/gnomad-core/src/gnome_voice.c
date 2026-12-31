/* Gnome Voice, engine 3 (SPEC/13-gnome-voice.md, revision 2; CHANGES-1.1.7
 * adds the voice gestures P20..P27 and the Bright tilt, every one the 1.1
 * law at its default, so a 1.1 record renders bit-identically).
 *
 * Source/filter synthesis: a harmonic-limited saw (the VA banks) mixed with
 * noise, an amplitude "growl" at the subharmonic, and three parallel
 * two-pole resonators at interpolated formant anchors. The parallel-formant
 * method is the public one identified by the Oxford Phonetics IPOX lecture
 * "Parameter generation and synthesis" (Klatt 1980 identification),
 * https://www.phon.ox.ac.uk/files/IPOX_lectures/arch/synth.htm ; anchors and
 * every equation are SPEC/13's, all arithmetic is SPEC/02 integer. */
#include "gc_internal.h"
#define GC_TABLES_DEFINE_GNOME
#include "tables.h"
#if defined(__PI32V2__) && !defined(GC_C_ONLY)
#include "prims_pi32.h"
#define GC_GNOME_ASMS 1
#define GC_GNOME_ASM(x) x
#else
#define GC_GNOME_ASMS 0
#define GC_GNOME_ASM(x)
#endif

#define Q30 1073741824LL
#define SCOOP_FRAMES 1323u

int gc_gnome_param_range(unsigned pid, int32_t *lo, int32_t *hi, int *sgn) {
  if (pid >= GC_GNOME_WORDS || pid == 11u) {
    return 0; /* reserved: must stay zero */
  }
  *lo = gn_lo[pid];
  *hi = gn_hi[pid];
  *sgn = pid == 10u || pid == 13u || pid == 18u || pid == 22u;
  return 1;
}

/* Live words reaching attached voices (SPEC/13 Update column; SPEC/01 D07):
 * envelope times/sustain (latched at stage entry), Tune, Vowel, Size,
 * Breath, Growl, Smile, Aspiration, Softness. Motion rate, Scoop, Chatter
 * and the gesture words P20..P25 are next-note. */
int gc_gnome_param_live(unsigned pid) {
  return (pid >= 1u && pid <= 4u) || pid == 10u || (pid >= 12u && pid <= 15u) ||
         pid == 17u || pid == 26u || pid == 27u;
}

/* Syllables (P20, CHANGES-1.1.7 G1): start and end vowel of each, glided by
 * the gesture position, and its consonant flavour. The first five are the
 * plain vowels A E I O U (a 5-key cycle sings them), then seven glides. */
enum { GN_CB = 0, GN_CD = 1, GN_CK = 2 };
static const uint16_t gn_syl_v[12][2] = {
    {512, 512},  /* ah */ {768, 768},   /* eh */ {1024, 1024}, /* ee */
    {256, 256},  /* oh */ {0, 0},       /* oo */ {0, 512},     /* wa */
    {1024, 256}, /* yo */ {256, 1024},  /* oi */ {512, 1024},  /* ai */
    {512, 0},    /* ow */ {1024, 512},  /* ya */ {0, 768}};    /* we */
static const uint8_t gn_syl_c[12] = {GN_CD, GN_CB, GN_CD, GN_CK, GN_CB, GN_CB,
                                     GN_CD, GN_CB, GN_CK, GN_CD, GN_CK, GN_CB};
/* Consonant onsets (P24, G5): length L frames and floor(2^24/L). b and d
 * colour the excitation (so the vowel's formants shape them), k is a short
 * brighter burst after the formants. */
static const uint16_t gn_on_len[3] = {264u, 353u, 573u};
static const uint16_t gn_on_rcp[3] = {63550u, 47527u, 29279u};

#define GN_GLIDE_END 1048576u /* gesture position 2^20 = done */

/* Positive pitch excursion of a note above Tune: vibrato depth (P23, 0 = the
 * 1.1 law of 20 cents), a rising Scoop's start and a positive Bend's start. */
static int32_t gn_up_cents(const gc_voice *v) {
  int32_t scoop = gc_s16(v->p[18]), bend = gc_s16(v->p[22]);
  return (v->p[23] ? (int32_t)v->p[23] : 20) + (scoop > 0 ? scoop : 0) +
         (bend > 0 ? bend : 0);
}

/* Saw bank covering the vibrato, both signed Scoop endpoints and Bend. */
static uint8_t gn_bank(const gc_voice *v, int32_t tune) {
  return gc_saw_bank(v->h.key, tune + gn_up_cents(v));
}

void gc_gnome_note_on(gc_core *c, gc_voice *v) {
  gc_gnome_state *s = &v->u.gn;
  uint32_t n = v->p[20];
  (void)c;
  gc_zero(s, sizeof(*s));
  /* chatter=R(((voice_seed mod 65536)-32768)*P19,32768), PRNG not advanced. */
  s->chatter = (int16_t)gc_R(((int64_t)(v->h.rng & 0xffffu) - 32768) * v->p[19],
                             32768u);
  s->lfo_inc = (uint32_t)gc_R((int64_t)v->p[16] * 4294967296LL, 4410000u);
  s->ckey_v = 0xffffu; /* coefficient cache empty */
  s->bank = gn_bank(v, gc_s16(v->p[10]));
  s->pkey = INT16_MIN; /* increment cache empty */
  /* Syllable: P20 1..12 cycles the first P20 syllables by key (key mod P20),
   * 13..24 sings syllable P20-13 on every key, 0 none. */
  if (n >= 13u) {
    s->syl = (uint8_t)(n - 13u);
  } else if (n > 0u) {
    uint32_t k = v->h.key;
    while (k >= n) { /* key mod n, n <= 12: at most 127 subtractions */
      k -= n;
    }
    s->syl = (uint8_t)k;
  } else {
    s->syl = 0xffu;
  }
  gc_env_segment(&s->env, 65535u, gc_ms_frames(v->p[1]), GC_ENV_ATTACK);
}

void gc_gnome_note_off(gc_voice *v) {
  gc_gnome_state *s = &v->u.gn;
  if (s->env.stage != GC_ENV_RELEASE && s->env.stage != GC_ENV_IDLE) {
    gc_env_segment(&s->env, 0u, gc_ms_frames(v->p[4]), GC_ENV_RELEASE);
  }
}

/* Live Tune: never switch to a richer bank mid-note (as VA, SPEC/10 N4). */
void gc_gnome_tune_edit(gc_voice *v, uint16_t raw_tune) {
  uint8_t b = gn_bank(v, gc_s16(raw_tune));
  if (b < v->u.gn.bank) {
    v->u.gn.bank = b;
  }
}

uint16_t gc_gnome_amp(const gc_voice *v) { return gc_env_level(&v->u.gn.env); }

/* A live Size edit (P13) empties the vowel-keyed coefficient cache. */
void gc_gnome_live(gc_voice *v, unsigned pid) {
  if (pid == 13u) {
    v->u.gn.ckey_v = 0xffffu;
  }
}

/* floor(y/44100) for y < 2^32 without a division: estimate with
 * floor(2^32/44100)=97391 (never above the quotient), one correction. */
static uint32_t gn_fdiv44100(uint32_t y) {
  uint32_t q = (uint32_t)(((uint64_t)y * 97391u) >> 32);
  return q + ((y - q * 44100u) >= 44100u ? 1u : 0u);
}

/* Formant shift X(F,Size) clamped to 200..6000 Hz on the unsigned value
 * (no signed reinterpretation of the uint64 result). */
uint32_t gc_gnome_shift(uint32_t hz, int32_t size) {
  uint64_t f = gc_X(hz, size);
  return f < 200u ? 200u : (f > 6000u ? 6000u : (uint32_t)f);
}

/* Resonator coefficients for one effective vowel and Size (SPEC/13):
 * anchors interpolated by L(.,.,u,256), F shifted by X(F,Size) and clamped to
 * 200..6000 Hz, cq=Qsin(sin32(R(F*2^32,44100)+2^30)), a=R(2*Rq*cq,2^30) with
 * Rq=2^30-R(PIQ*B,44100); b=2^30-Rq and d=R(Rq*Rq,2^30) depend on the
 * integer bandwidth B only and are the generated gn_btab/gn_dtab[B-80]
 * (CHANGES-1.1.7 G6). Runs on cache misses in the render path, so every
 * rational is evaluated without a division:
 *  R(PIQ*B,44100) = B*floor(PIQ/44100) + floor((B*(PIQ mod 44100)+22050)/44100)
 *  R(F*2^32,44100) = F*97391 + floor((F*24196+22050)/44100), 2^32=44100*97391+24196
 *  Qsin(s)=R(s*2^30,32767) = sign(s)*(32769*|s| + (|s|>=16384)), 2^30=32767*32769+1
 * (tests/test_gnome.c checks each against gc_R over its whole domain). */
static void gn_coeffs(uint32_t vowel, int32_t size, int32_t *a, uint8_t *bwi) {
  uint32_t i = vowel >> 8, u = vowel & 255u, f;
  const uint16_t *r0, *r1;
  unsigned xs;
  uint32_t xe = gc_X_e(size, &xs); /* X(F,Size)=R(F*xe,2^xs), once for 3 F */
  if (i >= 4u) {
    i = 3u; /* vowel 1024: row 4 exactly, as L(row3,row4,256,256) */
    u = 256u;
  }
  r0 = gn_anchor + 6u * i;
  r1 = r0 + 6;
  for (f = 0; f < 3u; f++) {
    /* anchors are small: L(.,.,u,256) in 32 bits */
    int32_t hz = r0[f] + gc_Rp2s((r1[f] - r0[f]) * (int32_t)u, 8u);
    int32_t bw = r0[3u + f] + gc_Rp2s((r1[3u + f] - r0[3u + f]) * (int32_t)u, 8u);
    uint64_t fx = ((uint64_t)(uint32_t)hz * xe + ((uint64_t)1 << (xs - 1u))) >> xs;
    uint32_t fs = fx < 200u ? 200u : (fx > 6000u ? 6000u : (uint32_t)fx);
    /* 0 < rq <= 2^30 and |cq| <= 2^30: int32 operands, 32x32 products */
    int32_t rq = (int32_t)(Q30 - gn_btab[bw - 80]);
    uint32_t ph = fs * 97391u + gn_fdiv44100(fs * 24196u + 22050u) + 0x40000000u;
    int32_t cq = (int32_t)gc_qsin30(gc_sin32i(ph));
    a[f] = (int32_t)gc_Rp2(2 * ((int64_t)rq * cq), 30u);
    bwi[f] = (uint8_t)(bw - 80);
  }
}

void gc_gnome_bd(uint8_t bwi, int32_t *b, int32_t *d) {
  *b = gn_btab[bwi];
  *d = gn_dtab[bwi];
}

void gc_gnome_coeffs(uint32_t vowel, int32_t size, int32_t *a, int32_t *d,
                     int32_t *b) {
  uint8_t bw[3];
  unsigned f;
  gn_coeffs(vowel, size, a, bw);
  for (f = 0; f < 3u; f++) {
    b[f] = gn_btab[bw[f]];
    d[f] = gn_dtab[bw[f]];
  }
}

/* Scoop L(P18,0,age,1323), age=min(t,1323): with a=|P18| <= 200 the B18
 * stepper's carry count is floor((661+age*a)/1323), and floor(y/1323) =
 * (y*3246385)>>32 exactly for y < 2^19 (test gnome_exact_render_math). */
int32_t gc_gnome_scoop(int32_t sc, uint32_t t) {
  uint32_t age = t < SCOOP_FRAMES ? t : SCOOP_FRAMES;
  uint32_t a = (uint32_t)(sc < 0 ? -sc : sc);
  int32_t mag = (int32_t)(((uint64_t)(661u + age * a) * 3246385u) >> 32);
  return sc < 0 ? sc + mag : sc - mag;
}

/* Control tick: LFO, vowel, pitch (exact caches). */
static void gn_tick(gc_voice *v, uint32_t bright, uint32_t wobble) {
  gc_gnome_state *s = &v->u.gn;
  const uint16_t *p = v->p;
  int32_t lfo = gc_sin32(s->lfo);
  int32_t motion = gc_Rwk(128u, wobble, lfo); /* R(128*P6*sin,65535*32767) */
  /* vibrato R(D*P6*sin,65535*32767), D = P23 or the 1.1 law's 20 cents */
  int32_t vib = gc_Rwk(p[23] ? (uint32_t)p[23] : 20u, wobble, lfo);
  /* Bright offset R((P5-32768)*256,32768): |n| < 2^23, 32-bit R. */
  int32_t bo = gc_Rp2s(((int32_t)bright - 32768) * 256, 15u);
  /* gesture position min(t*P21, 2^20); P21 = 0: done at once */
  uint32_t pos = p[21] == 0u ? GN_GLIDE_END : (uint32_t)s->t * p[21];
  int32_t base = p[12], cents;
  uint32_t vowel;
  if (pos > GN_GLIDE_END) {
    pos = GN_GLIDE_END;
  }
  if (s->syl != 0xffu) { /* syllable glide L(v0,v1,pos,2^20) + P12-512 */
    const uint16_t *sv = gn_syl_v[s->syl];
    base += sv[0] - 512 + (int32_t)gc_Rp2((int64_t)(sv[1] - sv[0]) * pos, 20u);
  }
  vowel = (uint32_t)gc_clampi(base + bo + s->chatter + motion, 0, 1024);
  /* Tune + vibrato + Scoop + Bend R(P22*(2^20-pos),2^20); |.| <= 5000 */
  cents = gc_s16(p[10]) + vib + gc_gnome_scoop(gc_s16(p[18]), s->t);
  if (p[22] != 0u) {
    cents += (int32_t)gc_Rp2((int64_t)gc_s16(p[22]) * (GN_GLIDE_END - pos), 20u);
  }
  if (cents != s->pkey) { /* exact cache: X(I[key],cents) of an integer key */
    s->pkey = (int16_t)cents;
    s->inc = gc_cap_inc(gc_X(gc_note_inc[v->h.key], cents));
  }
  if (vowel != s->ckey_v) {
    gn_coeffs(vowel, gc_s16(p[13]), s->ca, s->bw); /* exact cache */
    s->ckey_v = (uint16_t)vowel;
  }
  s->lfo += (uint32_t)GC_KRATE * s->lfo_inc;
}

/* Softness: one-pole tilt of the voiced source, coefficient k in Q14
 * (|x-y|*k < 2^30). Returns the state. */
GC_HOT static int32_t gn_soft(int32_t *x, int32_t y, int32_t k, unsigned n) {
  do {
    y += gc_Rp2s((*x - y) * k, 14u);
    *x++ = y;
  } while (--n);
  return y;
}

/* Breath that sits under the voice (G4) and the consonant onset (G5). post
 * receives what joins behind the resonators. */
static void gn_breath(gc_voice *v, int32_t *x, const int32_t *noise, int32_t *post, unsigned n) {
  gc_gnome_state *s = &v->u.gn;
  const uint16_t *p = v->p;
  uint32_t ph = s->ph, t = s->t;
  int32_t alp = s->alp;
  /* onset flavour from the syllable (d without one), over its L frames */
  unsigned fl = s->syl == 0xffu ? (unsigned)GN_CD : gn_syl_c[s->syl], i;
  for (i = 0; i < n; i++) {
    /* noise low-passed by one pole (k=1/4, about 2 kHz), gated by the
     * glottal cycle (a triangle of the saw phase, so it is pitched and fuses
     * with the voice), added to the excitation without lowering the voiced
     * part, so the formants shape it like the vowel */
    int32_t w = x[i];
    alp += gc_Rp2s((noise[i] - alp) * 16384, 16u);
    post[i] = 0;
    if (p[26] != 0u) {
      uint32_t h = ph >> 16;
      uint32_t tri = h < 32768u ? 2u * h : 2u * (65535u - h);
      w += gc_G15(gc_G15(alp, tri), p[26]);
    }
    if (p[24] != 0u && t < gn_on_len[fl]) { /* envelope ((L-t)/L)^2 */
      uint32_t e = ((uint32_t)(gn_on_len[fl] - t) * gn_on_rcp[fl]) >> 8;
      e = e > 65535u ? 65535u : e;
      e = (uint32_t)gc_Gs((int32_t)e, e);
      if (fl == GN_CK) { /* bright: the noise above the one-pole */
        post[i] = gc_Gs(gc_Gs(noise[i] - alp, e), p[24]);
      } else {
        int32_t c = fl == GN_CB ? alp : gc_Rp2s(alp + noise[i], 1u);
        w += gc_Gs(gc_Gs(c, e), p[24]);
      }
    }
    x[i] = gc_clampi(w, -32768, 32767);
    ph += s->inc;
    t += t < 65535u;
  }
  s->alp = (int16_t)alp;
}

/* Growl gain 65535-R(P15*(32767+sin32(sub)),4*32767): n < 2^32 and n+65534 <
 * 2^32; R = floor(floor((n+65534)/4)/32767) with z=a*32768+b = a*32767+(a+b),
 * a+b < 2^16. With a Growl rate (P25 != 0, G7) the depth is twice the 1.1
 * law's: 65535-R(P15*(32767+sin32(sub)),2*32767), a full chop at P15 65535
 * (zz = floor((n+32767)/2), the same fold by 32767 follows). */
GC_HOT static void gn_growl(int32_t *x, const int32_t *sn, uint32_t p15, unsigned twice,
                            unsigned n) {
  uint32_t add = twice ? 32767u : 65534u;
  unsigned sh = twice ? 1u : 2u;
  do {
    uint32_t zz = (p15 * (uint32_t)(32767 + *sn++) + add) >> sh;
    uint32_t a = zz >> 15, t = a + (zz & 0x7fffu);
    a += t >= 32767u;
    a += t >= 65534u;
    *x = gc_G15(*x, 65535u - a);
    x++;
  } while (--n);
}

/* Bright tilt of the excitation (G2) on the shared history h = x1. Below the
 * centre a one-pole low-pass h+G(x-h,k), k=0.08+0.92u (u = Bright/32768);
 * above it a high shelf x+G(x-h,k), k up to 0.6 (about +12 dB at the top).
 * Both are the identity at 32768. */
GC_HOT static void gn_tilt_lo(int32_t *x, int32_t h, uint32_t k, unsigned n) {
  k = gc_g32(k);
  do {
    int32_t d = *x - h;
    int32_t m = (int32_t)(((uint64_t)(uint32_t)(d < 0 ? -d : d) * k + 0x80008000u) >> 32);
    h += d < 0 ? -m : m;
    *x++ = h;
  } while (--n);
}
GC_HOT static void gn_tilt_hi(int32_t *x, int32_t h, uint32_t k, unsigned n) {
  k = gc_g32(k);
  do {
    int32_t v = *x, d = v - h;
    int32_t m = (int32_t)(((uint64_t)(uint32_t)(d < 0 ? -d : d) * k + 0x80008000u) >> 32);
    v += d < 0 ? -m : m;
    v = v > 32767 ? 32767 : v;
    h = v < -32768 ? -32768 : v;
    *x++ = h;
  } while (--n);
}

/* One resonator: f = S18(R(b*dx + a*y1 - d*y2, 2^30)); dx is S16 and y1, y2
 * are S18, so |acc| < 2^51 and R fits int32 before S18. */
GC_HOT static void gn_reson(int32_t *y, const int32_t *dx, int32_t *f, const int32_t *abd,
                            unsigned n, uint32_t *sat) {
  GC_GNOME_ASM(if (!pra_reson(y, dx, f, abd, n)) return;)
  int32_t y1 = y[0], y2 = y[1], ka = abd[0], kb = abd[1], kd = abd[2];
  uint32_t trips = 0;
  do {
    int64_t acc = (int64_t)kb * *dx++ + (int64_t)ka * y1 - (int64_t)kd * y2;
    int32_t v = (int32_t)((acc + (1 << 29) + (acc >> 63)) >> 30);
    y2 = y1;
    if ((uint32_t)v + 262144u >= 524288u) { /* S18, counted */
      v = v < 0 ? -262144 : 262143;
      trips++;
    }
    y1 = v;
    *f++ = v;
  } while (--n);
  y[0] = y1;
  y[1] = y2;
  *sat += trips;
}

/* z = S18(4*S18(w1*f1 + w2*f2 + w3*f3 + post)): weights w[0..2] as gains
 * (65535 = 1); dbl doubles the second and third terms. The section outputs
 * follow each other GC_SUB words apart. */
GC_HOT static uint32_t gn_sum(int32_t *z, const int32_t *f, const uint32_t *w,
                              unsigned dbl, unsigned n) {
#if GC_GNOME_ASMS
  {
    unsigned m0 = n; /* t = b*w1 + c*w2 (doubled) + a*w0, then the trim */
    int32_t t[GC_SUB];
    mxa_gain(t, f + GC_SUB, w[1], n, 1);
    mxa_gain(t, f + 2 * GC_SUB, w[2], n, 0);
    if (dbl) {
      mxa_add(t, t, n, 0);
    }
    if (w[0] == 65535u) {
      mxa_add(t, f, n, 0);
    } else {
      mxa_gain(t, f, w[0], n, 0);
    }
    if (!pra_trim4(z, t, n)) {
      return 0;
    }
    do { /* a clamp acts: z as it was, then the exact form */
      n--;
      z[n] = (z[n] >> 2) - t[n];
    } while (n);
    n = m0;
  }
#endif
  uint32_t g0 = gc_g32(w[0]), g1 = gc_g32(w[1]), g2 = gc_g32(w[2]), trips = 0;
  do {
    int32_t a = f[0], b = f[GC_SUB], c = f[2 * GC_SUB], m;
    f++;
    m = (int32_t)gc_Gw((uint32_t)(b < 0 ? -b : b), g1);
    b = b < 0 ? -m : m;
    m = (int32_t)gc_Gw((uint32_t)(c < 0 ? -c : c), g2);
    b += c < 0 ? -m : m;
    m = (int32_t)gc_Gw((uint32_t)(a < 0 ? -a : a), g0);
    a = (a < 0 ? -m : m) + gc_shl(b, dbl) + *z;
    if ((uint32_t)a + 262144u >= 524288u) {
      a = a < 0 ? -262144 : 262143;
      trips++;
    }
    a = gc_shl(a, 2u);
    if ((uint32_t)a + 262144u >= 524288u) {
      a = a < 0 ? -262144 : 262143;
      trips++;
    }
    *z++ = a;
  } while (--n);
  return trips;
}

/* Bright tilt k of gn_tilt_* and the weights of the three sections. Bright
 * tilt (G2): at 32768 the 1.1 weights 1, 0.75, 0.25+Smile/2; below it F2 and
 * F3 fall by g=0.1+0.9u and g^2 (u=Bright/32768); above it F1 falls to 0.35
 * while F2 rises to 1.5 and F3 to 2 (u=(Bright-32768)/32768). */
static unsigned gn_weights(uint32_t smile, uint32_t b, uint32_t *w) {
  uint32_t w2 = 16384u + (smile + 1u) / 2u;
#ifdef GN_NO_TILT
  b = 32768u;
#endif
  w[0] = 65535u;
  w[1] = 49152u;
  w[2] = w2;
  if (b < 32768u) {
    uint32_t g = 6554u + (uint32_t)gc_Gs(58981, 2u * b);
    w[1] = (uint32_t)gc_Gs(49152, g);
    w[2] = (uint32_t)gc_Gs(gc_Gs((int32_t)w2, g), g);
  } else if (b > 32768u) {
    uint32_t u = 2u * (b - 32768u), h2 = (w2 + 1u) >> 1;
    w[0] = 65535u - (uint32_t)gc_Gs(42598, u);
    w[1] = 24576u + (uint32_t)gc_Gs(24576, u);
    w[2] = h2 + (uint32_t)gc_Gs((int32_t)(65535u - h2), u);
    return 1u;
  }
  return 0u;
}

/* Excitation x (n frames, one Bright value) through tilt, resonators and
 * weighted sum; z holds the onset part on entry, the trimmed sum after. */
static void gn_filter(gc_gnome_state *s, uint32_t smile, uint32_t bright, int32_t *x, int32_t *z,
                      unsigned n, uint32_t *sat) {
  int32_t f[3 * GC_SUB], dx[GC_SUB], h1 = s->x1, h2 = s->x2;
  uint32_t w[3];
  unsigned i, dbl;
  if (bright < 32768u) {
    GC_FAR(gn_tilt_lo)(x, h1, 6554u + (uint32_t)gc_Gs(58981, 2u * bright), n);
  } else if (bright > 32768u) {
    GC_FAR(gn_tilt_hi)(x, h1, (uint32_t)gc_Gs(52428, 2u * (bright - 32768u)), n);
  }
  for (i = 0; i < n; i++) {
    dx[i] = x[i] - h2;
    h2 = h1;
    h1 = x[i];
  }
  s->x1 = (int16_t)h1;
  s->x2 = (int16_t)h2;
  for (i = 0; i < 3u; i++) {
    int32_t abd[3];
    abd[0] = s->ca[i];
    abd[1] = gn_btab[s->bw[i]];
    abd[2] = gn_dtab[s->bw[i]];
    GC_FAR(gn_reson)(s->y[i], dx, f + i * GC_SUB, abd, n, sat);
  }
  dbl = gn_weights(smile, bright, w);
  *sat += GC_FAR(gn_sum)(z, f, w, dbl, n);
}

unsigned gc_gnome_block(gc_voice *v, const gc_ctl *q, int32_t *y, unsigned n, uint32_t *sat) {
  gc_gnome_state *s = &v->u.gn;
  const uint16_t *p = v->p;
  unsigned k = 0, st = q->st;
  while (k < n) {
    int32_t x[GC_SUB], b[GC_SUB], *z = y + k;
    const uint16_t *br = q->c[1] + k * st;
    uint16_t env[GC_SUB];
    uint32_t sub;
    unsigned i, m;
    int tick;
    m = gc_kspan(&v->h, n - k, &tick);
    if (tick) {
      gn_tick(v, *br, q->c[2][k * st]);
    }
    m = gc_env_run(&s->env, p, env, m); /* shorter when the release ends */
    gc_noise_block(b, &v->h.rng, m);    /* one draw per frame */
    gc_tab_block(x, gc_saw[s->bank], 8u, s->ph, s->inc, m);
    if (p[27] != 0u) {
      s->slp = (int16_t)GC_FAR(gn_soft)(x, s->slp, 16384 - gc_Gs(p[27], 15500u), m);
    } else {
      s->slp = (int16_t)x[m - 1u];
    }
    if (p[14] != 0u) { /* L(saw,noise,Breath,65535) */
      gc_blend_block(x, b, p[14], m);
    }
    if ((p[26] | p[24]) != 0u) {
      gn_breath(v, x, b, z, m);
    } else {
      for (i = 0; i < m; i++) {
        z[i] = 0;
      }
    }
    /* growl phase: the subharmonic R(inc,2), or P25*9739 (P25 in 0.1 Hz,
     * 9739 = floor(2^32/441000)) for a low-rate flutter (G7) */
    sub = p[25] != 0u ? (uint32_t)p[25] * 9739u : (s->inc + 1u) >> 1;
    if (p[15] != 0u) {
      gc_sin_block(b, s->sub, sub, m);
      GC_FAR(gn_growl)(x, b, p[15], p[25] != 0u, m);
    }
    s->sub += m * sub;
    s->ph += m * s->inc;
    s->t = (uint16_t)(s->t + m > 65535u ? 65535u : s->t + m);
    if (st && *br != br[m - 1u]) { /* Bright is moving: frame by frame */
      for (i = 0; i < m; i++) {
        gn_filter(s, p[17], br[i], x + i, z + i, 1u, sat);
      }
    } else {
      gn_filter(s, p[17], *br, x, z, m, sat);
    }
    /* Trim 4/1 (SPEC/02, D11/D16) done; ADSR, velocity, Level, S15. */
    gc_amp_block(z, env, v->h.vel_gain, q->c[0] + k * st, st, m);
    k += m;
    if (s->env.stage == GC_ENV_IDLE) {
      v->h.flags = 0; /* release complete: slot idle from the next sample */
      return k;
    }
  }
  return n;
}
#ifdef GC_HOST_TEST
GC_ONE_FRAME(gnome)
#endif

void gc_default_gnome_patch(uint8_t *b) {
  unsigned i;
  gc_record_head(b, GC_PATCH_BYTES, "GCP1", GC_GNOME, "Init Gnome");
  for (i = 0; i < GC_GNOME_WORDS; i++) {
    gc_wr16(b + GC_PATCH_P(i), gnome_defaults[i]);
  }
  gc_record_seal(b, GC_PATCH_BYTES);
}


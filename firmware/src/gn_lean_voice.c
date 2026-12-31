/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kyle Palaniuk, after Felucca's voice.c (Leo Kuroshita) */
/* Gnomad (FORK.md, "V2: the engine's speed"), included by voice.c when no Felucca engine is in the build (GN_ONLY):
 * track_render without the rendering. The Gnomad engines' voices are tokens (gn_core.c: the core renders the track),
 * so a block of a part is its bend, its LFO and each token's life, exactly as upstream's track_render runs them; what
 * upstream works out for an engine's render (the pitch, the filter, the amplitude, a cleared buffer) has no reader.
 * out is neither cleared nor written; a slot with no engine (gn_size_stub.h) ends its voice at once, as its render did */
static uint32_t track_render(track_t *t, int32_t *out, uint32_t n)
{
    const engine_t *e = ENGINES[t->engine];
    uint32_t i, ti = (uint32_t)(t - trk), nr = 0;
    (void)out;
    (void)n;
    if (ENGINES[eng_idx(t->eng_req)] == &ENG_DRUM) {
        midi_bend_q8[ti] = midi_bend_target[ti] = 0;
    } else {
        int32_t d = midi_bend_target[ti] - midi_bend_q8[ti];
        /* ~6 ms smoothing, with an exact landing (no permanent small offset). */
        if (d)
            midi_bend_q8[ti] += d > 0 ? (d < 4 ? d : (d + 3) / 4) : (d > -4 ? d : (d - 3) / 4);
    }
    track_lfo_tick(t);
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &t->v[i];
        if (!v->active) {
            if (v->s[2])
                gn_loose = 1;
            continue;
        }
        env_tick(t, v);
        if (e->ownenv && v->active) {                   /* the token's life (gnc_done) */
            if (e->done(t, v)) {
                v->active = v->gate = 0;
                v->stage = 0;
                v->env = v->env_out = 0;
                continue;
            }
            v->env = 1 << 24;                           /* (the ADSR's release never ends it) */
        }
        v->env_out = 32767;
        if (v->pitch_cur != v->pitch16) {               /* glide (voice_alloc reads where it is) */
            int32_t d = v->pitch16 - v->pitch_cur;
            int32_t st = v->gstep ? v->gstep : (int32_t)(ENV_LIN[(t->p[P_GLIDE] ? t->p[P_GLIDE] : 40) & 127] >> 14);
            if (st < 1)
                st = 1;
            v->pitch_cur += d > 0 ? (d < st ? d : st) : (-d < st ? d : -st);
        }
        if (!e->ownenv)
            v->active = 0;
        if (!v->active)
            gn_loose = 1;
        nr++;
    }
    if (t->xf_on && t->xf)                              /* an engine switch's fade: its blocks still count */
        t->xf--;
    return nr;
}

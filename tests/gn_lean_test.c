/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kyle Palaniuk */
/* Gnomad (FORK.md, "V2: the engine's speed") host test: the mix without the work on silence (GN_LEAN 1: gn_lean.c,
 * gn_lean_voice.c) against upstream's own path (GN_LEAN 0), the same random music through both. Built twice:
 *   gn_lean_0 write FILE [scenes]   the reference: every sample of every block, and a sum over the parts' state
 *   gn_lean_1 check FILE [scenes]   the same scenes, compared
 * Scenes: 2 s each of random notes, engines, presets, knobs, levels, voice modes, glide, bends, LFO, SLICER and matrix
 * settings, LOWCUT and BASS+, tempo, the FX layer's effects. Every fourth scene also uses THROW (the one way into the
 * delay and reverb buses) and a change of reverb model, and then plays on past the tail, where the buses are stopped:
 * bit for bit throughout.
 * tests/run_fork_tests.sh builds it: build/host-gn/gn_lean_0, gn_lean_1 */
#define GN_ENGINES 1
#include "../firmware/src/gn_engines.h"
#define main hostsim_main
#include "hostsim.c"
#undef main

static uint32_t rs = 1;
static uint32_t rnd(uint32_t n)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs % n;
}
static uint32_t sum_state(void)
{
    uint32_t h = 2166136261u, k, i;
#define H(x) (h = (h ^ (uint32_t)(x)) * 16777619u)
    for (k = 0; k < NTRK; k++) {
        const track_t *t = &trk[k];
        for (i = 0; i < NVOICE; i++) {
            const voice_t *v = &t->v[i];
            H(v->active | v->gate << 1 | v->stage << 2);
            if (!v->active)
                continue;
            H(v->note);
            H(v->env);
            H(v->pitch_cur);
            H(v->s[0]);
            H(v->s[2]);
            H(v->s[3]);
        }
        H(t->lfo_val);
        H(t->lfo_fade);
        H(t->xf);
        H(midi_bend_q8[k]);
        H(sl[k].idx);
        H(sl[k].pos);
        for (i = 0; i < sizeof t->p / sizeof t->p[0]; i++)
            H(t->p[i]);
    }
    return h;
#undef H
}

static const uint8_t SLOT[5] = {9, 12, 10, 7, 13};
static void part(track_t *t)                            /* a random sound with random settings */
{
    static const uint8_t K[] = {P_ATK, P_DEC, P_SUS, P_REL, P_E0, P_E1, P_DLY, P_REV, P_CHOR, P_DIST, P_LRATE, P_LFADE,
                                P_LD_PIT, P_LD_AMP, P_ED_PIT, P_SLDEPTH};
    uint32_t e = SLOT[rnd(5)], i;
    host_preset(t, e, rnd(ENGINES[e]->npresets));
    t->p[P_LEVEL] = (int16_t)(60u + rnd(68));
    for (i = 0; i < NELEM(K); i++)
        if (!rnd(3))
            t->p[K[i]] = (int16_t)rnd(128);
    t->p[P_VOICE] = (int16_t)rnd(3);
    t->p[P_GLIDE] = (int16_t)(rnd(3) ? 0 : rnd(100));
    t->p[P_SLCR] = (int16_t)rnd(3);
    t->p[P_PAN] = (int16_t)rnd(100) - 50;
    if (!rnd(3)) {
        t->p[P_M1SRC] = (int16_t)rnd(MS_N);
        t->p[P_M1DST] = (int16_t)rnd(MD_N);
        t->p[P_M1AMT] = (int16_t)rnd(127) - 63;
    }
}

int main(int argc, char **argv)
{
    int check = argc > 2 && !strcmp(argv[1], "check");
    uint32_t scenes = argc > 3 ? (uint32_t)atoi(argv[3]) : 24u, s, b, i, k, diff = 0, state = 0, stops = 0;
    int32_t worst = 0, out[2u * CTL], ref[2u * CTL];
    FILE *f = argc > 2 ? fopen(argv[2], check ? "rb" : "wb") : 0;
    long frames = 0;
    uint8_t rt = 0;
    if (!f)
        return 2;
    host_tracks_init();
    for (s = 0; s < scenes; s++) {
        int thr = (s & 3u) == 3u;
        uint32_t len = 2u * FS / CTL, blocks = thr ? len * 12u : len;
        rs = 0x9E3779B9u * (s + 1u);
        for (k = 0; k < NTRK; k++)
            if (rnd(4))
                part(&trk[k]);
        fx_lowcut = (uint8_t)(rnd(3) ? 0u : rnd(3));
        song.master_q12 = 1024u + rnd(7168);
        song.g[G_BPM] = (int16_t)(40u + rnd(200));
        song.g[G_DFDBK] = (int16_t)rnd(100);
        song.g[G_DMIX] = (int16_t)rnd(128);
        song.g[G_RSIZE] = (int16_t)rnd(128);
        song.g[G_RDAMP] = (int16_t)rnd(128);
        perf_k[0] = perf_k[1] = perf_k[2] = 0;
        for (b = 0; b < blocks; b++) {
            uint32_t sum, r;
            if (b < len || b > blocks - len) {
                if (!rnd(40))
                    trk_note_on(&trk[rnd(NTRK)], 30u + rnd(60), 1u + rnd(127));
                if (!rnd(50)) {
                    track_t *t = &trk[rnd(NTRK)];
                    i = rnd(NVOICE);
                    if (t->v[i].active && t->v[i].gate)
                        trk_note_off(t, t->v[i].note);
                }
                if (!rnd(200))
                    midi_bend_target[rnd(NTRK)] = (int32_t)rnd(1024) - 512;
                if (!rnd(300))
                    perf_press(rnd(PF_N), (int)rnd(2));
                if (!rnd(400))
                    part(&trk[rnd(NTRK)]);
            } else if (b == len) {
                for (k = 0; k < NTRK; k++)
                    trk_all_off(&trk[k]);
                for (i = 0; i < PF_N; i++)
                    perf_press(i, 0);
            }
            if (thr && b == len / 4u)
                perf_k[2] = (int8_t)(20u + rnd(80));
            if (thr && b == len / 2u)
                perf_k[2] = 0;
            if (thr && b == len / 2u + len / 8u && (s & 4u))
                song.g[G_RTYPE] ^= 1;
            gn_core_host();
            mix_block(out, CTL);
            sum = sum_state();
            if (fx.rtype != rt) {                       /* (rev_clear leaves part of ROOM's allpasses as it was, and */
                rt = fx.rtype;                          /* where that lies depends on the blocks run: out of both) */
                memset(rev_ap, 0, sizeof rev_ap);
            }
#if GN_ONLY
            stops += thr && b > len / 2u && !gnw.live;
#endif
            if (!check) {
                fwrite(out, sizeof out, 1, f);
                fwrite(&sum, 4, 1, f);
                continue;
            }
            if (fread(ref, sizeof ref, 1, f) != 1 || fread(&r, 4, 1, f) != 1)
                return 3;
            state += r != sum;
            for (i = 0; i < 2u * CTL; i++) {
                int32_t d = out[i] - ref[i];
                d = d < 0 ? -d : d;
                frames++;
                if (!d)
                    continue;
                if (!diff++)
                    printf("  first difference: scene %u block %u sample %u: %d, upstream's path %d\n", s, b, i, out[i],
                           ref[i]);
                worst = d > worst ? d : worst;
            }
        }
    }
    fclose(f);
    if (!check)
        return 0;
    printf("  %s  %u scenes, %ld samples against upstream's path: %u differ (by %d at most), the parts' state in %u blocks\n",
           diff || state ? "FAIL" : "ok  ", scenes, frames, diff, worst, state);
    printf("  %s  the buses stopped after a THROW's tail in %u blocks\n", stops || scenes < 4u ? "ok  " : "FAIL", stops);
    return diff || state || (!stops && scenes >= 4u);
}

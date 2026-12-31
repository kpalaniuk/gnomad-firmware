/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kyle Palaniuk */
/* The WILD page with a kit chosen (gn_wild.c includes this): Beats. Three friends stand in front of him, the ones of
 * the iPad's Beats: BOOM, a bass drum with two eyes and a round mouth; SNAP, a snare with one eye and teeth; TICK, a
 * cymbal with three eyes. They sleep; the one that is hit wakes, and he goes with it: he stomps flat on a boom, claps
 * over his head on a snap, flicks his head and taps the cymbal on a tick. Every drum of the kit is one of the three
 * families, its friend as big as that drum is (a CRASH big, a RIM small), and a key's drum is named. He keeps one
 * colour, his own orange (WL_OWN), and so do they: a colour is a note everywhere else on this page.
 *
 * A beat (the loop's, or a song's) is a grid over him: sixteen steps, a row a family, on every beat a white dot. A hit
 * is that friend asleep in its box; the step being played stands on a dark strip with a red ball on top, and who is
 * in it wakes. All of it is read from the pattern the sequencer plays, so what the child records is on it at once. */
#define WL_WAKE 380u                              /* ms a friend is awake; in a beat its step (wl_steps) */
#define WL_FOOT (7 * 64)                          /* they stand this far below the floor's edge */
_Static_assert(WL_GROUND * 64 + WL_FOOT + 176 <= (int)WL_PANEL * 8 * 64, "their feet, outlined, clear of the jars");
#define WL_GIVE 640                               /* a stomp flattens BOOM by 256 / this */
static const uint16_t WL_FAM[3] = {RGB(0xF2, 0x62, 0x2A), RGB(0xF4, 0xB4, 0x00), RGB(0x7F, 0xC8, 0xA6)};
static const int16_t WL_FAM_X[3] = {120, 33, 207};   /* where each stands, px */

/* the family of the drum a note plays: 0 BOOM, 1 SNAP, 2 TICK */
static uint32_t wl_fam(uint32_t note)
{
    static const uint8_t PAD[2][16] = {{0, 1, 1, 2, 2, 0, 0, 0, 1, 2, 1, 2, 0, 0, 2, 2},   /* GN_GC_PAD_NAME */
                                       {0, 2, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 1, 1, 1, 2}};   /* GN_PAD_NAME */
    static const uint8_t BRK[4] = {1, 1, 2, 0};
    uint32_t id = gn_kit_of(wl.part, note);
    if (gn_gnomad_kit(wl.part))
        return PAD[0][id & 15u];
    if (GN_ENGINES)                               /* CHOPPED BREAK: four slices, over and over up the keys (heard */
        return BRK[note & 3u];                    /* and measured): a snare, a clap, a hat, a low drum */
    return id < 16u ? PAD[1][id] : note == 53u || note == 69u ? 2u : 0u;   /* (GN_BLACK_PADS: toms, congas; a bell, a shaker) */
}
static uint32_t wl_env(uint32_t f, uint32_t ms)   /* how far into friend f's last hit: 256 .. 0, falling fast */
{
    uint32_t t = wl.ms - wl.hit_t[f];
    if (!wl.hit_t[f] || t >= ms)
        return 0;
    t = 256u - t * 256u / ms;
    return t * t >> 8;
}

static void wl_hit(uint32_t note)                 /* a drum sounds from now */
{
    uint32_t f = wl_fam(note), id = gn_kit_of(wl.part, note), i;
    wl.hit_t[f] = (wl.ms - 1u) | 1u;
    if (GN_ENGINES && !gn_gnomad_kit(wl.part))
        id = 16u + f;                             /* (a slice has no name of its own: its friend's) */
    wl.drum[f] = (uint8_t)(id < 16u ? id : f + f / 2u);
    wl.said = wl.ms;
    wl.lv = wl.lv < 150u ? 150u : wl.lv;
    wl.hop.v += 256 * (f ? 90 : 200);
    wl.hat.v += 256 * (f == 1u ? 260 : 120);
    wl.blink = wl.ms + 900u;
    wl.look = wl.ms + 900u;
    wl.eh = f ? f == 1u ? -26 : 26 : 0;
    wl.yaw.x /= 3;
    if (f == 2u)
        wl.nod = wl.nod > 0 ? -1 : 1;
    for (i = 0; i < 27u; i++)                     /* a key's: its name is said */
        if (((fm1_in.notes >> i) & 1u) && gn_key_note(wl.part, i) == note) {
            wl.word = (uint8_t)(id < 19u ? id + 1u : 0u);
            wl.word_t = wl.ms;
        }
}

/* the pattern's sixteen steps shown: which families each has (bit a step); is there a beat at all */
static int wl_steps(void)
{
    const track_t *t = &trk[wl.part];
    uint32_t len = gn_seq_len(wl.part), pos = gn_seq_pos(wl.part), page = pos == GN_SEQ_NONE ? 0u : pos / 16u * 16u, i, k, any = 0;
    wl.grid[0] = wl.grid[1] = wl.grid[2] = 0;
    wl.pos = (uint8_t)(pos == GN_SEQ_NONE ? 0xFFu : pos - page);   /* (one picture, one step: drawn over several calls) */
    wl.len = (uint8_t)(len - page > 16u ? 16u : len - page);
    k = (uint32_t)wl_div((int32_t)beat_samples(), (int32_t)(gn_seq_spb(wl.part) / 4u)) * 10u / (FS / 100u);
    wl.wake = (uint16_t)(song.playing && k < WL_WAKE ? k : WL_WAKE);
    for (i = 0; i < len; i++) {
        const step_t *s = &t->step[i % NSTEP];
        if (s->time != ST_NOTE || !(s->n || s->hit))
            continue;
        any = 1;
        if (i - page > 15u)
            continue;
        for (k = 0; k < s->n && k < 4u; k++)
            wl.grid[wl_fam(s->note[k])] |= (uint16_t)(1u << (i - page));
        for (k = 0; k < NLANE; k++)
            if ((s->hit >> k) & 1u)
                wl.grid[wl_fam(DRUM_LANE_NOTE[k])] |= (uint16_t)(1u << (i - page));
    }
    return any || song.playing || gs.rec;         /* (from REC on: where the beat will be) */
}

/* ------------------------------------------------------------- the grid --- */
#define WL_GX(i) (31 + 13 * (int32_t)(i))         /* step i's box, 12 px wide */
#define WL_GY(f) (22 + 14 * (int32_t)(f))         /* family f's row, 13 px high */
static uint32_t wl_grid_sig(void)
{
    return (((wl.grid[0] | (uint32_t)wl.grid[1] << 16) * 0x9E3779B1u ^ wl.grid[2]) * 0x85EBCA6Bu ^ wl.pos) * 0x9E3779B1u ^
           ((uint32_t)wl.song << 8 | (uint32_t)wl.len << 12 | wl.snd | (gn.grv & GN_GV_NO ? 1u << 20 : 0u)) | 1u;
}
/* a friend's face in a box, its middle x, its top y; awake or not */
static void wl_tiny(uint32_t f, int32_t x, int32_t y, int awake)
{
    int32_t k;
    if (awake) {
        if (f == 1u) {
            wl_dot(x * 64, (y + 5) * 64, 245, GX_PAPER, WF_LIT | WO(64));
            wl_dot(x * 64, (y + 5) * 64, 110, GX_INK, 0);
            wl_rect(x - 4, y + 10, 8, 3, GX_INK);
            for (k = -3; k < 3; k += 2)
                wl_rect(x + k, y + 10, 1, 1, GX_PAPER);
            return;
        }
        for (k = f ? -1 : 0; k < 2; k++) {
            int32_t ex = f ? x * 64 + k * 270 : x * 64 + (k ? 190 : -190), ey = (y + (f && k ? 5 : f ? 3 : 4)) * 64 + 32;
            wl_dot(ex, ey, f ? 130 : 175, GX_PAPER, WF_LIT | WO(50));
            wl_dot(ex, ey, f ? 60 : 85, GX_INK, 0);
        }
        wl_dot(x * 64, (y + 10) * 64 + (f ? 16 : 0), f ? 80 : 140, GX_INK, 0);
        return;
    }
    for (k = f == 2u ? -1 : 0; k < (f == 1u ? 1 : 2); k++) {   /* shut: a lash each */
        int32_t ex = f == 1u ? x - 3 : f ? x - 1 + k * 4 : x - 5 + k * 6, w = f == 1u ? 6 : f ? 2 : 4, ey = y + (f == 2u && !k ? 3 : 5);
        wl_rect(ex, ey, w, 1, GX_INK);
        if (f != 2u) {
            wl_rect(ex - 1, ey - 1, 1, 1, GX_INK);
            wl_rect(ex + w, ey - 1, 1, 1, GX_INK);
        }
    }
    wl_rect(x - 1, y + 9, 2, 1, GX_INK);
}
static void wl_box(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c)   /* its corners off */
{
    wl_rect(x + 1, y, w - 2, h, c);
    wl_rect(x, y + 1, w, h - 2, c);
}
static void wl_grid(void)
{
    uint32_t i, f, n;
    if (wl.y < 16) {
        wl_type();
        wl_title(wl.song ? GN_GROOVES[wl.song - 1u].name : GN_SOUNDS[(wl.snd - 1u) % GN_NSOUNDS].name);
    }
    wl_rect(0, 14, 240, 50, RGB(0x20, 0x50, 0xE4));
    for (n = 0; n <= 16u; n++) {                  /* the step played last, over its neighbours: a dark strip, the darkest */
        int now = n == 16u;                       /* thing here, a red ball on top; only who plays in it is lit */
        int32_t x = WL_GX(i = now ? wl.pos : n);
        if (i >= wl.len)
            continue;
        if (now)
            wl_rect(x - 3, 14, 18, 50, GX_INK);
        wl_dot((x + 6) * 64, 18 * 64, now ? 215 : i % 4u ? 60 : 150, now ? GX_RED : GX_PAPER, WF_LIT);
        for (f = 0; f < 3u; f++) {
            int on = (wl.grid[f] >> i) & 1u;
            wl_box(x - now, WL_GY(f), 12 + 2 * now, 13, on ? WL_FAM[f] : now ? RGB(0x2E, 0x34, 0x4C) : !(i % 4u) ? GX_PAPER : RGB(0xB9, 0xC6, 0xF4));
            if (on)
                wl_tiny(f, x + 6, WL_GY(f), now);
        }
    }
    for (f = 0; f < 3u; f++) {                    /* whose row it is */
        wl_box(2, WL_GY(f), 26, 13, WL_FAM[f]);
        wl_tiny(f, 15, WL_GY(f), 1);
    }
    wl_rect(0, 63, 240, 1, GX_INK);
}

/* ---------------------------------------------------------- the friends --- */
/* friend f's face, its middle, r: about half as wide as it is, on colour c. k: how hard it was just hit, 0 .. 256 */
static void wl_face(uint32_t f, int32_t x, int32_t y, int32_t r, uint32_t c, int awake, int32_t k)
{
    int32_t i, e = f == 1u ? r * 7 / 16 : f ? r * 7 / 32 : r * 11 / 32, my = y + (f == 1u ? r * 5 / 8 : r / 2);
    e += e * k / 1100;
    for (i = f == 2u ? -1 : 0; i < (f == 1u ? 1 : 2); i++) {
        int32_t ex = x + (f == 1u ? 0 : f ? i * r * 9 / 16 : (i ? r : -r) * 7 / 16), ey = y - (f == 2u && i ? 0 : r / 5);
        if (awake) {
            wl_dot(ex, ey, e, GX_PAPER, WF_LIT | WO(120));
            wl_dot(ex, ey + e / 6, e / 2, GX_INK, 0);
        } else {                                  /* shut: the lashes hang */
            wl_shape(ex, ey, e, e * 3 / 4, GX_INK, 0);
            wl_shape(ex, ey - 130, e + 90, e * 3 / 4, c, WF_LIT);
        }
    }
    if (!awake)
        wl_shape(x, my, r / 5, 70, GX_INK, 0);
    else if (f == 1u) {                           /* teeth */
        wl_shape(x, my, r * 5 / 8, r / 5 + r * k / 1800, GX_INK, 0);
        for (i = -2; i <= 2; i++)
            wl_shape(x + i * r / 5, my - r / 12, r / 14, r / 11, GX_PAPER, WF_BOX | WF_LIT);
    } else
        wl_dot(x, my, (f ? r / 9 : r / 5) + r * k / 1800, GX_INK, 0);
}
/* how big friend f is now, 1/64 px: a bass drum's half height, a snare's, a cymbal's half width */
static int32_t wl_size(uint32_t f)
{
    static const uint8_t BIG[16] = {20, 17, 16, 13, 17, 19, 16, 14, 12, 15, 12, 13, 16, 12, 17, 21};   /* GN_GC_PAD_NAME, /16 */
    static const uint8_t PX[3] = {22, 21, 25};
    int awake = wl.hit_t[f] && wl.ms - wl.hit_t[f] < wl.wake;
    int32_t z = (awake ? BIG[wl.drum[f]] : 15) * (wl.top ? 13 : 16) * PX[f] / 4;
    return awake || !f ? z : z + (wl_sin(wl.ms * 1500000u + f * 0x50000000u, 80) & -40);   /* (asleep they breathe: in steps, */
                                                  /* each costs their edges; he stands on BOOM, it lies still) */
}
static void wl_friends(void)
{
    uint32_t n;
    for (n = 0; n < 3u; n++) {
        uint32_t f = n == 2u ? 0u : n + 1u, c = WL_FAM[f];   /* (BOOM last, in front) */
        int awake = wl.hit_t[f] && wl.ms - wl.hit_t[f] < wl.wake;
        int32_t k = (int32_t)wl_env(f, 260u), r = wl_size(f), h, x = WL_FAM_X[f] * 64, y = WL_GROUND * 64 + WL_FOOT;
        if (f == 0u) {                            /* a bass drum, its hoop: he stands on it, his stomp flattens it */
            h = r - r * k / WL_GIVE;
            wl_shape(x - r, y - r / 8, r / 5, r / 7, GX_INK, 0);
            wl_shape(x + r, y - r / 8, r / 5, r / 7, GX_INK, 0);
            wl_shape(x, y - h, r * 4 / 3 + r * k / 1200, h, gs_mix(GX_INK, c, 80), WF_LIT | WO(176));
            wl_shape(x, y - h, r * 9 / 8 + r * k / 1200, h * 27 / 32, c, WF_LIT);
            wl_face(f, x, y - h, h, c, awake, k);
        } else if (f == 1u) {                     /* a snare: its skin on top */
            y -= wl_sin((wl.ms - wl.hit_t[f]) * 5200000u, k * 5);
            wl_shape(x, y - r / 4, r, r / 4, c, WF_LIT | WO(176));
            wl_shape(x, y - r, r, r * 3 / 4, c, WF_LIT | WF_BOX | WO(176));
            wl_shape(x, y - r / 4, r - 30, r / 4, c, WF_LIT);
            wl_shape(x, y - r * 7 / 4 + r * k / 1500, r, r / 4, GX_PAPER, WF_LIT | WO(176));
            wl_face(f, x, y - r * 13 / 16, r, c, awake, k);
        } else {                                  /* a cymbal on its stand: it swings */
            int32_t s = wl_sin((wl.ms - wl.hit_t[f]) * 26000000u, k);
            wl_shape(x, y - r, r / 16, r, GX_INK, WF_BOX);
            wl_shape(x, y - r / 12, r / 2, r / 12, GX_INK, 0);
            x += s * 4;
            wl_shape(x, y - r * 2, r, r * 3 / 4 + s * r / 1000, c, WF_LIT | WO(176));
            wl_dot(x, y - r * 11 / 4 - s, r / 8, GX_YELLOW, WF_LIT | WO(140));
            wl_face(f, x, y - r * 2, r, c, awake, k);
        }
    }
    /* a snap's sparks over his hands */
    n = wl_env(1u, 320u);
    for (uint32_t i = 0; n && i < 5u; i++) {
        uint32_t an = 0xA0000000u + i * 0x30000000u;
        int32_t d = 1300 + (256 - (int32_t)n) * 7, x = wl.cx + wl_sin(an, d * 3 / 2), y = wl.hands - wl_sin(an + 0x40000000u, d), s = 100 + (int32_t)n * 2;
        wl_shape(x, y, s, s / 4, i & 1u ? GX_YELLOW : GX_PAPER, WF_LIT | WO(90));
        wl_shape(x, y, s / 4, s, i & 1u ? GX_YELLOW : GX_PAPER, WF_LIT | WO(90));
        wl_shape(x, y, s, s / 4, i & 1u ? GX_YELLOW : GX_PAPER, WF_LIT);
    }
}

/* a key's drum, its name in its family's colour */
static void wl_name(void)
{
    static const char *const FAM[3] = {"BOOM", "SNAP", "TICK"};
    const char *s;
    char l[2][12];
    uint32_t i, k, n, f;
    int32_t top = wl.top * 8, w, cap;
    gx_type_t t = {Q(wl.top ? 19 : 24), 0, 0};
    if (!wl.word || wl.ms - wl.word_t > 1100u || wl.y > top + 52 || wl.y + 8 < top)
        return;
    f = wl.word > 16u ? wl.word - 17u : wl_fam(gn_kit_note(wl.part, wl.word - 1u));
    s = wl.word > 16u ? FAM[f] : gn_kit_name(wl.part, wl.word - 1u);
    for (i = n = k = 0; s[i] && n < 11u; i++)     /* a word a line */
        if (s[i] == ' ')
            l[k][n] = 0, k = 1, n = 0;
        else
            l[k][n++] = s[i];
    l[k][n] = 0;
    t.weight = Q(3.6);
    if (k && t.size > Q(18))
        t.size = Q(18);                           /* (two lines: as far down as one) */
    while (t.size > Q(12) && (gx_text_w(&t, l[0]) > Q(58) || (k && gx_text_w(&t, l[1]) > Q(58))))   /* (clear of him) */
        t.size -= Q(1);
    t.weight = t.size / 6;                        /* (a small word in thinner letters) */
    w = gx_text_w(&t, l[0]);
    if (k && gx_text_w(&t, l[1]) > w)
        w = gx_text_w(&t, l[1]);
    cap = t.size * 7 / 10;
    wl_type();                                    /* a tag of the drum's colour, the word on it once: no second, wider copy
                                                   * behind the letters (its own spacing ran ahead of theirs) */
    gx_rrect(Q(5), Q(5) + top * 64, w + Q(11), cap + (int32_t)k * (cap + Q(5)) + Q(11), Q(6), WL_FAM[f], GX_INK, Q(1.5));
    for (i = 0; i <= k; i++)
        gx_text(Q(10.5), Q(10.5) + top * 64 + cap + (int32_t)i * (cap + Q(5)), &t, 0, l[i], GX_INK);
}

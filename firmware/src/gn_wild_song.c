/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kyle Palaniuk */
/* The WILD page while one of the five songs plays (gn_wild.c includes this). Over the creature a sheet of music: the
 * song's name, which of the five it is, PRESETS for the next, and the bar being played on a staff, drawn from the
 * steps the sequencer plays (so a note the child records is on it). The creature stands smaller under it and dances on
 * the sequencer's own beat, each song its own way; the note sung is said in a bubble of its colour, in free play too.
 *
 *   PRESETS       the next song (or the one before), from its top; SAVE FIRST when that would lose the child's music
 *   PLAY          nothing recorded yet: the first song. Else starts and stops, as everywhere
 *   FX SCL ENV    the lead, the chords, the bass: the one the staff shows, he sings and the knobs change. LFO: the
 *                 drums, their own sheet (gn_wild_drum.c)
 *
 * What the staff simplifies: no rests, no beams, sharps only (as the synth names its notes), a length between two
 * note values as the shorter one. A part too high or low for its clef is written octaves nearer, with the usual 8. */
#define WL_BAND 8u                                /* rows of tiles it takes */
#define WL_SY(d) (51 * 64 + 32 - (int32_t)(d) * 192)   /* d places over the lowest line: 3 px each */

/* how it dances to each: jump px, squash, sway px, lean px, slow (a move takes two beats), twirls on every fourth beat */
static const uint8_t WL_DANCE[GN_NGROOVES + 1u][6] = {
    {6, 60, 6, 8, 0, 0},                          /* a loop of the child's own */
    {4, 90, 8, 34, 0, 0},                         /* HEAD NOD: nods */
    {17, 90, 0, 0, 0, 0},                         /* FLOOR FILLER: four jumps a bar */
    {2, 30, 24, 20, 0, 0},                        /* RAINY DESK: sways */
    {14, 120, 16, 16, 1, 0},                      /* NIGHT BUS: heavy, every other beat */
    {11, 40, 10, 12, 0, 1},                       /* SKY GARDEN: floats up, and twirls */
};

/* where in the beat it is, and which: 35 ms ahead, about when the frame being worked out is on the panel */
static void wl_beat(void)
{
    const uint8_t *d = WL_DANCE[wl.song];
    uint32_t len = beat_samples(), b = beat_pos + FS * 35u / 1000u, n = beat_n, w;
    int32_t s = 0, up;
    wl.jump = wl.squash = wl.wave = wl.twirl = 0;
    if (!song.playing || len < 256u)
        return;
    if (b >= len) {
        b -= len;
        n++;
    }
    b = b >= len ? 255u : (uint32_t)wl_div((int32_t)(b * 256u), (int32_t)len);
    if (wl.song && !(n & 3u) && wl.bar1)          /* the first beat of a bar: the whole sky jumps */
        wl.p4 += 0x80000000u;
    wl.bar1 = (n & 3u) != 0;
    if (d[5] && (n & 3u) == 3u)
        wl.twirl = b << 24;
    if (d[4]) {
        b = (b + (n & 1u) * 256u) / 2u;
        n >>= 1;
    }
    w = b << 23 | (n & 1u) << 31;                 /* a sway takes two moves */
    s = wl_sin(w, 256);
    up = 4 * (int32_t)(b * (256u - b)) >> 8;
    wl.wave = s;
    wl.jump = d[0] * up / 4;                      /* 1/64 px */
    wl.squash = (int32_t)(d[1] * ((256u - b) * (256u - b) >> 8)) >> 8;
}

/* ------------------------------------------------------------ the staff --- */
/* step i of the 16 shown: the middle of its note, px. Two bars of eighths: 8 px more between them, for their bar line,
 * clear of the flags before it and the head after it */
static int32_t wl_sx(uint32_t i) { return gn_seq_spb(wl.part) == 8u ? 36 + (int32_t)i * 12 + (int32_t)(i & 8u) : 40 + (int32_t)i * 12; }
static void wl_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c)   /* whole pixels */
{
    int32_t r;
    for (r = 0; r < 8; r++)
        if (wl.y + r >= y && wl.y + r < y + h)
            wl_fill((uint32_t)r, x, x + w, c);
}
static void wl_type(void)                         /* gn_type.c's letters into this row of tiles */
{
    gx.x0 = 0;
    gx.y0 = wl.y;
    gx.w = 240;
    gx.h = 8;
}
static int32_t wl_place(uint32_t n)               /* a note's place, seven an octave, sharps with their letter */
{
    static const uint8_t D[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
    return (int32_t)(n / 12u * 7u) + D[n % 12u];
}
static int wl_sharp(uint32_t n) { return (0x54Au >> n % 12u) & 1u; }

/* which clef fits the part, and how many octaves nearer it is written */
static void wl_clef(void)
{
    const track_t *t = &trk[wl.part];
    uint32_t i, k, len = gn_seq_len(wl.part), lo = 127, hi = 0;
    int32_t mid;
    for (i = 0; i < len; i++)
        for (k = 0; t->step[i % NSTEP].time == ST_NOTE && k < t->step[i % NSTEP].n && k < 4u; k++) {
            uint32_t n = t->step[i % NSTEP].note[k];
            lo = n < lo ? n : lo;
            hi = n > hi ? n : hi;
        }
    mid = lo > hi ? 71 : (int32_t)(lo + hi) / 2;
    wl.bass = mid < 55;
    k = wl.bass ? 50u : 71u;
    for (wl.oct = 0; mid - (int32_t)k > 8; mid -= 12)
        wl.oct--;
    for (; (int32_t)k - mid > 8; mid += 12)
        wl.oct++;
}

/* the note (or chord) of step i, len 16ths long; on: it sounds now */
#define WL_SHEET RGB(0xE4, 0xDF, 0xD0)            /* its paper, darker than white: a C is a white note on it, a long note's hole is not */
static void wl_note(uint32_t i, const step_t *s, uint32_t len, int on)
{
    int32_t x = wl_sx(i % 16u) * 64, d, y, top = 99, low = -99, sum = 0, a, b, sx;
    uint32_t k, n = s->n > 4u ? 4u : s->n;
    for (k = 0; k < n; k++) {
        d = wl_place(s->note[k]) + 7 * wl.oct - (wl.bass ? 25 : 37);
        while (d < -3)                            /* (far from the rest of the part: the same letter, nearer) */
            d += 7;
        while (d > 11)
            d -= 7;
        y = WL_SY(d);
        top = y / 64 < top ? y / 64 : top;
        low = y / 64 > low ? y / 64 : low;
        sum += d;
        if (d < -1 || d > 9)                      /* off the staff: a short line of its own */
            wl_rect(x / 64 - 8, (d < 0 ? WL_SY(-2) : WL_SY(10)) / 64, 17, 1, GX_INK);
        wl_shape(x, y, on ? 450 : 300, on ? 370 : 225, WL_HUE[s->note[k] % 12u], WF_LIT | WO(72));
        if (len >= 8u)
            wl_shape(x, y, on ? 220 : 150, on ? 170 : 100, WL_SHEET, WF_LIT);
        if (len == 3u || (len >= 6u && len < 8u) || (len >= 12u && len < 16u))
            wl_rect(x / 64 + 8, y / 64 - 4, 2, 2, GX_INK);
        if (wl_sharp(s->note[k]) && y > (wl.y - 6) * 64 && y < (wl.y + 14) * 64) {
            static const gx_type_t SH = {Q(9), Q(1), 0};
            gx_text(x - 5 * 64 - (on ? 100 : 0), y + 3 * 64, &SH, 2, "#", GX_INK);
        }
    }
    if (len >= 16u || !n)
        return;
    if (sum < 4 * (int32_t)n) {                   /* the stem: up from the right side, or down from the left */
        sx = x / 64 + 5, a = top - 18, b = low;
        for (k = 0; len < 4u && k < (len < 2u ? 10u : 5u); k++)   /* its flags: one, or two */
            wl_rect(sx + 1 + (int32_t)(k % 5u), a + (int32_t)(k / 5u * 6u + k % 5u / 2u), 1, 3, GX_INK);
    } else {
        sx = x / 64 - 5, a = top, b = low + 18;
        for (k = 0; len < 4u && k < (len < 2u ? 10u : 5u); k++)
            wl_rect(sx + 1 + (int32_t)(k % 5u), b - 3 - (int32_t)(k / 5u * 6u + k % 5u / 2u), 1, 3, GX_INK);
    }
    wl_rect(sx, a, 1, b - a, GX_INK);
}

static void wl_arrow(void)                        /* to the next one */
{
    int32_t r;
    for (r = 0; r < 9; r++)
        wl_rect(226, 3 + r, r < 5 ? 2 * r + 1 : 17 - 2 * r, 1, GX_YELLOW);
}

/* what the band shows: the song, the part, the page of 16 steps, the step in it, SAVE FIRST */
static uint32_t wl_band_sig(void)
{
    uint32_t pos = gn_seq_pos(wl.part);
    return wl.song | (uint32_t)wl.part << 4 | (pos == GN_SEQ_NONE ? 0xFFu : pos) << 8 | (gn.grv & GN_GV_NO ? 1u << 16 : 0u) | 1u << 31;
}
/* the strip over the sheet: its name; in a song which of the five; how to get to the next */
static void wl_title(const char *name)
{
    uint32_t i;
    wl_rect(0, 0, 240, 14, GX_INK);
    gx_text(6 * 64, 11 * 64, &GS_LABEL, 0, name, GX_PAPER);
    for (i = 0; wl.song && i < GN_NGROOVES; i++)
        wl_dot((124 + 9 * (int32_t)i) * 64, 7 * 64 + 32, i + 1u == wl.song ? 250 : 130, i + 1u == wl.song ? GX_YELLOW : GX_PAPER, WF_LIT);
    if (wl.song && gn.grv & GN_GV_NO)
        gx_text(234 * 64, 11 * 64, &GS_LABEL, 2, "SAVE FIRST", GX_YELLOW);
    else {
        gx_text(222 * 64, 11 * 64, &GS_LABEL, 2, "PRESETS", GX_YELLOW);
        wl_arrow();
    }
}
static void wl_band(void)
{
    static const char TREBLE[] = "M22 58C14 60 10 50 18 45C28 41 37 51 33 61C28 73 6 72 3 56C1 40 28 32 30 12C30 2 24 -4 20 4C15 14 21 34 28 82C30 96 14 99 12 88";
    static const char BASS[] = "M8 22C8 14 0 18 3 25M4 14C10 -2 36 -2 34 24C32 48 16 62 0 70";
    const track_t *t = &trk[wl.part];
    uint32_t pos = (wl.band >> 8) & 0xFFu, page = pos / 16u * 16u, len = gn_seq_len(wl.part), spb = gn_seq_spb(wl.part), i, r, L;
    gx_xf_t f;
    wl_type();
    if (wl.y < 16) {                              /* its name, which of the five, how to get to the next */
        wl_title(GN_GROOVES[wl.song - 1u].name);
        if (wl.y < 8)
            return;
    }
    if (pos == 0xFFu)
        pos = page = 0;
    wl_rect(0, 14, 240, 50, WL_SHEET);
    i = pos - page;                               /* the step played: a stripe of the colour sung */
    wl_rect(wl_sx(i) - 6, 14, 13, 49, gs_mix(WL_HUE[wl.col], WL_SHEET, wl.col ? 90 : 220));   /* (C, white: more of it) */
    for (r = 0; r < 5u; r++)
        wl_rect(4, WL_SY(2u * r) / 64, 232, 1, gs_mix(GX_INK, WL_SHEET, 120));
    for (r = page + spb; r <= page + 16u; r += spb)   /* the bar lines */
        wl_rect(r - page > 15u ? 235 : wl_sx(r - page) - 7, WL_SY(8) / 64, 1, 25, gs_mix(GX_INK, WL_SHEET, 160));
    f.tx = 7 * 64;
    f.ty = (wl.bass ? 27 : 18) * 64;
    f.s = wl.bass ? 4096 * 29 / 100 : 4096 * 43 / 100;
    gx_path(&f, wl.bass ? BASS : TREBLE, GX_NONE, GX_INK, Q(6));
    if (wl.bass) {
        wl_rect(19, 29, 2, 2, GX_INK);
        wl_rect(19, 35, 2, 2, GX_INK);
    }
    if (wl.oct)                                   /* (written octaves away: the usual small 8, 15) */
        gx_text(22 * 64, wl.oct < 0 ? 23 * 64 : 62 * 64, &GS_SMALL, 0, wl.oct == 1 || wl.oct == -1 ? "8" : "15", GX_INK);
    for (i = page; i < page + 16u && i < len; i++) {
        const step_t *s = &t->step[i % NSTEP];
        if (s->time != ST_NOTE || !s->n)
            continue;
        for (L = 1; i + L < len && t->step[(i + L) % NSTEP].time == ST_TIE; L++)
            ;
        wl_note(i, s, (uint32_t)wl_div((int32_t)(L * 16u), (int32_t)spb), pos >= i && pos < i + L);
    }
    wl_rect(0, 63, 240, 1, GX_INK);
}

/* ------------------------------------------------------- the note's name --- */
static void wl_say(void)                          /* up to three bubbles, low to high */
{
    static const gx_type_t ONE = {Q(27), Q(3.6), 0}, MORE = {Q(17), Q(2.4), 0};
    int32_t i, n = wl.nap == 2u ? 1 : wl.nsay, r = wl.pop.x / 4, gap = n > 1 ? 36 : 0, y0 = (wl.top * 8 + 28 + gap * (n - 1)) * 64;
    if (r < 200 || !n)
        return;
    wl_type();
    for (i = 0; i < n; i++) {
        const char *s = wl.nap == 2u ? "Z" : N_NOTE[wl.say[i] % 12u];
        uint32_t c = wl.nap == 2u ? GX_PAPER : WL_HUE[wl.say[i] % 12u];
        int32_t x = 213 * 64, y = y0 - i * gap * 64;
        if (!i) {                                 /* it comes out of his mouth */
            wl_dot(x - r - 700, y + r + 200, r / 5, c, WF_LIT | WO(110));
            wl_dot(x - r - 100, y + r - 200, r / 3, c, WF_LIT | WO(110));
        }
        wl_dot(x, y, r, c, WF_LIT | WO(160));
        if (y - r < (wl.y + 8) * 64 && y + r > wl.y * 64 && r > 640)
            gx_text(x, y + (r < 1050 ? 6 : 9) * 64, r < 1050 ? &MORE : &ONE, 1, s, wl.nap == 2u ? GX_INK : WL_LETTER(wl.say[i] % 12u));
    }
}

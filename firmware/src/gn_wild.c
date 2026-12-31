/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kyle Palaniuk */
/* Gnomad V2 (GN_KIDS_WILD 1): the WILD page, free play. A creature that lives in the gnome's hat fills the screen and
 * IS the sound: every knob of the selected sound changes its whole body, the notes held colour and stripe it, it turns
 * to the key played, its mouth opens as loud as the synth sounds. Included by gn_screens.c.
 *
 *   SELECT        one page past SOUND in the ring (HOME, SOUND, WILD, GROOVES ..): gn_seq.c GN_RING
 *   KNOB 1..4     the sound's own four, as on SOUND (gn_easy.c gn_map: nothing here writes a sound); each name has one
 *                 body effect (WL_VERB), no two of a sound's four the same:
 *                   BRIGHT TONE COLOR SHIMMER SMILE        night and a moon, to a blazing sunburst
 *                   WOBBLE MOTION VIBRATO                  jelly: waves run up its body
 *                   ECHO                                   copies of it off into the distance, each a moment late
 *                   SPACE DEPTH                            a wooden box it hardly fits, the open, then it floats off a
 *                                                          tiny planet with a moon round it
 *                   GROWL DRIVE BUZZ CHAOS                 it crunches: bricks, rumbling, crumbs, teeth
 *                   DECAY TAIL ATTACK                      pancake to noodle
 *                   SIZE SUB BREATH WIDTH                  tiny to huge
 *                   VOWEL TALK                             OO, tall and thin with its lips out, to AH, to EE, pulled
 *                                                          wide by a grin from ear to ear. While a voice sings
 *                                                          it is the vowel sung (each key has its own), written big
 *                   PITCH PUNCH SNAP KICK BEND GLIDE       legs: none to stilts, higher jumps
 *                   SPEED                                  it runs, and the land rushes by
 *                   SWIRL                                  it dances from side to side and twirls
 *   more keys     an eye a note held. A sound of one voice sings the newest: the keys that wait are balls it holds up,
 *                 in their colours, with their names
 *   untouched     ten seconds: it reaches down and tries the four knobs itself, one by one (to look at: no sound
 *                 changes); then night falls and it sleeps, till a key, a button or a knob wakes it
 *   PRESETS       (and ALGORITHM) he becomes the next sound: a spin, another hat, its name on a sign: gn_wild_look.c
 *   a kit         he drums: gn_wild_drum.c (three friends he hits, the sixteen steps while a beat loops)
 *   a song        while one plays: gn_wild_song.c (its notes on a staff, a dance, PRESETS for the next)
 *   the bottom    the four knobs as jars of their colour, filled as far as they are turned, with their names
 *
 * Drawing. The panel's SPI takes 1.33 us a pixel (12 MHz): a whole screen is 77 ms, 13 a second at best. So the scene is
 * drawn whole in RAM, 240 x 8 at a time, each 8 x 4 tile's hash is compared with what the panel was last sent, and only
 * the tiles that differ go out, runs of them side by side as one window (a window's own cost, some 15 us, is that of 11
 * pixels: tiles of 16 x 8 sent a quarter to a half more). The windows wait in lcd.c's queue, and the audio interrupt
 * starts the next one between its blocks: the link works while the sound does. Everything is horizontal
 * spans with four sub-rows of anti-aliasing: a span's ends come from one table of a quarter circle (WL_ARC, worked out
 * in RAM when the page opens), its middle is filled 8 pixels a turn. No pictures are stored. The pose is worked out
 * once a frame, so a frame drawn over several main-loop passes is one picture. The sky turns while the creature stands
 * still; else it rests, and every pixel goes to the body, which so moves less from one frame to the next (what a tear
 * shows). A new note is his before it is the sky's: a frame just begun begins again with him in its colour, and the sky
 * follows in the next eight, from behind him outward (wl_wave). At most WL_US microseconds a call.
 *
 * RAM: the struct below. The tiles, the hashes, the floor and the arc live in gfx.c's canvas (cv_px), in Easy's own
 * scratch, while this page is up; the first frame after anything else drew builds them again (gn_draw). Audio:
 * scope_buf and the voices are read, nothing is written. */
#define WL_US 14000u                              /* a call: this long on the SPI, or in all */
#ifndef LCD_BAUD                                  /* (the host tests: no lcd.c) */
#define LCD_BAUD 4u
#endif
static uint32_t wl_px_ns = (LCD_BAUD + 1u) * 267u;   /* a pixel on the SPI: 1,335 ns at 12 MHz (lcd.c); the page's pace */
#define WL_PANEL 25u                              /* the knobs: rows of tiles from here */
#define WL_GROUND 188                             /* where it stands */
#define WL_STEP 1118481u                          /* a stride: 60 px of road a turn */
#define WL_TRY 2700u                              /* untouched: ms it plays with a knob */
#define WL_REDO 9u                                /* rows of a frame a new note may still throw away */
#define WL_ROW (240u * 8u)
#define WL_OUT WL_ROW                             /* cv_px index: a ring of what goes out (lcd.c's queue) */
#define WL_OUTS (GX_TAIL_SEG - WL_ROW)            /* .. up to Easy's edge list: 18 ms of the link */
#define WL_TW 8u                                  /* a tile, pixels: a multiple of 8 by a part of 8 */
#define WL_TH 4u
#define WL_TN (240u / WL_TW)
#define WL_HASHES (30u * (8u / WL_TH) * WL_TN * 2u)
#define WL_HASH (GX_TAIL_MASK + 240u * 8u / 2u)   /* .. a hash a tile, two uint16_t each */
#define WL_FLOOR (WL_HASH + WL_HASHES)       /* .. the floor's edge, 1/64 px, a column each */
#define WL_ARC (WL_FLOOR + 240u)                  /* .. a quarter circle, Q14, 0 .. 256 */
_Static_assert(WL_ARC + 257u <= CV_MAX, "the WILD page stays inside the canvas, clear of the edge list and of a row of the mask");
_Static_assert(__alignof__(cv_px) >= 4u, "wl_fill, wl_send: words of the canvas (the chip stops at one across a word)");

enum { WV_LIGHT, WV_WOB, WV_ECHO, WV_SPACE, WV_CRUNCH, WV_LONG, WV_BIG, WV_MOUTH, WV_LEGS, WV_SPIN, WV_RUN, WV_N };
/* by the core's label number (gnomad-core macro.c mc_labels) */
static const uint8_t WL_VERB[32] = {
    WV_LIGHT, WV_WOB, WV_ECHO, WV_SPACE, WV_LIGHT, WV_WOB, WV_LONG, WV_LONG,        /* TONE MOTION ECHO SPACE BRIGHT WOBBLE DECAY ATTACK */
    WV_LIGHT, WV_LEGS, WV_CRUNCH, WV_BIG, WV_CRUNCH, WV_LEGS, WV_LEGS, WV_MOUTH,    /* SHIMMER PUNCH GROWL WIDTH DRIVE BEND GLIDE VOWEL */
    WV_BIG, WV_WOB, WV_CRUNCH, WV_MOUTH, WV_SPIN, WV_LONG, WV_LIGHT, WV_LEGS,       /* BREATH VIBRATO BUZZ TALK SWIRL TAIL COLOR SNAP */
    WV_LEGS, WV_RUN, WV_SPACE, WV_CRUNCH, WV_BIG, WV_BIG, WV_LEGS, WV_LIGHT,       /* PITCH SPEED DEPTH CHAOS SIZE SUB KICK SMILE */
};
/* a sound without the effect's knob: how it is then, 0 .. 256 */
static const uint8_t WL_REST[WV_N] = {128, 0, 0, 64, 0, 112, 128, 128, 24, 0, 0};
/* the twelve notes' colours, C up: C white, D green, E yellow, F blue, G red, A maroon, B light blue;
 * a sharp is half way between its two (A# lighter: half way is a grey, near F# for some eyes). Then his own: orange, which is no note's, before the first
 * note and at the drums. (In the panel's 16 bits the nearest two are G and G#, 13 apart by CIEDE2000; it was 8) */
#define WL_OWN 12u
static const uint16_t WL_HUE[13] = {
    RGB(0xFF, 0xFF, 0xFF), RGB(0x8F, 0xD1, 0xA5), RGB(0x1F, 0xA3, 0x4A), RGB(0x8D, 0xB5, 0x2D), RGB(0xFB, 0xC7, 0x0F), RGB(0x23, 0x52, 0xE6),
    RGB(0x89, 0x40, 0x8A), RGB(0xEE, 0x2E, 0x2E), RGB(0xB6, 0x20, 0x2B), RGB(0x7D, 0x11, 0x28), RGB(0xA8, 0x78, 0xB0), RGB(0x7C, 0xCB, 0xF5),
    RGB(0xF7, 0x8E, 0x1E)};
/* .. the sun behind each: far from its note and from the sky, and every one as bright as the others (0.42 of white): it is a
 * third of the glass, and notes played fast must not make it flash */
static const uint16_t WL_SUN[13] = {
    RGB(0xD8, 0x94, 0xD8), RGB(0xD8, 0x94, 0xD8), RGB(0xD8, 0x94, 0xD8), RGB(0xB5, 0xA0, 0xE6), RGB(0xB5, 0xA0, 0xE6), RGB(0xED, 0x98, 0x6A),
    RGB(0x79, 0xB8, 0x88), RGB(0x6D, 0xBC, 0xA6), RGB(0x60, 0xB8, 0xC4), RGB(0x60, 0xB8, 0xC4), RGB(0x79, 0xB8, 0x88), RGB(0xF4, 0x90, 0x80),
    RGB(0x82, 0xB0, 0xDF)};
#define WL_GOLD(n) (0xC60u >> (n) & 1u)           /* F, F#, A#, B: near the blue sky, so they sing under a golden one */
#define WL_LETTER(n) (0x360u >> (n) & 1u ? GX_PAPER : GX_INK)   /* a name on its colour: white on the dark ones */

typedef struct { int32_t x, v; } wl_sp_t;         /* a spring: place and speed, 1/256 */
static struct wl_s {
    uint32_t who;                                 /* the copy being drawn, 0 itself */
    uint8_t row;                                  /* the next row of tiles */
    uint8_t brick, jars;                          /* the crunch's brick, px (0: smooth) */
    uint8_t sun;                                  /* the note whose sun it is: the newest, once the wave has its colour */
    uint8_t top, song, part;                      /* gn_wild_song.c: rows of tiles its sheet takes (0: none), which of the */
    uint8_t bass, nsay, say[3], bar1;             /* five + 1, the track shown; its clef; the notes said; a bar begins next */
    int8_t oct;                                   /* octaves its notes are written from where they sound */
    uint16_t sky[3], ray[3];
    int16_t a[WV_N];                              /* the eleven effects, 0 .. 256, easing to the knobs */
    uint32_t ms, age, blink, look, ringt, said;   /* last frame; the newest voice seen; when next; when last */
    uint32_t panel, band;                         /* what the knobs, the sheet were drawn from */
    uint32_t p3, p4, twirl;                       /* phases: dance, sky (2^32 a turn); a song's fourth beat's turn */
    int32_t eh, dive;                             /* where it looks; SPACE past the 4 a sound starts with, 0 .. 256 */
    int32_t chew;                                 /* the crunch: ms since its last bite */
    uint32_t touch, woke;                         /* what the hands held last; when that changed */
    uint8_t nap, try, sz;                         /* 1: it tries knob `try` - 1 itself, 2: it sleeps; the copy's size, /16 */
    uint8_t vow;                                  /* the vowel sung, 1 OO .. 5 EE; 0 none */
    uint8_t nwait, wait[3];                       /* keys held that a sound of one voice does not sing now */
    uint8_t pic, snd, sign;                       /* gn_wild_look.c: his hat, the sound it is of; the sign up: 1 PRESETS's, */
    uint16_t felt;                                /* 2 ALGORITHM's; the hat's colour */
    uint32_t newt, spin;                          /* when he became it (0: long ago); the propeller */
    uint8_t kit, beat, word, drum[3];             /* gn_wild_drum.c: a kit is chosen; its grid is up; the drum a key plays, */
    int8_t nod;                                   /* + 1; the last of each family; which way his head flicked */
    uint16_t grid[3], wake;                       /* the steps shown that each family has; ms a friend is awake */
    uint8_t pos, len;                             /* .. the one played (0xFF: none), how many are shown */
    uint32_t word_t, hit_t[3];                    /* when the key; when each family was hit (0: never) */
    int32_t up, hands;                            /* BOOM's top over the floor, 1/64 px; how high he claps */
    uint32_t goldt;                               /* when the sky last turned golden or blue */
    uint8_t gold[2];                              /* a golden sky: outside the note's wave (the old one), inside it */
    uint8_t ring, flip, wave_due;                 /* a note's wave: its radius; rays and sky changed places; one is to come */
    int32_t jump, squash;                         /* a song's dance now: 1/64 px, 0 .. 256 */
    wl_sp_t pop, wide, tall;                      /* springs: the bubble's radius, half its width, half its height; px */
    /* its body this frame, from here .. (a copy of ECHO's is these as they were: wl.was) */
    uint8_t n, note[5], col, lv;                  /* the notes held, low to high (at most five shown); its own colour */
                                                  /* (WL_HUE); how loud, 0 .. 255 */
    uint16_t rnd;
    wl_sp_t hop, hat, lean, yaw, mo;              /* off the ground, the hat's lift and lean, which way it faces, how far */
                                                  /* the mouth is open; px */
    int32_t cx, cy, rx, ry, leg, amp, shake, wave;   /* 1/64 px; a song's sway, -256 .. 256 */
    uint32_t p1, p2, face, bite, road;            /* phases: ripple, jelly; which way it faces, 2^32 a turn; bites counted; */
                                                  /* how far it has run, 1/64 px */
    int32_t flat, clap, tap, tilt;                /* the drums: a stomp, a clap, a tap, 256 .. 0; his head's push, 1/64 px */
    /* .. to here */
    int32_t y;                                    /* the row of tiles' first row */
    int32_t dx[8];                                /* the body's sideways push in each of its rows, 1/64 px */
    int32_t clip[4];                              /* x, y, rx, ry of an oval that cuts what is drawn; rx 0: none */
    uint32_t tick;                                /* when wl.was moved on */
} wl;
#define WL_BODY_AT (&wl.n)
#define WL_BODY (__builtin_offsetof(struct wl_s, y) - __builtin_offsetof(struct wl_s, n))
static uint32_t wl_was[3][WL_BODY / 4u];          /* the body one and two steps of the echo ago; [2]: put aside */
_Static_assert(!(WL_BODY & 3u), "whole words");
#define WA(v) ((int32_t)wl.a[WV_##v])

/* ------------------------------------------------------------ spans --- */
static int32_t wl_sin(uint32_t ph, int32_t a) { return (sine_i(ph) * a) >> 15; }   /* |a| < 65536 */

static void wl_px(uint16_t *p, uint32_t c, uint32_t a)      /* colour c over a canvas pixel at a / 32 */
{
    uint32_t d = swap16(*p);
    d = (d | d << 16) & 0x07E0F81Fu;
    c = (c | c << 16) & 0x07E0F81Fu;
    d = (d + (((c - d) * a) >> 5)) & 0x07E0F81Fu;
    *p = swap16((d | d >> 16) & 0xFFFFu);
}

typedef uint32_t __attribute__((may_alias)) wl_two;   /* two pixels */
static void wl_fill(uint32_t row, int32_t x0, int32_t x1, uint32_t c)   /* pixels x0 .. x1 - 1 of a tile row's row */
{
    uint16_t *p, s = swap16(c);
    x0 = x0 < 0 ? 0 : x0;
    x1 = (x1 > 240 ? 240 : x1) - x0;
    if (x1 <= 0)
        return;
    p = &cv_px[row * 240u + (uint32_t)x0];
    if (x0 & 1)
        *p++ = s, x1--;
    for (; x1 >= 8; x1 -= 8, p += 8) {
        wl_two *w = (wl_two *)p;
        w[0] = w[1] = w[2] = w[3] = (uint32_t)s << 16 | s;
    }
    while (x1-- > 0)
        *p++ = s;
}

/* one pixel row of a shape: its sides at the row's top and foot, e: left, right, left, right (1/64 px), each side a
 * straight ramp between; va / 32 of the row is inside it */
static void wl_span(uint32_t row, const int32_t *e, uint32_t c, int32_t va)
{
    int32_t a = e[0], sa = e[2], sb = e[1], b = e[3], x, end, kl, kr;
    if (a > sa)
        a = e[2], sa = e[0];
    if (b < sb)
        b = e[1], sb = e[3];
    if (a >= b || b <= 0 || a >= 240 * 64)
        return;
    kl = va * 1024 / (sa - a + 64);
    kr = va * 1024 / (b - sb + 64);
    end = b >= 240 * 64 ? 240 : (b + 63) >> 6;
    sa = (sa + 63) >> 6;
    sb >>= 6;
    x = a < 0 ? 0 : a >> 6;
    if (va == 32 && sa < sb) {                    /* the solid middle, and the loop below steps over it */
        wl_fill(row, sa, sb, c);
        if (sa < x && sb > x)                     /* (it began off the left) */
            x = sb;
    }
    for (; x < end; x++) {
        int32_t l, r;
        if (va == 32 && x == sa && sb > sa)
            x = sb;
        if (x >= end)
            return;
        l = (x * 64 + 64 - a) * kl >> 10;
        r = (b - x * 64) * kr >> 10;
        l = (l > va ? va : l) + (r > va ? va : r) - va;
        if (l > 0)
            wl_px(&cv_px[row * 240u + (uint32_t)x], c, (uint32_t)l);
    }
}

/* a / b where b may be 0 (the answer is then a, and not used). The chip's compiler moves a divide out of a loop to ahead of
 * the test that guards it, and the chip stops at a divide by 0 (hal/fm1_irq.h): `for (..) h = n ? k / n : 0` ended the
 * first frame ever drawn on a synth. Out of line, the compiler cannot take the guard's word for b here. A computer
 * answers 0, so no host test sees it: tests/gn_div_guard.py reads the built code */
static __attribute__((noinline)) int32_t wl_div(int32_t a, int32_t b) { return a / (b | !b); }

/* half the width at dy from the middle of an oval rx wide (k: 2^22 / ry); 0 past its end */
static int32_t wl_half(int32_t dy, int32_t rx, int32_t k)
{
    uint32_t u = (uint32_t)(dy < 0 ? -dy : dy) * (uint32_t)k >> 9;   /* 0 .. 8192: Q5 of the table */
    const uint16_t *t = &cv_px[WL_ARC + (u < 8192u ? u >> 5 : 0u)];
    return u >= 8192u ? 0 : (int32_t)((t[0] * (32u - (u & 31u)) + t[1] * (u & 31u) >> 7) * (uint32_t)rx >> 12);
}

enum { WF_BODY = 1, WF_BOX = 2, WF_EGG = 4, WF_SKIN = 8, WF_CONE = 16, WF_SIDE = 32 };   /* with the body's push; a box;
                                                   * wider below; the notes' stripes and bricks; the hat (x: its
                                                   * foot's middle, y its foot, ry its height); a shaded side */
/* his body: 0 the one he has; 1 a gnome who is all hat, 2 a gnome whose beard is the sound, 3 a squeezebox. The one switch: 0
 * leaves nothing of the others in the image */
#ifndef WL_BOD
#define WL_BOD 0
#endif
#define WF_PRO (WL_BOD & 1 ? 128u : 0u)           /* its sides are a profile's (WL_PRO), up from its foot */
static const uint16_t WL_PRO[2][17] = {
    {196, 240, 254, 256, 255, 251, 243, 230, 212, 191, 168, 145, 122, 99, 76, 54, 26},     /* the hat gnome */
    {226, 250, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 250, 226}};  /* a box, its corners round */
static int32_t wl_cut;                            /* .. only its part above this y (0: all) */
#define WF_LIT 64u                                /* its colour as it is at night too */
#define WO(o) ((uint32_t)(o) << 8)                /* .. with an outline o / 64 px wide */
static uint32_t wl_noise(uint32_t v) { v = (v ^ 61u ^ v >> 7) * 0x9E3779B1u; return v ^ v >> 15; }
static uint32_t wl_night(uint32_t c)              /* a colour in this light */
{
    uint32_t k = WA(LIGHT) < 128 ? (uint32_t)WA(LIGHT) / 2u + 64u : 128u;   /* its red and green go first, its blue last: */
    k = wl.song && wl.row < WL_PANEL ? 128u : k;  /* (in a song he is lit as on a stage: his colour is the note's) */
    return ((c >> 11) * k >> 7) << 11 | (((c >> 5) & 63u) * k >> 7) << 5 | (((c & 31u) * (k + 128u) >> 8) + (128u - k) / 16u);
}
static uint32_t wl_hue(uint32_t i)                /* its colour: the note's (a copy's, the note's it echoes) */
{
    return WL_HUE[wl.n ? wl.note[i < wl.n ? i : 0u] % 12u : wl.col];
}

static uint32_t wl_tint(uint32_t c)               /* .. and as far off as the copy being drawn (wl.who) */
{
    return wl.who ? gs_mix(c, wl.sky[1], (wl.song ? 210u : 250u) - (wl.who + 1u) / 2u * 40u) : c;
}
static void wl_shape(int32_t x, int32_t y, int32_t rx, int32_t ry, uint32_t c, uint32_t f)
{
    int32_t k, kc = 0, row, y0 = y - ry, y1 = f & WF_CONE ? y : y + ry, b = f & WF_BODY ? wl.brick : 0, i, first, e[4], cr = wl.clip[2];
    int32_t l, r, pl = 0, pr = 0;                 /* its sides at the row's foot, and at the row above's: this one's top */
    k = (int32_t)(f >> 8);
    if (y1 + k <= (wl.y - b) * 64 || y0 - 2 * k >= (wl.y + 8 + b) * 64)
        return;                                   /* (most of them, each row) */
    if (k) {                                      /* its outline first */
        wl_shape(x, y, rx + k, ry + (f & WF_CONE ? 2 * k : k), GX_INK, f & (WF_BODY | WF_BOX | WF_EGG | WF_CONE | WF_PRO));
    }
    if (rx < 1 || ry < 1 || y1 <= wl.y * 64 - 64 * b || y0 >= (wl.y + 8 + b) * 64)
        return;
    lcd_pump();
    c = wl_tint(c == GX_INK || c == GX_PAPER || f & WF_LIT ? c : wl_night(c));
    k = wl_div(1 << 22, ry);
    if (cr)
        kc = wl_div(1 << 22, wl.clip[3]);
    if (!(f & (WF_SKIN | WF_EGG)) && b > 4)
        b = 4;                                    /* (its face: smaller bricks, still a face) */
    for (row = 0, first = 1; row < 8; row++) {
        int32_t sy = (wl.y + row) * 64, at = sy < y0 ? y0 : sy, to = sy + 64 > y1 ? y1 : sy + 64, va = (to - at) >> 1, yy;
        if (b) {
            at = to = (wl_div(wl.y + row, b) * b + b / 2) * 64;
            va = 32;
        }
        if (va <= 0 || at < y0 || to > y1 || (WL_BOD == 1 && wl_cut && to > wl_cut))
            continue;
        for (yy = first ? at : to;; yy = to) {
            int32_t h, m = x;
            if (f & WF_CONE) {                    /* up the hat: t 0 .. 256, a belly in its sides, its tip leaning */
                int32_t t = ((y - yy) * (k >> 6)) >> 8;
                h = (rx * (256 - t) >> 8) + (rx * (t * (256 - t) >> 8) >> 10);
                m += wl.lean.x * (t * t >> 8) >> 10;
            } else if (f & WF_PRO) {
                int32_t t = clamp(wl_div((y1 - yy) * 128, ry), 0, 255);
                const uint16_t *o = &WL_PRO[WL_BOD == 3][t >> 4];
                h = rx * ((o[0] * (16 - (t & 15)) + o[1] * (t & 15)) >> 4) >> 8;
                if (WL_BOD == 1)
                    m += wl.lean.x * (t * t >> 8) >> 10;
            } else
                h = f & WF_BOX ? rx : wl_half(yy - y, rx, k);
            if (f & WF_EGG)
                h += h * (((yy - y) * (k >> 8)) >> 7) >> 9;   /* a quarter wider at the foot, narrower at the head */
            l = m - h;
            r = m + h;
            if (cr) {
                h = wl_half(yy - wl.clip[1], cr, kc);
                l = l < wl.clip[0] - h ? wl.clip[0] - h : l;
                r = r > wl.clip[0] + h ? wl.clip[0] + h : r;
            }
            if (yy == to)
                break;
            pl = l;
            pr = r;
        }
        if (b)
            pl = l, pr = r;
        first = 0;
        i = f & WF_BODY ? wl.dx[row] : 0;
        e[0] = pl + i;
        e[1] = pr + i;
        e[2] = (pl = l) + i;
        e[3] = (pr = r) + i;
        for (i = 0; b && i < 4; i++)
            e[i] = wl_div(e[i] + 32 * b + 4096 * b, 64 * b) * (64 * b) - 4096 * b;
        if (f & WF_SKIN && wl.n > 1u)             /* a stripe a note held, the lowest at the bottom */
            c = wl_tint(wl_night(wl_hue((uint32_t)clamp(wl_div((y + ry - sy) * wl.n, 2 * ry), 0, wl.n - 1))));
        wl_span((uint32_t)row, e, c, va);
        if (f & WF_SIDE && b < 3) {               /* its shaded side */
            for (i = 0; i < 4; i += 2)
                e[i] = e[i + 1] - ((e[i + 1] - e[i]) * 37 >> 8);
            wl_span((uint32_t)row, e, gs_mix(RGB(0x20, 0x10, 0x60), c, 70), va);
        } else if (f & WF_SKIN && b && e[1] > e[0]) {  /* the bricks: three shades, cracks between them */
            int32_t bx, by = wl_div(wl.y + row, b), last = b > 7 && wl.y + row - by * b == b - 1;
            for (bx = e[0] / 64; bx < e[1] / 64; bx += b) {
                uint32_t n = wl_noise((uint32_t)(by * 57 + wl_div(bx - e[0] / 64, b) * 7) + wl.bite) & 3u;
                if (n < 2u)
                    wl_fill((uint32_t)row, bx, bx + b, n ? gs_mix(GX_INK, c, 60) : gs_mix(GX_PAPER, c, 90));
                if (b > 7)
                    wl_fill((uint32_t)row, last ? bx : bx + b - 1, bx + b, GX_INK);
            }
        }
    }
}
static void wl_clip(int32_t x, int32_t y, int32_t rx, int32_t ry)   /* what is drawn next only inside this oval */
{
    wl.clip[0] = x;
    wl.clip[1] = y;
    wl.clip[2] = rx;
    wl.clip[3] = ry;
}
static void wl_dot(int32_t x, int32_t y, int32_t r, uint32_t c, uint32_t f) { wl_shape(x, y, r, r, c, f); }

/* ------------------------------------------------------------- the pose --- */
static void wl_spring(wl_sp_t *s, int32_t to, int32_t k, int32_t d, uint32_t n)   /* n steps of 8 ms to `to` */
{
    while (n--) {
        s->v += ((to * 256 - s->x) * k - s->v * d) / 128;
        s->x += s->v / 128;
    }
}
static uint32_t wl_rand(void) { wl.rnd = (uint16_t)(wl.rnd * 25173u + 13849u); return wl.rnd >> 4; }

static uint32_t wl_verb(uint32_t k)               /* what knob k of the selected sound does to it */
{
    uint32_t id = k;                              /* (TONE MOTION ECHO SPACE) */
#if GN_ENGINES
    const track_t *t = &trk[gn_part()];
    const uint8_t *kit;
    if (gn_knob_label(gn_part(), k))
        id = gc_macro_label_id((const gc_patch *)gnc_record(gnc_engine(t->eng_req), t->preset, &kit), k);
#endif
    return id < 32u ? WL_VERB[id] : WV_LIGHT;
}

/* the vowel the track's newest voice sings now, 0 OO .. 128 AH .. 256 EE, -1 none: the core's own (read only) */
static int32_t wl_vowel(void)
{
    int32_t a = -1;
#if GN_ENGINES
    uint32_t i;
    uint64_t t = 0;
    for (i = 0; gnc.core && i < GC_VOICES; i++) {
        const gc_voice *v = &gnc.core->voice[i];
        uint32_t c = v->u.gn.ckey_v;              /* (once: the audio interrupt writes it, 0xFFFF for a voice begun) */
        if (v->h.flags & GC_VF_ACTIVE && v->h.engine == GC_GNOME && v->h.track == wl.part && v->h.start >= t && c <= 1024u) {
            t = v->h.start;
            a = (int32_t)(c / 4u);
        }
    }
#endif
    return a;
}

#include "gn_wild_song.c"
#include "gn_wild_look.c"
#include "gn_wild_drum.c"

/* A note's wave: rays and sky change places, which is one colour for the other, inside a circle that grows from behind
 * him. Its edge is whole tiles, so each tile of the sky is sent once, and its area grows evenly, so each frame has as
 * many: wl.ring is its radius (px), 0: none, 1: the note's own frame, he alone. A sky that is not the note's own kind
 * (WL_GOLD) changes to it with the wave, but no sooner than WL_GOLD_MS after the last such change: F and G played in turn six
 * times a second would make the whole glass flash */
#define WL_GOLD_MS 600u
static void wl_wave(uint32_t now)
{
    if (wl.ring) {
        uint32_t t = (now - wl.ringt) * (WA(ECHO) > 88 ? 50u : 80u);   /* (slower when copies take their colour too) */
        if (wl.ring == 1u) {
            wl.sun = wl.col;
            if (WL_GOLD(wl.col) != wl.gold[0] && now - wl.goldt >= WL_GOLD_MS)
                wl.gold[1] ^= 1u, wl.goldt = now;
        }
        wl.ring = (uint8_t)gx_isqrt(3600u + (t > 26000u ? 26000u : t));
        if (t > 26000u) {              /* (past the corners) */
            wl.ring = 0;
            wl.flip ^= 1u;
            wl.gold[0] = wl.gold[1];
        }
    } else if (wl.wave_due || (wl.n && !wl.kit && !wl.song && WL_GOLD(wl.col) != wl.gold[0] && now - wl.goldt >= WL_GOLD_MS)) {
        wl.wave_due = 0;                          /* (.. or a note held on after a fast run: its own sky after all) */
        wl.ring = 1;
        wl.ringt = now;
    }
}

/* the notes held (the engine's voices: the keys', the loop's, MIDI's), the newest's age, how loud the synth is now */
static void wl_listen(uint32_t dt)
{
    const track_t *t = &trk[wl.part];
    uint32_t i, j, newest = wl.age, hit = 0xFFu, w = scope_w;
    int32_t pk = 0;
    wl.n = 0;
    for (i = 0; i < NVOICE; i++) {
        const voice_t *v = &t->v[i];
        uint8_t note = v->note;
        if (!v->active)
            continue;
        if ((int32_t)(v->age - newest) > 0) {
            newest = v->age;
            hit = note;
        }
        if (wl.kit && (int32_t)(v->age - wl.age) > 0)
            wl_hit(note);                         /* (each of the drums hit at once) */
        if (!v->gate || wl.n >= 5u || wl.kit)
            continue;
        for (j = 0; j < wl.n && wl.note[j] != note; j++)
            ;
        if (j < wl.n)
            continue;
        for (j = wl.n++; j && wl.note[j - 1u] > note; j--)
            wl.note[j] = wl.note[j - 1u];
        wl.note[j] = note;
    }
    wl.age = newest;
    for (i = wl.nwait = 0; wl.n && trk_vmode(t) != V_POLY && i < 27u; i++) {
        if (!((fm1_in.notes >> i) & 1u) || &trk[kb_trk[i] % NTRK] != t || kb_note[i] == KB_SILENT || wl.nwait > 2u)
            continue;
        for (j = 0; j < wl.n && wl.note[j] != kb_note[i]; j++)
            ;
        if (j == wl.n)
            wl.wait[wl.nwait++] = kb_note[i];
    }
    if (hit != 0xFFu && !wl.kit) {                /* a new note: a jump, the hat flies */
        wl.col = (uint8_t)(hit % 12u);
        wl.hop.v += wl.song ? 256 * 50 : 256 * (150 + wl.a[WV_LEGS]);   /* (in a song it jumps on the beat) */
        wl.hat.v += 256 * 260;
        wl.wide.v += 256 * 90;
        if (wl.song)
            wl.sun = wl.col;
        else
            wl.wave_due = 1;                      /* he first, in this very frame; then the sky: wl_wave */
        wl.blink = wl.ms + 900u;                  /* (eyes open on a note) */
        wl.look = wl.ms + 900u;
        wl.eh = clamp(((int32_t)hit - 66) * 3, -40, 40);   /* faces the key: left the low ones, right the high */
        for (i = 0; i < wl.n && i < 3u; i++)      /* (and says its name: wl_say) */
            wl.say[i] = wl.note[i];
        if (!i)
            wl.say[i++] = hit;
        wl.nsay = (uint8_t)i;
        wl.pop.v += 256 * 160;
        wl.said = wl.ms;
    }
    for (i = 0; i < 256u; i += 3u) {
        int32_t s = scope_buf[(w - 1u - i) & (SCOPE_N - 1u)];
        s = s < 0 ? -s : s;
        pk = s > pk ? s : pk;
    }
    pk = (int32_t)gx_isqrt((uint32_t)pk * 3u);    /* (a square root: quiet playing shows too) */
    pk = pk > 255 ? 255 : pk;
    if (wl.n && pk < 90)
        pk = 90;                                  /* (the volume turned down: it still sings) */
    wl.lv = (uint8_t)(pk > wl.lv ? pk : wl.lv - (wl.lv - pk) * (int32_t)dt / 220);
}

static void wl_pose(void)
{
    static const uint16_t SKY[3][6] = {                       /* blue; golden (WL_GOLD); a song's stage: every note glows on it */
        {RGB(0x10, 0x12, 0x3A), RGB(0x1D, 0x36, 0xB0), RGB(0x2E, 0x6C, 0xF2), RGB(0x5C, 0xB8, 0xFF), RGB(0xFF, 0xC8, 0x3A), RGB(0xFF, 0xC8, 0x3A)},
        {RGB(0x2E, 0x0C, 0x2C), RGB(0x8E, 0x2C, 0x58), RGB(0xFF, 0xC4, 0x45), RGB(0xFF, 0xD9, 0x6E), RGB(0xFF, 0xEB, 0xA8), RGB(0xFF, 0xEB, 0xA8)},
        {RGB(0x14, 0x0C, 0x34), RGB(0x24, 0x12, 0x56), RGB(0x3A, 0x18, 0x6E), RGB(0x5A, 0x22, 0x86), RGB(0xFF, 0xC8, 0x3A), RGB(0xFF, 0xC8, 0x3A)}};
    static const uint16_t RAY[3] = {RGB(0x8A, 0x62, 0xF5), RGB(0xFF, 0x8A, 0x3C), RGB(0xB8, 0x4C, 0xD8)};
    uint32_t now = fm1_ms, dt = now - wl.ms, n, k, amt[WV_N];
    int32_t loud, s, w, h, l, u, dive;
    uint16_t *fl = &cv_px[WL_FLOOR];
    k = dt > 400u;
    if (k)                                        /* (the page was away: its ten seconds begin now) */
        wl.woke = now;
    dt = dt > 100u ? 100u : dt;
    wl.ms = now;
    n = (dt + 4u) / 8u;
    gs_snapshot(GV_WILD);
    wl.part = (uint8_t)gn_part();
    wl.song = (uint8_t)gn_gv_now();
    wl.kit = gn_kit_n(wl.part) != 0;
    wl.beat = (uint8_t)(wl.kit && wl_steps());
    wl.sign = (uint8_t)(gn.sign_t && gn_since(gn.sign_t) < GN_SIGN_MS ? gn.sign : 0u);
    wl.top = wl.song || wl.sign || wl.beat ? WL_BAND : 0u;
    wl_beat();
    if (wl.kit) {                                 /* the drums move him, and he keeps his colour */
        wl.jump = wl.squash = wl.wave = wl.twirl = 0;
        wl.nsay = 0;
        wl.col = wl.sun = WL_OWN;
        wl.ring = wl.wave_due = wl.gold[0] = wl.gold[1] = 0;
    }
    wl_dress(now, (int)k);
    wl_listen(dt);
    wl_wave(now);
    wl_spring(&wl.pop, wl.n || now - wl.said < 900u ? (wl.nsay > 1u ? 15 : 20) : wl.nap == 2u ? 15 + wl_sin(now * 1300000u, 4) : 0, 300, 24, n);
    loud = wl.lv;
    for (k = 0; k < WV_N; k++)
        amt[k] = WL_REST[k];
    for (k = 0; k < 4u && !gs.idle; k++)
        amt[wl_verb(k)] = gs.amt[k] * (256u / GN_STEPS);
    l = loud > 24 || wl.n ? wl_vowel() : -1;
    wl.vow = (uint8_t)(l < 0 ? 0 : (l + 32) / 64 + 1);
    if (l >= 0)
        amt[WV_MOUTH] = (uint32_t)l;
    wl.spin += dt * (3000000u + (uint32_t)loud * 90000u);
    n = fm1_in.notes * 31u + fm1_in.buttons + wl.snd * 7u + gs.lblsig + gs.amt[0] + gs.amt[1] * 32u + gs.amt[2] * 1024u + gs.amt[3] * 32768u;
    if (n != wl.touch || wl.n || loud > 60 || song.playing || gs.rec || gs.idle) {
        if (wl.nap) {                             /* (awake at once, with a start) */
            wl.hop.v += 256 * 260;
            wl.hat.v += 256 * 300;
            wl.blink = now + 1500u;
        }
        wl.touch = n;
        wl.woke = now;
    }
    n = now - wl.woke;
    wl.nap = n < 10000u ? 0u : n < 10000u + 4u * WL_TRY ? 1u : 2u;
    wl.try = 0;
    if (wl.nap == 1u) {                           /* it turns knob k itself: all the way up, all the way down, back */
        int32_t v;
        k = (n - 10000u) / WL_TRY;
        n = (n - 10000u) % WL_TRY * 3u / WL_TRY;
        v = (int32_t)wl_verb(k);
        if (n < 2u)
            amt[v] = n ? 0u : 256u;
        wl.try = (uint8_t)(k + 1u);
        gs.amt[k] = (uint8_t)clamp((wl.a[v] + 8) / 16, 0, 16);   /* (its jar with it: this frame's copy, not the sound) */
        gs.lit |= (uint8_t)(1u << k);
        wl.eh = (int32_t)k * 30 - 45;
        wl.look = now + 300u;
    } else if (wl.nap) {
        amt[WV_LIGHT] = amt[WV_LIGHT] > 8u ? 8u : amt[WV_LIGHT];
        wl.nsay = 0;
    }
    n = (dt + 4u) / 8u;
    for (k = 0; k < WV_N; k++) {                  /* the knobs, easing */
        int32_t d = (int32_t)amt[k] - wl.a[k], st = d * (int32_t)dt / 110;
        wl.a[k] = (int16_t)(wl.a[k] + (st ? st : d > 0 ? 1 : d < 0 ? -1 : 0));
    }
    wl.p1 += dt * (3000000u + (uint32_t)WA(WOB) * 8000u);
    wl.p2 += dt * (6500000u + (uint32_t)WA(WOB) * 4000u);
    wl.p3 += dt * (1500000u + (uint32_t)WA(SPIN) * 14000u);
    wl.road += dt * (uint32_t)WA(RUN) / 10u;
    if ((!wl.n && loud < 40 && !wl.nap && WA(WOB) + WA(CRUNCH) + WA(SPIN) + WA(RUN) < 200) || wl_px_ns < 700u)
        wl.p4 += dt * 700000u;                    /* the sky turns while it stands still, or on a fast link: a pixel the */
                                                  /* sky takes is one its body waits for, and then it tears */
    /* the body: SIZE, DECAY, PITCH, and breathing */
    s = 160 + WA(BIG) * 192 / 256 - WA(LEGS) * 72 / 256;   /* 256: as drawn (62 wide, 54 high from the middle) */
    h = (28 + WA(LONG) * 58 / 256) * s / 256;
    w = (88 - WA(LONG) * 56 / 256) * s / 256;
    for (l = 128, k = 0; !gs.idle && k < 4u; k++)
        if (wl_verb(k) == WV_MOUTH)
            l = gs.amt[k] * (int32_t)(256u / GN_STEPS);
    l = (WA(MOUTH) + l) / 2 - 128;                /* (OO tall and thin, EE pulled wide: half what is sung, half the knob) */
    h -= h * l / 460;
    w += w * l / 400;
    wl.leg = (5 + WA(LEGS) * 66 / 256) * 64 + WA(RUN) * 3;
    l = 146;
    if (wl.top) {                                 /* under the sheet: smaller */
        w = w * 3 / 4;
        h = h * 5 / 8;
        wl.leg = wl.leg * 5 / 8;
        l = 90;
    }
    wl.up = 0;
    if (wl.kit) {                                 /* he stands on BOOM */
        wl.up = 2 * wl_size(0) - WL_FOOT;
        l -= wl.top ? 26 : 34;
        w = w > 62 ? 62 : w;
        wl.leg = wl.leg > 24 * 64 ? 24 * 64 : wl.leg;
    }
    h = h * 2 > l - wl.leg / 64 ? l / 2 - wl.leg / 128 : h;
    wl_spring(&wl.wide, w > 100 ? 100 : w, 300, 11, n);
    wl_spring(&wl.tall, h, 300, 11, n);
    dive = wl.dive = WA(SPACE) > 64 ? (WA(SPACE) - 64) * 4 / 3 : 0;
    wl_spring(&wl.hop, dive * 34 / 256, wl.hop.x > 0 ? 170 : 420, 9, n);
    wl_spring(&wl.hat, 0, 260, 9, n);
    s = wl_sin(wl.p2, WA(WOB) * 2);
    wl.rx = wl.wide.x / 4 + s + loud * 2;
    wl.ry = wl.tall.x / 4 - s + wl_sin(now * 1300000u, wl.nap == 2u ? 260 : 90);
    wl.rx = wl.rx < 640 ? 640 : wl.rx;
    wl.ry = wl.ry < 640 ? 640 : wl.ry;
    /* the crunch: it is bricks, and it bites, about three times a second: its jaws open, they snap (u 0) and that
     * squashes it, rumbles through its rows and the ground and throws crumbs (wl_scene) */
    wl.brick = (uint8_t)(WA(CRUNCH) < 16 ? 0 : 4 + WA(CRUNCH) * 9 / 256);
    wl_rand();
    l = 440 - WA(CRUNCH) / 2;
    wl.bite = now / (uint32_t)l;
    wl.chew = (int32_t)(now % (uint32_t)l);
    u = wl.chew * 256 / l;
    w = WA(CRUNCH) * (60 + loud) >> 8;            /* how hard, 0 .. 315 */
    l = w * (256 - u) * (256 - u) >> 16;          /* .. since the snap */
    wl.shake = (l * 4 + w) * 2;                   /* 1/64 px, up to 40 px at a loud bite */
    if (wl.brick) {
        wl.ry -= wl.ry * l / 1000;
        wl.rx += wl.rx * l / 1600;
    }
    w = wl.shake ? (int32_t)(wl_rand() % (uint32_t)(2 * wl.shake + 1)) - wl.shake : 0;
    wl.rx += wl.rx * wl.squash / 512;             /* the dance: flat as it lands, on the beat */
    wl.ry -= wl.ry * wl.squash / 400;
    wl.flat = wl.kit ? (int32_t)wl_env(0, 300u) : 0;   /* the drums: he stomps flat, claps tall, flicks his head */
    wl.clap = wl.kit ? (int32_t)wl_env(1, 360u) : 0;
    wl.tap = wl.kit ? (int32_t)wl_env(2, 280u) : 0;
    wl.tilt = wl.nod * wl.tap * 6;
    wl.up -= wl.up * wl.flat / WL_GIVE;
    wl.rx += wl.rx * (wl.flat * 2 - wl.clap) / 1150;
    wl.ry -= wl.ry * (wl.flat * 2 - wl.clap) / 1100;
    wl.leg -= wl.leg * wl.flat / 300;
    wl.cx = (wl.top && !wl.kit ? 106 : 120) * 64 + wl_sin(wl.p3, WA(SPIN) * 46 / 4) + w / 4 + wl.wave * WL_DANCE[wl.song][2] / 4;
    /* the floor is the sound: the oscilloscope, smoothed; SPACE curls it into a little planet; the crunch breaks it */
    for (k = 0; k < 240u; k++) {
        int32_t d = (int32_t)k - 120, v = wl_sin(k * 26000000u + now * 400000u, 130) + wl_sin(k * 47000000u - now * 300000u, 70);
        uint32_t i = scope_w - 256u + k;
        v += (scope_buf[i & (SCOPE_N - 1u)] + scope_buf[(i + 3u) & (SCOPE_N - 1u)] + scope_buf[(i + 6u) & (SCOPE_N - 1u)]) / 3 *
             (20 + loud / 8) / 512;
        v = v * 900 / ((v < 0 ? -v : v) + 900) + (d * d * dive >> 11);   /* (rounded off, not cut) */
        v += k ? (int16_t)fl[k - 1u] - WL_GROUND * 64 : v;
        fl[k] = (uint16_t)(WL_GROUND * 64 + v / 2);
    }
    for (k = 0; wl.shake && k < 240u; k++)
        fl[k] = (uint16_t)(fl[k] + ((int32_t)(wl_noise(k / 15u * 13u + wl.rnd) & 255u) - 128) * wl.shake / 1024);
    h = wl_sin(wl.p3 * 2u, WA(SPIN) * 3) + wl_sin(wl.road * WL_STEP, WA(RUN) * 5 / 4);
    wl.cy = WL_GROUND * 64 - wl.up - wl.leg - wl.ry - wl.hop.x / 4 - (h < 0 ? -h : h) - wl_sin(now * 900000u, dive) - wl.jump;
    h = (26 + wl.top * 8) * 64 + wl.ry;                          /* (the hat stays on the screen) */
    wl.cy = wl.cy < h ? h : wl.cy;
    wl.amp = WA(WOB) * (wl.kit ? 4 : 7);          /* 1/64 px: up to 28 px each way at its head (on a drum, 16) */
    if (loud > 40)
        wl.amp += wl.amp / 4;
    wl_spring(&wl.lean, 12 - WA(RUN) / 8 + wl.yaw.x / 512 + wl_sin(wl.p1 + 0x60000000u, WA(WOB) / 9) - wl_sin(wl.p3 + 0x40000000u, WA(SPIN) / 7) - wl.wave * WL_DANCE[wl.song][3] / 256, 120, 9, n);
    wl.lean.x = clamp(wl.lean.x, -34 * 256, 34 * 256);
    /* it blinks, it looks around, it faces the key played; SPEED twirls it */
    if ((int32_t)(now - wl.look) >= 0) {
        wl.look = now + 900u + wl_rand() % 2000u;
        wl.eh = (int32_t)(wl_rand() % 75u) - 37;
    }
    if ((int32_t)(now - wl.blink) > 130)
        wl.blink = now + 1400u + wl_rand() % 3200u;
    wl_spring(&wl.yaw, WA(RUN) > 24 ? 44 : wl.eh, 500, 28, n);
    wl.face = (uint32_t)wl.yaw.x * 32768u + (uint32_t)wl_sin(wl.p3 + 0x20000000u, WA(SPIN) * 255) * 32768u + wl.twirl;
    /* the mouth: as loud as it is; the crunch chews; on its own it yawns now and then */
    h = wl.nap == 2u ? 7 + wl_sin(now * 1300000u, 4) : loud > 24 ? 4 + loud * 24 / 255 : (now & 0x3FFFu) < 1500u ? 18 : 0;
    wl_spring(&wl.mo, h, 900, 40, n);
    if (wl.brick && loud > 24)
        wl.mo.x = (6 + u * u * 26 / 65536) * 256;     /* (its teeth always show) */
    l = WA(LIGHT) * 4;                            /* the sky: night, the fork's blue, day, blazing; SPACE darkens it */
    for (n = 0; n < 3u; n++) {                    /* (outside the note's wave, inside it; and the blue one, for the hills) */
        uint32_t w = wl.song ? 2u : n < 2u && wl.gold[n];
        const uint16_t *sk = SKY[w];
        k = gs_mix(sk[0], gs_mix(sk[l / 256 + 1], sk[l / 256], (uint32_t)(l % 256)), (uint32_t)(dive * 230 / 256));
        wl.sky[n] = (uint16_t)k;
        wl.ray[n] = (uint16_t)gs_mix(gs_mix(RAY[w], GX_PAPER, (uint32_t)(dive > 255 ? 255 : dive)), k, (uint32_t)WA(LIGHT) * 2u / 5u);
    }
}

/* ------------------------------------------------------------ the scene --- */
static void wl_push(void)                         /* the body's sideways push in this row of tiles */
{
    int32_t r;
    for (r = 0; r < 8; r++) {
        int32_t y = wl.y + r, up = clamp(WL_GROUND - wl.up / 64 - y, 0, 150);
        wl.dx[r] = wl.wave * WL_DANCE[wl.song][3] * up / 600 + WA(RUN) * up / 28 + wl_sin(wl.p1 + (uint32_t)up * 9000000u, wl.amp) * up / 150 +
                   wl_sin(wl.p2 + (uint32_t)up * 47000000u, wl.amp / 4);
        wl.dx[r] += wl.tilt * up / 90;
        if (wl.brick)
            wl.dx[r] += ((int32_t)(wl_noise((uint32_t)wl_div(y, wl.brick) * 31u + wl.rnd) & 255u) - 128) * wl.shake >> 9;
    }
}

/* a point of its face, dx from the middle, on the side it turns to: its x; *w how wide it looks, 0 .. 256 */
static int32_t wl_turn(int32_t dx, int32_t rx, int32_t *w)
{
    uint32_t an = wl.face + (uint32_t)wl_div(dx * 1024, rx) * 667544u;
    *w = sine_i(an + 0x40000000u) >> 7;
    return wl_sin(an, rx);
}

static void wl_arm(int32_t sx, int32_t sy, int32_t hx, int32_t hy, uint32_t c, int32_t r)   /* shoulder to hand, a bend between */
{
    int32_t i, n = sy - hy > 3200 || hy - sy > 3200 ? 14 : 8;       /* (a long one: more of them, else it is beads) */
    for (i = 0; i <= n; i++) {
        int32_t bx = hx + (hx - sx) / 3, by = sy + 700, u = n - i;
        wl_dot((sx * u * u + 2 * bx * i * u + hx * i * i) / (n * n), (sy * u * u + 2 * by * i * u + hy * i * i) / (n * n),
               i == n ? r + 12 * wl.sz : r, c, WF_BODY);
    }
}

static void wl_ball(int32_t x, int32_t y, uint32_t note)   /* a note that waits, its name on it */
{
    static const gx_type_t T = {Q(13), Q(2), 0};
    x += wl.dx[4];
    wl_dot(x, y, 13 * 64, WL_HUE[note % 12u], WF_LIT | WO(150));
    wl_type();
    if (y - 700 < (wl.y + 8) * 64 && y + 700 > wl.y * 64)
        gx_text(x, y + 5 * 64, &T, 1, N_NOTE[note % 12u], WL_LETTER(note % 12u));
}

#define WL_FACE RGB(0xFF, 0xDC, 0xB4)
#if WL_BOD == 1
static int32_t wl_tipx, wl_tipy;                  /* its tip */
#endif
static void wl_creature(int32_t x, int32_t y, int32_t rx, int32_t ry)
{
    uint32_t c = wl_hue(0), i, blink = wl.nap == 2u || (int32_t)(wl.ms - wl.blink) > 0, eyes = wl.n + (wl.who ? 0u : wl.nwait);
    int32_t up = wl.lv * 16 + wl.hop.x / 8, side, er, my, mh = wl.mo.x / 4, mw, mx, hw, hh, w, ee = wl.a[WV_MOUTH] - 128;
    eyes = eyes > 5u ? 5u : eyes < 2u ? 2u : eyes;
    /* legs and feet */
    for (side = -1; side <= 1; side += 2) {
        uint32_t ph = wl.road * WL_STEP + (side > 0 ? 0x80000000u : 0u);
        int32_t fx = x + side * (wl.kit && !wl.who && rx > 2600 ? 2600 : rx) * 2 / 5 * (384 - WA(RUN)) / 384 + wl_sin(ph + 0x40000000u, WA(RUN) * wl.sz / 4), lift = wl_sin(ph, WA(RUN) * wl.sz / 5), fy = y + ry + wl.leg - (side * wl.wave > 0 ? side * wl.wave * 2 : 0) - (lift > 0 ? lift : 0);   /* (a song: it steps) */
        wl_shape(fx, (y + ry / 2 + fy) / 2, 220, (fy - y - ry / 2) / 2, GX_INK, WF_BOX);
#if WL_BOD == 1 || WL_BOD == 2
        {
            int32_t d = WA(RUN) > 24 ? 1 : side, bx = fx + d * 300;
            wl_dot(bx + d * 62 * wl.sz, fy - 34 * wl.sz, 17 * wl.sz, wl.felt, WO(150));
            wl_shape(bx, fy - 250, 62 * wl.sz, 31 * wl.sz, wl.felt, WO(150));
        }
#else
        wl_shape(fx + (WA(RUN) > 24 ? 300 : side * 300), fy - 250, 66 * wl.sz, 33 * wl.sz, GX_INK, 0);
#endif
    }
    /* arms: up when it is loud */
    for (i = 0; i < 2u; i++)
        for (side = -1; side <= 1; side += 2) {
            int32_t hx = x + side * (rx + 69 * wl.sz), hy = y + ry / 3 + 900 - up + wl_sin(wl.p2 + (side > 0 ? 0x50000000u : 0u), 120 + wl.lv * 2) +
                     side * wl.wave * 3 + wl_sin(wl.road * WL_STEP + (side > 0 ? 0x80000000u : 0u), WA(RUN) * 4);
            if (wl.try && !wl.who && (wl.try > 2u) == (side > 0)) {   /* a hand on the knob it tries, turning it */
                hx = ((int32_t)wl.try * 60 - 30) * 64 + wl_sin(wl.ms * 6000000u, 260);
                hy = 189 * 64;
            }
            w = side < 0 ? 0 : 1;
            if (wl.sign && !wl.who && w >= wl.nwait) {   /* he holds the sign up */
                hx = clamp(hx, 24 * 64, 216 * 64);
                hy = (wl.top * 8 + 5) * 64;
            }
            if (wl.clap) {                        /* a snap: he claps over his head */
                hx += (x + side * 420 - hx) * wl.clap / 256;
                hy += (y - ry - 26 * 64 * wl.sz / 16 - hy) * wl.clap / 256;
                hy = hy < (wl.top * 8 + 9) * 64 ? (wl.top * 8 + 9) * 64 : hy;
                wl.hands = wl.who ? wl.hands : hy;
            }
            if (wl.tap && side > 0 && !wl.who) {  /* a tick: he taps the cymbal */
                hx += (WL_FAM_X[2] * 64 - 900 - hx) * wl.tap / 256;
                hy += (WL_GROUND * 64 - 2 * wl_size(2) - 500 - hy) * wl.tap / 256;
            }
            if (!wl.who && w < wl.nwait) {        /* a key that waits: a ball in this hand */
                hx = clamp(hx, 17 * 64, 223 * 64);
                hy = y - ry / 6 + wl_sin(wl.ms * 4000000u + (uint32_t)w * 0x80000000u, 260);
            }
            wl_arm(x + side * (rx - 200), y + ry / 6, hx, hy, i ? c : GX_INK, (i ? 0 : 176) + 21 * wl.sz);
            if (i && !wl.who && w < wl.nwait)
                wl_ball(hx, hy - 13 * 64, wl.wait[w]);
        }
    /* the body */
#if WL_BOD == 1                                   /* the hat gnome: hat and body one tall soft point */
    {
        int32_t foot = y + ry, brim = y - ry * 5 / 8, tall = clamp(brim - (6 + wl.top * 8) * 64, 40 * wl.sz, 330 * wl.sz), b2, top;
        tall = wl.hat.x > 0 ? tall + wl.hat.x / 6 : tall;
        top = brim - tall; b2 = (foot - top) / 2;
        wl_shape(x, top + b2, rx * 17 / 16, b2, c, WF_BODY | WF_PRO | WF_SKIN | WF_SIDE | WO(176));
        wl_cut = brim;
        wl_shape(x, top + b2, rx * 17 / 16, b2, wl.felt, WF_BODY | WF_PRO | WF_SIDE);
        wl_cut = 0;
        mx = clamp(wl_div((foot - brim) * 128, b2), 0, 255);
        i = (uint32_t)(rx * 17 / 16 * ((WL_PRO[0][mx >> 4] * (16 - (mx & 15)) + WL_PRO[0][(mx >> 4) + 1] * (mx & 15)) >> 4) >> 8);
        w = x + (wl.lean.x * (mx * mx >> 8) >> 10);
        wl_shape(w, brim, (int32_t)i + 60 * wl.sz / 4, ry / 9 + 180, wl.felt == GX_YELLOW ? GX_RED : GX_YELLOW, WF_BODY | WO(176));
        wl_tipx = x + wl.lean.x / 4; wl_tipy = top;
    }
#elif WL_BOD == 2                                 /* the beard gnome: the beard is the sound */
    {
        static const int8_t P[11][3] = {{-58, 2, 18}, {58, 2, 18}, {-62, 26, 19}, {62, 26, 19}, {-52, 48, 20}, {52, 48, 20}, {-34, 62, 21}, {34, 62, 21}, {-13, 69, 22}, {13, 69, 22}, {0, 40, 40}};
        uint32_t pass, j;
        wl_shape(x, y, rx * 15 / 16, ry, WL_FACE, WF_BODY | WF_EGG | WO(176));
        for (pass = 0; pass < 2u; pass++)
            for (j = 0; j < 11u; j++) {
                int32_t pr = P[j][2] * (rx + ry) / 128 + wl_sin(wl.p1 + j * 0x37000000u, 60 + wl.lv * 2), py = y + P[j][1] * ry / 64;
                wl_shape(x + P[j][0] * rx / 64, py - pr / 4, pr + (pass ? 0 : 176), pr + (pass ? 0 : 176), pass ? wl_hue(wl.n > 1u ? (uint32_t)clamp((56 - P[j][1]) * wl.n / 72, 0, wl.n - 1) : 0u) : GX_INK, WF_BODY);
            }
        wl_shape(x, y + ry * 5 / 16, rx * 15 / 16, ry * 9 / 16, c, WF_BODY | WF_SKIN);
        for (side = -2; !wl.brick && side <= 2; side++)   /* curls */
            wl_shape(x + side * rx * 3 / 8, y + ry * (side & 1 ? 56 : 48) / 64, rx / 12, ry / 9, gs_mix(GX_INK, c, 40), WF_BODY);
        wl_shape(x, y - ry * 24 / 64, rx * 13 / 16, ry * 30 / 64, WL_FACE, WF_BODY);
    }
#elif WL_BOD == 3                                 /* the squeezebox: folds, a box for a head */
    {
        int32_t half = ry * 9 / 16, top = y - ry, fold = (2 * ry - 2 * half) / 3;
        for (i = 0; i < 4u; i++)
            wl_shape(x, y + ry - fold / 2 - (int32_t)i * fold * 7 / 8, rx * (i & 1u ? 13 : 14) / 16, fold * 5 / 8, wl_hue(wl.n > 1u ? i * wl.n / 4u : 0u), WF_BODY | WF_SIDE | WO(150));
        wl_shape(x, top + half, rx * 17 / 16, half, c, WF_BODY | WF_PRO | WF_SKIN | WF_SIDE | WO(176));
        y = top + half; ry = half;
        wl_shape(x, y + ry - ry / 12, rx * 16 / 16, ry / 9, GX_YELLOW, WF_BODY | WF_BOX);
    }
#else
    wl_shape(x, y, rx, ry, c, WF_BODY | WF_EGG | WF_SKIN | WF_SIDE | WO(176));
#endif
    if (!WL_BOD && wl.n < 2u && !wl.brick && !wl.song) {     /* spots all round it (its back has a side too), a shine */
        for (i = 0; i < 6u; i++) {
            mx = x + wl_turn((int32_t)(i * 2u + 3u) * rx * 5 / 8, rx * 15 / 16, &w);
            if (w > 24)
                wl_shape(mx, y + ry * ((int32_t)(i * 5u % 7u) - 2) / 8, rx * w / 1500, (rx < ry ? rx : ry) / 7, gs_mix(GX_INK, c, 50), WF_BODY);
        }
        wl_shape(x - rx * 5 / 9, y - ry / 2, rx / 10, ry / 7, gs_mix(GX_PAPER, c, 130), WF_BODY);
    }
    /* the face */
    my = y + ry * 3 / 10;
    mw = rx * (ee > 0 ? 100 + ee * 88 / 128 : 100 + ee * 66 / 128) / 256;   /* OO small and round .. EE from ear to ear */
    mw = ee <= 0 && mw > 1500 + ee * 6 ? 1500 + ee * 6 : mw;
    mh = mh > ry * 5 / 8 ? ry * 5 / 8 : mh;
    if (WL_BOD == 3 && mh > 200)
        mh = mh * 5 / 4, my = y + ry * 7 / 16, mw = mw * 5 / 4;
    if (ee > 0)
        mh = mh * (300 - ee) / 300;
    else if (mh > mw * (256 - ee) / 256)
        mh = mw * (256 - ee) / 256;
    for (side = -1; side <= 1; side += 2) {
        mx = x + wl_turn(side * (mw + 700), rx, &w);
        if (w > 24 && WL_BOD != 2)
            wl_shape(mx, my - 260, 420 * w / 256, 300, gs_mix(GX_PAPER, GX_RED, 0x1180u >> wl.col & 1u ? 130 : 0), WF_BODY);   /* (pale on red and orange) */
    }
    mx = x + wl_turn(0, rx * 7 / 8, &w);
    mw = mw * w / 256;
    hw = rx * 15 / 16 - (mx < x ? x - mx : mx - x);   /* (turned aside, a grin ends at its cheek) */
    mw = mw > hw ? hw : mw;
    if (w > 24 && ee < -20) {                     /* its lips, out for an OO */
        side = -ee * 3;
        wl_shape(mx, my, mw + side, mh + side * 5 / 4, GX_RED, WF_BODY | WO(150));
    }
    if (w > 24 && mh < 200 && ee >= -20) {        /* shut: a smile */
        wl_shape(mx, my, mw, 620, GX_INK, WF_BODY);
        wl_shape(mx, my - 260, mw + 100, 620, wl_hue(wl.n / 2u), WF_BODY);
    } else if (w > 24) {
        wl_shape(mx, my, mw + 120, mh + 120, GX_INK, WF_BODY);
        wl_clip(mx, my, mw, mh);
        if (ee < 48)
            wl_shape(mx, my + mh, mw * 3 / 4, mh * 3 / 4, GX_RED, WF_BODY | WF_LIT);
        else {                                    /* EE: all its teeth, shut */
            wl_shape(mx, my, mw, mh, GX_PAPER, WF_BODY);
            wl_shape(mx, my, mw, 70, GX_INK, WF_BODY | WF_BOX);
            for (side = -4; side <= 4; side++)
                wl_shape(mx + side * mw * 2 / 9, my, 60, mh, GX_INK, WF_BODY | WF_BOX);
        }
#if WL_BOD == 3
        if (ee < 48) {
            int32_t kh = mh * 9 / 16, n = mw > 900 ? 5 : 3, kw = 2 * mw / n;
            wl_shape(mx, my - mh + kh, mw, kh, GX_PAPER, WF_BODY | WF_BOX | WF_LIT);
            wl_shape(mx, my - mh + 2 * kh, mw, 50, GX_INK, WF_BODY | WF_BOX);
            for (side = 1; side < n; side++) {
                wl_shape(mx - mw + side * kw, my - mh + kh, 40, kh, GX_INK, WF_BODY | WF_BOX);
                wl_shape(mx - mw + side * kw, my - mh + kh / 2, kw / 4, kh * 3 / 4, GX_INK, WF_BODY | WF_BOX);
            }
        }
#else
        for (side = -3; ee > -20 && ee < 48 && side <= 3; side++)   /* two teeth; for the crunch, seven, and seven below */
            if (WA(CRUNCH) > 24 || side == 1 || side == -1) {
                wl_shape(mx + side * mw / 4, my - mh, mw / 5, mh / 2, GX_PAPER, WF_BODY | WF_BOX);
                if (WA(CRUNCH) > 24)
                    wl_shape(mx + side * mw / 4 + mw / 8, my + mh, mw / 9, mh / 2, GX_PAPER, WF_BODY | WF_BOX);
            }
#endif
        wl.clip[2] = 0;
    }
    /* eyes: two, or one a note */
    er = rx * 9 / (int32_t)(eyes * 8u + 14u);
    er = WL_BOD == 3 ? (er > ry * 7 / 16 ? ry * 7 / 16 : er) : er > ry / 3 ? ry / 3 : er > 1300 ? 1300 : er;
    er += er * wl.lv / 1600;
    for (i = 0; i < eyes; i++) {
        int32_t q = 2 * (int32_t)i - (int32_t)eyes + 1, ex = x + wl_turn(q * (er + 60), rx, &w), ey = y - ry * 3 / 10 + (q < 0 ? -q : q) * er / 14, ew = er * w / 256;
        if (w < 40)
            continue;
        wl_shape(ex, ey, ew, blink ? 150 : er, blink ? GX_INK : GX_PAPER, WF_BODY | WO(150));
        if (blink)
            continue;
        ex += wl.yaw.x * (ew / 64) / 256 * 64 / 100;
        ey += (wl.n ? -er : er) / 8;
        wl_shape(ex, ey, ew * 9 / 16, er * 9 / 16, GX_INK, WF_BODY);
        wl_dot(ex - ew / 5, ey - er / 4, ew / 6, GX_PAPER, WF_BODY);
    }
#if WL_BOD == 1 || WL_BOD == 2                    /* a gnome's nose */
    mx = x + wl_turn(0, rx * 17 / 16, &w);
    if (w > 24) {
        er = (rx < ry ? rx : ry) * 13 / 64;
        wl_shape(mx, y - ry / 24, er * 9 / 8, er, WL_BOD == 2 ? RGB(0xF7, 0x8C, 0x7A) : RGB(0xFF, 0xB0, 0xA0), WF_BODY | WO(150));
        wl_dot(mx - er / 3, y - ry / 24 - er / 3, er / 4, GX_PAPER, WF_BODY);
    }
#endif
#if WL_BOD == 1                                   /* what the sound is, at the tip */
    if (wl.pic == 9u)
        wl_hat(x, y - ry * 13 / 16, rx * 5 / 8 > 2700 ? 2700 : rx * 5 / 8, 0);
    else if (wl.pic == 0u)
        wl_dot(wl_tipx, wl_tipy + 100, 27 * wl.sz, wl.felt == GX_YELLOW ? GX_RED : GX_YELLOW, WF_BODY | WO(176));
    else
        wl_hat(wl_tipx, wl_tipy + 260 * wl.sz / 16, 75 * wl.sz, clamp(wl_tipy + 260 - (3 + wl.top * 8) * 64, 60 * wl.sz, 110 * wl.sz));
    return;
#endif
    /* his hat (gn_wild_look.c): it flies up when a note starts */
    hw = rx * 5 / 8 > 2700 ? 2700 : rx * 5 / 8;
    hh = y - ry * 13 / 16 - (wl.hat.x > 0 ? wl.hat.x / 4 : 0);
    mh = clamp(hh - (13 + wl.top * 8) * 64, 69 * wl.sz, 275 * wl.sz);
    wl_hat(x, hh, hw, mh);
    if (!wl.who && wl.nwait > 2u)                 /* its bobble (a third key that waits) */
        wl_ball(x + wl.lean.x / 4, hh - mh + 100, wl.wait[2]);
}

/* a row's pixels a .. b - 1: c, and inside the wave the other colour */
static void wl_ray(uint32_t r, int32_t a, int32_t b, int in, const int32_t *h)
{
    uint32_t k = WA(LIGHT) > 100 ? (uint32_t)in ^ wl.flip : 0u, c = k ? wl.ray[0] : wl.sky[0], d = k || WA(LIGHT) <= 100 ? wl.sky[1] : wl.ray[1];
    int32_t l = h[r / WL_TH], q = 240 - l;
    wl_fill(r, a, b, c);
    if (l < q)
        wl_fill(r, a > l ? a : l, b < q ? b : q, d);
}

static void wl_sky(void)
{
    uint32_t i, k, turn = wl.p4;
    int32_t r, x[8], h[8 / WL_TH], top = wl.top * 8 * 64;   /* (under the sheet) */
    for (i = 0; i < 8u / WL_TH; i++) {            /* the wave: where it begins in the rows of tiles */
        r = wl.y + (int32_t)(i * WL_TH + WL_TH / 2u) - 112;
        h[i] = wl.ring ? (120 - wl_half(r * 64, wl.ring * 64, wl_div(65536, wl.ring)) / 64 + (int32_t)WL_TW / 2) & -(int32_t)WL_TW : 120;
    }
    for (r = 0; r < 8; r++)
        wl_ray((uint32_t)r, 0, 240, 0, h);
    if (WA(LIGHT) > 100) {                        /* a sunburst of eight rays: four pairs of lines through its middle */
        for (k = 0; k < 8u; k++) {
            uint32_t an = (turn >> 3) + (k << 28);
            int32_t sn = sine_i(an);
            x[k] = wl_div(sine_i(an + 0x40000000u) * 64, sn < 0 ? (sn > -40 ? -40 : sn) : sn < 40 ? 40 : sn);   /* 1/64: across a row down */
        }
        for (r = 0; r < 8; r++) {
            int32_t dy = 2 * (wl.y + r - 112 - wl.top * 2) + 1;   /* half rows: never level */
            for (k = 0; k < 8u; k += 2u) {
                int32_t a = 120 + (dy * x[k + (dy > 0)] >> 7), b = 120 + (dy * x[k + (dy < 0)] >> 7);
                wl_ray((uint32_t)r, a, a <= b ? b : 240, 1, h);
                if (a > b)                        /* across the level: both ends */
                    wl_ray((uint32_t)r, 0, b, 1, h);
            }
        }
    }
    if (WA(LIGHT) > 40 && wl.dive < 128) {        /* the sun behind it */
        r = (50 + WA(LIGHT) / 5) * 64;
        k = gs_mix(WL_SUN[wl.sun], wl.sky[1], (uint32_t)clamp(WA(LIGHT) * 5 / 2 - 60 - wl.dive * 2, 0, 255));
        wl_dot(120 * 64, 112 * 64 + top / 4, r, gs_mix(k, wl.ray[1], 110), WF_LIT);
        wl_dot(120 * 64, 112 * 64 + top / 4, r - 9 * 64, k, WF_LIT);
    }
    if (WA(LIGHT) < 100 || wl.dive > 40)        /* night, space: stars */
        for (i = 0; i < 22u; i++) {
            uint32_t q = wl_noise(i * 91u + 5u);
            wl_dot((int32_t)(q % 240u) * 64, (int32_t)((q >> 9) % 180u) * 64, 60 + wl_sin(turn + (q << 13), 45), GX_PAPER, 0);
        }
    if (WA(LIGHT) < 100) {                        /* the moon, down with the light */
        r = 34 * 64 + top - (WA(LIGHT) > 40 ? (WA(LIGHT) - 40) * 80 : 0);
        wl_dot(200 * 64, r, 20 * 64, GX_YELLOW, WF_LIT);
        wl_dot(209 * 64, r - 4 * 64, 17 * 64, wl.sky[wl.ring > 120u], WF_LIT);
    }
    if (wl.dive) {                         /* a far planet and its ring */
        r = (wl.dive - 256) * 24;
        top = (wl.top ? 106 : 158) * 64;          /* (low on the left: the word he sings is above it) */
        wl_shape(34 * 64 + r, top, 19 * 64, 19 * 64, RGB(0xC9, 0x5C, 0xE8), 0);
        wl_shape(34 * 64 + r, top, 32 * 64, 5 * 64, GX_YELLOW, 0);
        wl_shape(34 * 64 + r, top - 128, 20 * 64, 4 * 64, RGB(0xC9, 0x5C, 0xE8), 0);
    }
}

static void wl_moon(int front)                    /* out in SPACE a moon goes round it, behind and before */
{
    uint32_t an = wl.ms * 1200000u;
    int32_t z = sine_i(an) >> 7, r = (wl.dive * 2 + z / 2) * 5 / 4, x, y;
    if (wl.dive < 60 || (z > 0) != front || wl.song)
        return;
    x = wl.cx + wl_sin(an + 0x40000000u, wl.rx + 1500);
    y = wl.cy + wl.ry / 4 + wl_sin(an, 1100);
    wl_dot(x, y, r, RGB(0xD8, 0xDC, 0xE8), WF_LIT | WO(150));
    wl_dot(x - r / 3, y - r / 4, r / 4, RGB(0xA8, 0xAE, 0xC4), WF_LIT);
    wl_dot(x + r / 3, y + r / 3, r / 5, RGB(0xA8, 0xAE, 0xC4), WF_LIT);
}

static void wl_scene(void)
{
    uint32_t i, grass = wl_night(RGB(0x2F, 0xB3, 0x5E));
    int32_t r;
    const uint16_t *fl = &cv_px[WL_FLOOR];
    if (wl.row < wl.top) {
        if (wl.sign)
            wl_sign();
        else if (wl.beat)
            wl_grid();
        else
            wl_band();
        return;
    }
    wl_sky();
    /* hills, sunk by SPACE */
    r = WL_GROUND * 64 + wl.dive * 14;
    for (i = 0; i < 2u; i++) {                    /* (they come round again as it runs) */
        int32_t x = (i ? 214 : 40) * 64 - (int32_t)(((wl.road / 256u + i * 4u) & ~7u) % 400u * 64u);   /* (turn about) */
        x += x < -100 * 64 ? 400 * 64 : 0;
        wl_shape(x, r + (i ? 24 : 20) * 64, (i ? 80 : 88) * 64, (i ? 66 : 52) * 64, gs_mix(GX_GREEN, wl.sky[2], i ? 190 : 150), WF_LIT);
    }
    for (i = 0; WA(RUN) > 40 && i < 4u; i++) {    /* the wind of its running */
        uint32_t q = wl_noise(i * 53u + 3u);
        wl_shape((int32_t)(300u - (q % 400u + wl.road / 64u * (2u + (q >> 10) % 2u)) % 400u) * 64, (wl.top * 8 + 12 + (int32_t)i * 40) * 64, WA(RUN) * 13, 70,
                 gs_mix(GX_PAPER, wl.sky[1], 170), WF_BOX | WF_LIT);
    }
    r = wl.song ? 0 : (64 - WA(SPACE)) / 2;       /* no SPACE at all: a wooden box, walls and a lid */
    if (r > 0) {
        uint32_t wood = wl_night(RGB(0xC8, 0x82, 0x44));
        wl_rect(0, 0, 240, r / 2 + 2, GX_INK);
        wl_rect(0, 0, 240, r / 2 - 1, wood);
        for (i = 0; i < 2u; i++) {
            wl_rect(i ? 238 - r : 0, 0, r + 2, 200, GX_INK);
            wl_rect(i ? 241 - r : 0, 0, r - 1, 200, wood);
            wl_rect(i ? 240 - r / 2 : r / 2, 0, 1, 200, wl_night(RGB(0x8A, 0x50, 0x22)));
        }
    }
    /* the floor */
    for (r = 0; r < 8 && wl.y + 7 >= WL_GROUND - 24; r++) {
        int32_t y = (wl.y + r) * 64;
        for (i = 0; i < 240u; i++) {
            int32_t d = y + 64 - fl[i];
            if (d > 0)
                wl_px(&cv_px[(uint32_t)r * 240u + i], d < 224 ? GX_INK : grass, d >= 64 ? 32u : (uint32_t)d / 2u);
        }
    }
    for (i = 0; WA(RUN) > 8 && i < 3u; i++)       /* the road goes by, dust flies up behind it */
        wl_shape((int32_t)(280u - (i * 100u + wl.road / 64u) % 300u) * 64, 196 * 64, 11 * 64, 80, gs_mix(GX_INK, grass, 90), WF_BOX | WF_LIT);
    for (i = 0; WA(RUN) > 60 && i < 4u; i++) {
        int32_t t = (int32_t)((wl.road / 64u + i * 24u) % 96u);
        wl_dot(wl.cx - wl.rx / 2 - t * 70, (WL_GROUND + 2) * 64 - t * 14, 220 + t * 5, gs_mix(GX_PAPER, wl.sky[1], (uint32_t)(200 - t * 2)), WF_LIT);
    }
    wl_shape(wl.cx, (WL_GROUND + 4) * 64, wl.rx - wl.hop.x / 8, 260, gs_mix(GX_INK, grass, 110), WF_LIT);   /* its shadow */
    if (wl.vow && !wl.top) {                      /* what he sings, as big as it is loud: behind him */
        static const char *const V[5] = {"OO", "OH", "AH", "EH", "EE"};
        gx_type_t t = {(39 + wl.lv / 12) * 64, 11 * 64, -90};
        wl_type();
        gx.big = 1;
        if (wl.y < 72)
            for (i = 0; i < 2u; i++, t.size -= 9 * 64, t.weight = 5 * 64, t.track = 60)
                gx_text(41 * 64, (59 - (int32_t)i * 3) * 64, &t, 1, V[wl.vow - 1u], i ? GX_PAPER : GX_INK);
        gx.big = 0;
    }
    /* ECHO: copies of it to each side as it was a moment ago, the outer two a moment before that, smaller, further off:
     * it plays, they answer. They hold still between two steps of the echo, so only it costs every frame. Then itself */
    memcpy(wl_was[2], WL_BODY_AT, WL_BODY);
    for (wl.who = (uint32_t)(wl.kit ? WA(ECHO) - WA(ECHO) / 4 : WA(ECHO) + 40) / 64u;; wl.who--) {
        static const uint8_t SZ[3] = {16, 12, 8}, DX[3] = {0, 18, 27};
        int32_t far = (int32_t)(wl.who + 1u) / 2, rx, ry, dx;
        memcpy(WL_BODY_AT, wl_was[far ? far - 1 : 2], WL_BODY);
        wl.sz = SZ[far];
        rx = wl.rx * wl.sz / 16;
        ry = wl.ry * wl.sz / 16;
        dx = (wl.rx > 4000 ? 4000 : wl.rx) * DX[far] / 16;
        dx = wl.cx + (wl.who & 1u ? dx : -dx);
        r = wl.leg - wl.leg * wl.sz / 16;
        wl.leg -= r;
        wl_push();
        if (!wl.who)
            wl_moon(0);
        wl_creature(dx, wl.cy + wl.ry - ry + r - far * far * 5 * 64 + (wl.who ? wl.up : 0), rx, ry);
        if (!wl.who)
            break;
    }
    /* the crunch's crumbs: each bite throws sixteen */
    for (i = 0; wl.brick && i < 16u; i++) {
        uint32_t q = wl_noise(i * 77u + wl.bite * 13u);
        int32_t t = wl.chew, sd = i & 1u ? 1 : -1, z = wl.brick * (24 + (int32_t)(q & 15u));
        int32_t x = wl.cx + sd * (wl.rx * 7 / 8 + t * (4 + (int32_t)((q >> 4) & 15u))), y = wl.cy + wl.ry / 3 - t * (8 + (int32_t)((q >> 8) & 31u)) + t * t / 11;
        if (y > (WL_GROUND + 4) * 64)
            y = (WL_GROUND + 4) * 64;
        wl_shape(x, y, z, z, wl_hue(wl.n ? i - (uint32_t)wl_div((int32_t)i, (int32_t)wl.n) * wl.n : 0u), WF_BOX | WO(110));
    }
    wl_moon(1);
    if (wl.kit)
        wl_friends(), wl_name();
    wl_pop();
    wl_say();
}

/* the knobs as jars, and their names: drawn only when one changes */
static uint32_t wl_panel_sig(void)
{
    uint32_t k, s = gs.lblsig + gs.lit + gs.replace * 128u + gs.rec * 64u + (gs.rec && gs.blink ? 32u : 0u) + gs.idle * 7u + (WA(LIGHT) < 128 ? (uint32_t)WA(LIGHT) << 9 : 0u);
    for (k = 0; k < 4u; k++)
        s = s * 31u + gs.amt[k] + gs.role[k] * 32u;
    return s | 1u;
}
static void wl_knobs(void)
{
    uint32_t k, r, soil = wl_night(GX_GREEN);
    for (r = 0; r < 8u; r++)
        wl_fill(r, 0, 240, soil);
    gx.x0 = 0;                                    /* (gn_type.c's letters go to the same canvas) */
    gx.y0 = wl.y;
    gx.w = 240;
    gx.h = 8;
    for (k = 0; k < 4u; k++) {
        int32_t x = (30 + 60 * (int32_t)k) * 64, y = 214 * 64, lit = (gs.lit >> k) & 1u, R = 12 * 64, amt = gs.amt[k];
        char l[12], v[12];
        str_cpy(l, gs.lbl[k], sizeof l);
        if (gs.role[k] == KR_KEEP) {              /* REC: does the beat before stay (a full jar), or go (an empty one)? */
            str_cpy(l, gs.replace ? "REPLACE" : "KEEP", sizeof l);
            amt = gs.replace ? 0 : 16;
        } else if (gs.role[k] != KR_SOUND)
            gs_knob_text(k, l, v);                /* (EDIT held: what the knob does then) */
        wl_dot(x, y, R + 130, lit ? GX_PAPER : GX_INK, 0);
        wl_dot(x, y, R, gs_mix(GX_INK, soil, 130), WF_LIT);
        wl_clip(x, y, R, R);
        wl_shape(x, y + 2 * R - amt * 2 * R / 16, R, R, k == 1u ? RGB(0x36, 0xD2, 0x7A) : GS_FIELD[k], WF_BOX | WF_LIT);
        wl.clip[2] = 0;
        gx_text(x, 239 * 64, &GS_LABEL, 1, l, lit ? GX_YELLOW : GX_PAPER);
    }
    if (gs.rec && gs.blink)
        wl_dot(120 * 64, 208 * 64, 260, GX_RED, WF_LIT);
}

/* ------------------------------------------------------------ the frame --- */
/* pixels x .. x + w - 1, y .. y + h - 1 of the row in the canvas, sent as one window */
static uint32_t wl_out(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    uint16_t *o = lcd_take(&cv_px[WL_OUT], WL_OUTS, w * h);
    uint32_t r;
    for (r = 0; r < h; r++)
        memcpy(o + r * w, &cv_px[(y + r) * 240u + x], w * 2u);
    lcd_give(x, (uint32_t)wl.y + y, w, h, o);
    return w * h;
}
/* two pixels into a tile's hash. The turn puts what a multiply leaves at the top (a green one shade up) where the next
 * pixels' blue changes most, not least: else a shade more here and one less beside it cancel, and the tile looks the same.
 * Two sums, so that a load runs beside each multiply */
#define WL_MIX(h, p) (h = (h ^ (p)) * 0x9E3779B1u, h << 13 | h >> 19)
/* the row in the canvas: its tiles that differ from what the panel holds, sent; returns the pixels */
static uint32_t wl_send(void)
{
    uint32_t tx, x, y, y0, from = WL_TN, n = 0;
    uint16_t *was = &cv_px[WL_HASH + wl.row * (8u / WL_TH) * WL_TN * 2u];
    for (y0 = 0; y0 < 8u; y0 += WL_TH)
        for (tx = 0; tx <= WL_TN; tx++) {
            int diff = 0;
            if (tx < WL_TN) {
                uint32_t h = 0x811C9DC5u, g = h;
                for (y = y0; y < y0 + WL_TH; y++) {
                    const wl_two *p = (const wl_two *)&cv_px[y * 240u + tx * WL_TW];
                    for (x = 0; x < WL_TW / 2u; x += 4u, p += 4) {
                        h = WL_MIX(h, p[0]);
                        g = WL_MIX(g, p[1]);
                        h = WL_MIX(h, p[2]);
                        g = WL_MIX(g, p[3]);
                    }
                }
                h = (h ^ h >> 15) * 0x85EBCA6Bu ^ g;
                diff = (uint16_t)h != was[0] || (uint16_t)(h >> 16) != was[1];
                *was++ = (uint16_t)h;
                *was++ = (uint16_t)(h >> 16);
            }
            if (diff && from == WL_TN)
                from = tx;
            else if (!diff && from != WL_TN) {    /* a run ends: its pixels together, one window */
                n += wl_out(from * WL_TW, y0, (tx - from) * WL_TW, WL_TH);
                from = WL_TN;
            }
        }
    return n;
}

static uint32_t wl_done;                          /* whole frames drawn (the tests) */
static void wl_draw(int all)
{
    uint32_t t0 = fm1_ticks(), begun = 0, i;
    if (all) {                                    /* the panel shows something else: every tile */
        lcd_sync();                               /* (a strip of the last page may still be going out) */
        memset(&cv_px[WL_HASH], 0, WL_HASHES * 2u);
        memset(gx_mask, 0, 240u * 8u);
        for (i = 0; i <= 256u; i++)
            cv_px[WL_ARC + i] = (uint16_t)gx_isqrt((65536u - i * i) << 12);
        wl.row = 0;
        wl.panel = wl.band = 0;
        if (!wl.rnd) {
            wl.rnd = 0xACE1u;
            wl.col = wl.sun = WL_OWN;
        }
    }
    /* a note since this frame's pose, and less than half of it drawn: it begins again, with the note (in a song they come
     * with the beat) */
    for (i = 0; wl.row && wl.row < WL_REDO && !wl.song && fm1_ms - wl.said > 60u && i < NVOICE; i++)
        if (trk[wl.part].v[i].active && (int32_t)(trk[wl.part].v[i].age - wl.age) > 0) {
            wl.row = 0;
            if (wl.jars)
                wl.panel = 0;                     /* (the knobs were still to come) */
        }
    gs_px_call = 0;
    while (gs_px_call * wl_px_ns < WL_US * 1000u && fm1_ticks() - t0 < WL_US * FM1_TICKS_PER_US) {
        if (!wl.row) {
            uint32_t sig;
            if (begun++)
                break;                            /* (a frame a call at most) */
            wl_pose();
            i = wl.song ? beat_samples() * 1000u / FS / 4u : 110u;   /* the echo's step: a sixteenth in a song */
            if (all || wl.ms - wl.tick >= i) {
                wl.tick = wl.ms;
                memcpy(wl_was[1], wl_was[0], WL_BODY);
                memcpy(wl_was[0], WL_BODY_AT, WL_BODY);
                if (all)
                    memcpy(wl_was[1], WL_BODY_AT, WL_BODY);
            }
            sig = wl_panel_sig();
            wl.jars = sig != wl.panel;
            wl.panel = sig;
            sig = wl.sign ? wl_sign_sig() : wl.beat ? wl_grid_sig() : wl.song ? wl_band_sig() : 0u;
            if (sig == wl.band)
                wl.row = wl.top;                  /* (the sheet as it was: straight to the scene) */
            else if ((wl.band = sig) != 0 && !wl.sign && !wl.beat)
                wl_clef();
        }
        wl.y = wl.row * 8;
        if (wl.row < WL_PANEL)
            wl_scene();
        else
            wl_knobs();
        gs_px_call += wl_send();
#ifdef WL_ROW_HOOK
        WL_ROW_HOOK();                            /* .. the panel holds this row now */
#endif
        if (++wl.row >= (wl.jars ? 30u : WL_PANEL)) {
            wl.row = 0;
            wl_done++;
#ifdef WL_FRAME_HOOK
            WL_FRAME_HOOK();                      /* tests/gn_wild_render.c: the panel holds one whole frame now */
#endif
        }
    }
    gs_px_total += gs_px_call;
}

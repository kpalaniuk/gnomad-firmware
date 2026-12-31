/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kyle Palaniuk */
/* The WILD page: what he wears, and the sign he holds up (gn_wild.c includes this). Each of the ten pictures is a hat
 * of its own, and each sound in a picture has its own colour of it, so every sound looks like itself: the cone, organ
 * pipes, a bell, a helmet that shoots, a whale's spout, a halo, a rain cloud, a top hat of piano keys, a propeller, and
 * headphones. Most of them play too: the louder he is, the more they do.
 *
 *   PRESETS       the next sound of the picture (outside a song: in one it is the next song)
 *   ALGORITHM     the next picture, its first sound; in a song too, for the part chosen
 *
 * He spins into it at once and holds up a sign: the sound's name as big as it fits, its picture, which of the picture's
 * sounds it is (or which picture of the ten). The sign goes by itself, sooner once a key is played. */
#define WL_NEW_MS 460u                            /* he spins into another sound */
#define WL_WHITE RGB(0xF4, 0xF6, 0xFF)
static const uint16_t WL_FELT[8] = {GX_RED, GX_YELLOW, RGB(0x36, 0xD2, 0x7A), RGB(0x6E, 0xC6, 0xFF), WL_WHITE, RGB(0xC9, 0x5C, 0xE8), RGB(0x1F, 0xB8, 0xB0), RGB(0xFF, 0x86, 0xB4)};
static const uint8_t WL_FELT0[GN_NPICS] = {0, 2, 1, 5, 3, 1, 3, 0, 7, 3};   /* a picture's first sound's */

/* the sound he is now: his hat, its colour; another one: he spins, his hat flies */
static void wl_dress(uint32_t now, int away)
{
    uint32_t snd = gn_shown(wl.part), t;
    if (snd + 1u != wl.snd) {
        away |= !wl.snd;
        wl.snd = (uint8_t)(snd + 1u);
        wl.pic = (uint8_t)(snd < GN_NSOUNDS ? gn_pic_of(snd) : 0u);
        wl.felt = WL_FELT[snd < GN_NSOUNDS ? (WL_FELT0[wl.pic] + snd - GN_GROUP[wl.pic]) & 7u : 0u];
        if (!away) {
            wl.newt = (now - 1u) | 1u;            /* (odd, and never later than now) */
            wl.hat.v += 256 * 420;
            wl.hop.v += 256 * 200;
            wl.wide.v -= 256 * 160;
            wl.blink = now + 1200u;
        }
    }
    t = now - wl.newt;
    if (wl.newt && t < WL_NEW_MS) {               /* once round, slowing */
        t = 256u - t * 256u / WL_NEW_MS;
        wl.twirl += t * t << 16;
    } else
        wl.newt = 0;
}

/* a row of round puffs as one: the ink round them all first. P: x, y, r in 1/64 of the hat's half width */
static void wl_puffs(int32_t x, int32_t y, int32_t w, const int8_t *p, uint32_t n, uint32_t c)
{
    uint32_t i, pass;
    for (pass = 0; pass < 2u; pass++)
        for (i = 0; i < n; i++)
            wl_dot(x + p[i * 3u] * w / 64, y + p[i * 3u + 1u] * w / 64, p[i * 3u + 2u] * w / 64 + (pass ? 0 : 176), pass ? c : GX_INK, WF_BODY);
}

/* a round wire, n + 1 beads of r close together, from `from` round to `to` (2^32 a turn, 0 at the top) */
static void wl_wire(int32_t x, int32_t y, int32_t rx, int32_t ry, int32_t r, uint32_t from, uint32_t to, int32_t n, uint32_t c)
{
    int32_t i, pass;
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i <= n; i++) {
            uint32_t an = from + (to - from) / (uint32_t)n * (uint32_t)i;
            wl_dot(x + wl_sin(an, rx), y - wl_sin(an + 0x40000000u, ry), pass ? r : r + 176, pass ? c : GX_INK, WF_BODY);
        }
}

/* the hat, foot at x, y: half as wide as w, h of room above */
static void wl_hat(int32_t x, int32_t y, int32_t w, int32_t h)
{
    const uint32_t O = WF_BODY | WO(176), c = wl.felt, b = c == GX_YELLOW ? GX_RED : GX_YELLOW;
    int32_t i, k, side, lv = wl.lv;
    switch (wl.pic) {
    case 1:                                       /* organ pipes: they pump */
        for (i = -2; i <= 2; i++) {
            k = h * (16 - (i < 0 ? -i : i) * 4) / 40 + (wl_sin(wl.ms * 9000000u + (uint32_t)i * 0x59000000u, lv) * h >> 11);
            wl_shape(x + i * w * 3 / 8, y - k, w / 6, k, i & 1 ? b : c, O | WF_BOX);
            wl_shape(x + i * w * 3 / 8, y - h / 5, w / 11, w / 8, GX_INK, WF_BODY);
        }
        break;
    case 2:                                       /* a bell: it swings */
        k = wl_sin(wl.ms * 7000000u, 40 + lv * 3);
        wl_dot(x - k / 2, y - h * 15 / 16, w / 6, b, O);
        wl_shape(x, y - h / 2, w * 3 / 4, h * 7 / 16, c, O | WF_EGG | WF_SIDE);
        wl_shape(x, y - h / 8, w, w / 5, c, O);
        wl_shape(x, y - h / 8, w * 3 / 4, w / 9, GX_INK, WF_BODY);
        wl_dot(x + k, y - h / 16, w / 6, b, O);
        return;
    case 3:                                       /* a helmet, two feelers: what they shoot when it is loud */
        for (side = -1; side <= 1; side += 2) {
            int32_t tx = x + side * w * 7 / 8, ty = y - h * 15 / 16;
            if (lv > 50 && !wl.who && ((wl.ms >> 7) & 1u) == (uint32_t)(side > 0))
                wl_shape(tx + side * 120 * 64, ty, 120 * 64, 130, (wl.ms >> 6) & 1u ? GX_YELLOW : GX_PAPER, WF_BOX | WF_LIT | WO(100));
            for (i = 0; i < 10; i++)
                wl_dot(x + side * (w * (26 + i * 3) / 64), y - h / 2 - h * 7 * i / 150, 9 * wl.sz, GX_INK, WF_BODY);
            wl_dot(tx, ty, w / 8 + lv, (wl.ms >> 7) & 1u ? GX_YELLOW : GX_RED, O | WF_LIT);
        }
        wl_shape(x, y - h / 4, w * 7 / 8, h * 3 / 8, c, O | WF_SIDE);
        break;
    case 4:                                       /* a whale's spout, as high as it is loud */
        k = h * (90 + lv / 2) / 256;
        wl_shape(x, y - k, w / 8, k, c, O | WF_BOX);
        for (i = 0; i < 8; i++) {
            int32_t t = (int32_t)((wl.ms / 4u + (uint32_t)i * 32u) & 255u);
            wl_dot(x + (i & 1 ? t : -t) * w / 230, y - 2 * k - h / 100 * (t * (150 - t) / 128), w / 5 - t * w / 2600, i & 2 ? WL_WHITE : c, O);
        }
        wl_shape(x, y, w / 2, w / 8, c, O);
        return;
    case 5:                                       /* a halo: it floats, it widens as he sings */
        k = w * 7 / 8 + lv * 2;
        wl_wire(x, y - h / 2 - wl_sin(wl.ms * 2200000u, 200), k, k / 4, w / 12, 0u, 0xFFFFFFFFu, 36, c);
        return;
    case 6: {                                     /* a cloud: it rains when it is loud */
        static const int8_t P[15] = {-46, -20, 22, 46, -20, 22, -24, -44, 28, 24, -48, 30, 0, -26, 28};
        for (i = 0; i < 6 && lv > 30; i++) {
            k = (int32_t)((wl.ms / 2u + (uint32_t)i * 85u) & 255u);
            wl_shape(x + (i & 1 ? 1 : -1) * w * (52 + i * 5) / 64, y + k * 24, 130, 260, RGB(0x6E, 0xC6, 0xFF), WF_BODY | WO(90));
        }
        wl_puffs(x, y, w, P, 5, c);
        return;
    }
    case 7:                                       /* a top hat, its band the keys */
        wl_shape(x, y - h * 7 / 16, w * 5 / 8, h * 7 / 16, c, O | WF_BOX | WF_SIDE);
        wl_shape(x, y - h / 4, w * 5 / 8, h / 6, GX_PAPER, O | WF_BOX);
        for (i = -2; i <= 2; i++)
            wl_shape(x + i * w / 4, y - h * (i & 1 ? 10 : 11) / 36, i & 1 ? 50 : w / 14, h / (i & 1 ? 8 : 9), GX_INK, WF_BODY | WF_BOX);
        wl_shape(x, y, w * 9 / 8, w / 6, c, O);
        return;
    case 8:                                       /* a cap with a propeller: it turns faster, the louder he is */
        k = wl_sin(wl.spin, w * 9 / 8);
        wl_shape(x, y - h * 5 / 8, w / 14, h / 4, GX_INK, WF_BODY | WF_BOX);
        wl_shape(x, y - h / 4, w * 7 / 8, h * 3 / 8, c, O);
        wl_shape(x, y - h / 4, w * 3 / 8, h * 3 / 8, b, WF_BODY);
        wl_shape(x - k / 2, y - h * 7 / 8, (k < 0 ? -k : k) / 2 + 60, w / 9, GX_RED, O);
        wl_shape(x + k / 2, y - h * 7 / 8, (k < 0 ? -k : k) / 2 + 60, w / 9, RGB(0x36, 0xD2, 0x7A), O);
        wl_dot(x, y - h * 7 / 8, w / 9, b, O);
        break;
    case 9:                                       /* headphones */
        wl_wire(x, y + w * 5 / 8, w * 25 / 16, w * 23 / 16, w / 9, 0xC8000000u, 0x38000000u, 22, c);
        for (side = -1; side <= 1; side += 2) {
            wl_shape(x + side * w * 25 / 16, y + w * 5 / 8, w / 4 + lv, w * 7 / 16 + lv, b, O);
            wl_shape(x + side * w * 25 / 16, y + w * 5 / 8, w / 9, w / 4, c, WF_BODY);
        }
        return;
    default:                                      /* the gnome's own: its tip flops behind */
        wl_shape(x, y, w, h, c, O | WF_CONE | WF_SIDE);
        wl_shape(x, y, w, w / 6, b, O);
        wl_dot(x + wl.lean.x / 4, y - h + 100, 25 * wl.sz, b, O);
        return;
    }
    wl_shape(x, y, w, w / 6, b, O);               /* the band (hat and body are two in any colour) */
}

static void wl_pop(void)                          /* the puff he spins in */
{
    uint32_t i, t = wl.ms - wl.newt;
    for (i = 0; wl.newt && i < 14u; i++) {
        uint32_t q = wl_noise(i * 37u + wl.snd), an = i * 306783378u + (q << 20);
        int32_t r = (int32_t)(t * (20u + (q & 31u))) / 4 + 3400, z = 420 - (int32_t)(t * 420u / WL_NEW_MS);
        wl_shape(wl.cx + wl_sin(an, r), wl.cy + wl_sin(an + 0x40000000u, r), z, z, i % 3u ? WL_FELT[(i + wl.snd) & 7u] : wl.felt, WF_LIT | WO(110) | (i & 1u ? WF_BOX : 0u));
    }
}

/* ------------------------------------------------------------ the sign --- */
static uint32_t wl_sign_sig(void) { return 1u << 30 | (uint32_t)wl.sign << 8 | gn_shown(gn_part()); }
static void wl_sign(void)
{
    uint32_t snd = gn_shown(gn_part()), pic = snd < GN_NSOUNDS ? gn_pic_of(snd) : 0u, i, n, at, f = gs_pic_field(pic);
    const char *s = snd < GN_NSOUNDS ? GN_SOUNDS[snd].name : gs.name;
    gx_type_t t = {Q(38), Q(5.4), 0};
    char two[2][16];
    wl_type();
    if (wl.y < 16) {
        wl_rect(0, 0, 240, 14, GX_INK);
        gx_text(6 * 64, 11 * 64, &GS_LABEL, 0, GN_PIC_NAME[pic], GX_PAPER);
        n = wl.sign > 1u ? GN_NPICS : GN_GROUP[pic + 1u] - GN_GROUP[pic];
        at = wl.sign > 1u ? pic : snd - GN_GROUP[pic];
        for (i = 0; i < n; i++)
            wl_dot((62 + 9 * (int32_t)i) * 64, 7 * 64 + 32, i == at ? 250 : 130, i == at ? GX_YELLOW : GX_PAPER, WF_LIT);
        gx_text(222 * 64, 11 * 64, &GS_LABEL, 2, wl.sign > 1u ? "ALGORITHM" : "PRESETS", GX_YELLOW);
        wl_arrow();
    }
    wl_rect(0, 14, 240, 50, GS_FIELD[f]);
    wl_rect(0, 62, 240, 2, GX_INK);
    if (wl.y < 8)
        return;
    gx_rrect(Q(7), Q(18), Q(41), Q(41), Q(8), GX_PAPER, GX_INK, Q(1.5));
    gs_tile_pic(pic, Q(7), Q(18), Q(41), GX_INK, 1);
    while (gx_text_w(&t, s) > Q(176) && t.size > Q(30))
        t.size -= Q(1);
    for (i = n = 0; s[i]; i++)                    /* too long for one line this big: two, at its (last) space */
        n = s[i] == ' ' ? i : n;
    if (gx_text_w(&t, s) <= Q(176) || !n || n > 15u) {
        while (gx_text_w(&t, s) > Q(176) && t.size > Q(12))
            t.size -= Q(1);
        gx_text(Q(145), Q(38) + t.size * 7 / 20, &t, 1, s, gs_on(f));
        return;
    }
    for (i = 0; i < n; i++)
        two[0][i] = s[i];
    two[0][n] = 0;
    str_cpy(two[1], s + n + 1u, sizeof two[1]);
    t.size = Q(27);
    t.weight = Q(4.2);
    while ((gx_text_w(&t, two[0]) > Q(176) || gx_text_w(&t, two[1]) > Q(176)) && t.size > Q(12))
        t.size -= Q(1);
    gx_text(Q(145), Q(36.5), &t, 1, two[0], gs_on(f));
    gx_text(Q(145), Q(59), &t, 1, two[1], gs_on(f));
}

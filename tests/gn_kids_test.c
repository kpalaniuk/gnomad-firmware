/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kyle Palaniuk */
/* Gnomad V2 for kids (gn_hooks.h GN_KIDS 1), on the host: Easy is the whole synth.
 *   - it starts in Easy whatever the settings record says, also one left in Advanced;
 *   - HOME + SAVE held opens the menu over Easy (never Felucca's pages): SPEAKER, LEDS, CALIBRATION, ABOUT, BACK
 *     work by PRESETS, KNOB 1, OCT+ and OCT-; HOME and BACK shut it and Easy's screen is as it was, every pixel;
 *   - the update countdown (ui.uboot, main.c's OCT- + OCT+) is drawn over any page, the menu included, and Easy's
 *     screen is whole after it is let go;
 *   - the creature untouched for ten seconds: it tries each knob (a picture: no setting moves), then sleeps; a key or a
 *     knob wakes it;
 *   - songs on the creature's page (gn_wild_song.c): PLAY with nothing recorded starts the first, PRESETS turns the five
 *     round and round, the sheet names the one that plays; a take recorded over one is never lost to PRESETS;
 *   - each button still does something on every page of the ring; a random walk of buttons, chords, knobs and keys.
 *   cc -O1 -g -w -fsanitize=address,undefined -Ibuild/gen -Ifirmware/src -Itests -o t tests/gn_kids_test.c -lm
 *   ./t [a directory for pictures] */
#define GN_ENGINES 1                              /* with Gnomad's own sounds, as the firmware is */
#include "../firmware/src/gn_engines.h"
#ifndef GN_KIDS
#define GN_KIDS 1
#endif
static void block_seen(void);
#define HOST_BLOCK() block_seen()
#include "gn_host.h"
#include "gn_png.h"

static int fails;
static const char *shots;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("    FAIL line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
#define NEL(a) (sizeof(a) / sizeof(a)[0])

/* V2 (speed): the sweep of ended notes' tokens runs only when a slot went quiet (gn_lean_voice.c gn_loose): after every
 * sound block of this whole test no quiet slot holds a token, unless the core's list was full (a queue left) */
static uint32_t blocks, tokens_left, tokens_seen, off_run;
static void block_seen(void)
{
    uint32_t t, i;
    blocks++;
    for (t = 0; t < NTRK; t++)
        for (i = 0; i < NVOICE; i++) {
            const voice_t *v = &trk[t].v[i];
            uint32_t token = (uint32_t)v->s[2] - GNC_HELD < 2u;     /* (held, releasing) */
            tokens_seen += token;
            tokens_left += token && !v->active && gnc.r == gnc.w && gnc.nev < GC_MAX_EVENTS;
        }
    off_run += gnc.orphans + gnc.steals;
}

static uint16_t kept[240 * 240];
static void keep(void) { memcpy(kept, host_screen, sizeof kept); }
static uint32_t changed(void)
{
    uint32_t i, n = 0;
    const uint16_t *p = (const uint16_t *)host_screen;
    for (i = 0; i < 240u * 240u; i++)
        n += p[i] != kept[i];
    return n;
}
static uint32_t red(uint32_t x, uint32_t y)       /* a pixel's red, 0 .. 31 */
{
    const uint16_t *p = (const uint16_t *)host_screen;
    return ((uint32_t)(uint16_t)(p[y * 240u + x] >> 8 | p[y * 240u + x] << 8)) >> 11;
}
static void shot(const char *name)
{
    static uint8_t rgb[240 * 240 * 3];
    const uint16_t *p = (const uint16_t *)host_screen;
    char path[512];
    uint32_t i;
    if (!shots)
        return;
    for (i = 0; i < 240u * 240u; i++) {
        uint32_t c = (uint32_t)(uint16_t)(p[i] >> 8 | p[i] << 8);
        rgb[i * 3u] = (uint8_t)((c >> 11) * 255u / 31u);
        rgb[i * 3u + 1u] = (uint8_t)(((c >> 5) & 63u) * 255u / 63u);
        rgb[i * 3u + 2u] = (uint8_t)((c & 31u) * 255u / 31u);
    }
    snprintf(path, sizeof path, "%s/%s.png", shots, name);
    {
        size_t z;
        uint8_t *png = gn_png(rgb, 240, 240, &z);
        FILE *f = fopen(path, "wb");
        if (f) { fwrite(png, 1, z, f); fclose(f); }
        free(png);
    }
}

static void on(uint32_t page)                          /* switched on, the start-up picture over, on this page */
{
    host_start_easy = 1;
    host_power_on();
    host_frame();
    host_key(7, 1);
    host_frame();
    host_key(7, 0);
    host_wait_ms(600);
    gn.page = (uint8_t)page;
    gn.drawn = 0;
    host_wait_ms(600);
}
static void hold(void) { host_hold_switch(2100); host_wait_ms(200); }

/* everything a press can change that a child sees or hears, but for the clock */
static uint32_t state(void)
{
    uint32_t h = 2166136261u, i;
    const uint8_t *p;
#define MIX(v) do { p = (const uint8_t *)&(v); for (i = 0; i < sizeof(v); i++) h = (h ^ p[i]) * 16777619u; } while (0)
    MIX(gn.page); MIX(song.sel); MIX(song.playing); MIX(song.rec); MIX(song.octave); MIX(ui.menu); MIX(fm1_led);
    i = gn_view(); h = (h ^ i) * 16777619u; MIX(settings);
#undef MIX
    return h;
}

/* how far two of the panel's colours are apart (0 .. 765, weighted as the eye sees them), and how bright one is, 0 .. 1000 */
static int far_by(uint32_t a, uint32_t b)
{
    int r = ((int)(a >> 11) - (int)(b >> 11)) * 255 / 31, g = ((int)(a >> 5 & 63u) - (int)(b >> 5 & 63u)) * 255 / 63, u = ((int)(a & 31u) - (int)(b & 31u)) * 255 / 31;
    int m = ((int)(a >> 11) + (int)(b >> 11)) * 255 / 62;
    return (int)sqrt((2.0 + m / 256.0) * r * r + 4.0 * g * g + (2.0 + (255 - m) / 256.0) * u * u);
}
static uint32_t lum(uint32_t c)
{
    double v[3] = {(c >> 11) / 31.0, (c >> 5 & 63u) / 63.0, (c & 31u) / 31.0};
    int i;
    for (i = 0; i < 3; i++)
        v[i] = v[i] <= 0.04045 ? v[i] / 12.92 : pow((v[i] + 0.055) / 1.055, 2.4);
    return (uint32_t)(1000.0 * (0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]) + 0.5);
}

int main(int argc, char **argv)
{
    static const uint8_t PAGES_[] = {GP_HOME, GP_PLAY, GP_WILD, GP_STEPS, GP_RECORD, GP_LOOP, GP_MIX};
    static const char *const BN[] = {"SEQ", "HOME", "PLAY", "REC", "SAVE", "ARP", "FX", "GLO", "SCL", "EDIT", "ENV", "LFO", "OCT-", "OCT+"};
    uint32_t i, k, n;
    persist_t rec;
    shots = argc > 1 ? argv[1] : 0;

    /* the start */
    on(GN_WILD_START ? GP_WILD : GP_HOME);
    CHECK(gn.on && !ui.menu, "first power-on: Easy");
    bootguard.failed = 1;                             /* (as main.c leaves it when the last start ended in a crash) */
    host_power_on();
    settings_init();
    host_start_easy = 1;
    host_frame();
    host_wait_ms(3500);
    CHECK(gn.on && gn.page == GP_HOME && gn_view() != GV_WILD, "a start after a crash: Home, the creature stays closed");
    bootguard.failed = 0;
    host_power_on();
    settings_init();
    host_start_easy = 1;
    host_frame();
    host_wait_ms(3500);
    CHECK(gn.on && gn.page == (GN_WILD_START ? GP_WILD : GP_HOME), "..and the next good start: as ever");
    GN_MODE_BYTE = (uint8_t)(GN_MODE_BYTE & ~GN_MODE_EASY);
    settings_export(&rec);
    CHECK(!(rec.favorites.factory[15][30] & GN_MODE_EASY), "(a record left in Advanced)");
    host_power_on();
    settings_import(&rec, sizeof rec);
    settings_init();
    host_start_easy = 1;
    host_frame();
    CHECK(gn.on, "a synth left in Advanced: Easy all the same");
    host_wait_ms(3500);
    CHECK(gn.on && gn_view() != GV_BOOT, "..and past the start-up picture");

    /* the menu */
    for (k = 0; k < NEL(PAGES_); k++) {
        if (PAGES_[k] == GP_WILD || PAGES_[k] == GP_HOME)
            continue;                                  /* (they move by themselves: no pixel compare) */
        on(PAGES_[k]);
        host_wait_ms(1500);
        keep();
        host_btn(B_HOME, 1), host_btn(B_SAVE, 1);
        host_wait_ms(1000);
        if (!k || PAGES_[k] == GP_PLAY) shot("kids-hold");
        host_wait_ms(1100);
        host_btn(B_HOME, 0), host_btn(B_SAVE, 0);
        host_wait_ms(300);
        CHECK(gn.on && ui.menu == 1 && changed() > 20000u, "page %u: HOME + SAVE: the menu (%u px)", PAGES_[k], changed());
        if (PAGES_[k] == GP_PLAY) shot("kids-menu");
        host_tap(B_HOME);
        host_wait_ms(900);
        CHECK(gn.on && !ui.menu && gn.page == PAGES_[k], "..HOME: shut, on page %u (%u)", PAGES_[k], gn.page);
        CHECK(changed() < 600u, "..the page whole again (%u px differ)", changed());
        if (changed() >= 600u) shot("kids-bad");
    }
    on(GP_PLAY);
    hold();
    n = settings.lowcut;
    host_tap(B_OCTUP);
    CHECK(settings.lowcut == n + 1u && ui.menu == 1, "SPEAKER: OCT+ steps it");
    {   /* the icons this build keeps are the ones it draws (icons.c, tools/gen_aa_icons.py KIDS): BACK has a 12 px cell only */
        static const uint8_t I[] = {ICON_X_SPEAKER, ICON_X_STAR_O, ICON_X_DOCTOR, ICON_X_INFO, ICON_X_COG, ICON_X_REC, ICON_X_REC_O, ICON_X_BACK};
        cv_begin(240, 24, T_BG);
        for (i = 0; i < sizeof I; i++)
            CHECK(cv_icon_on(0, 0, 16, I[i], T_TEXT, T_BG) == (I[i] == ICON_X_BACK ? 12 : 16), "icon %u is there", I[i]);
    }
    host_turn(EN_K1, -3);
    CHECK(settings.lowcut == n, "..KNOB 1 back");
    host_turn(EN_PRESET, 1);
    n = settings_leds;
    host_tap(B_OCTUP);
    CHECK(ui.menu_sel == MI_LEDS && settings_leds != n, "LEDS");
    host_tap(B_OCTUP);
    host_turn(EN_PRESET, 1), host_turn(EN_PRESET, 1);
    CHECK(ui.menu_sel == MI_ABOUT, "PRESETS to ABOUT");
    host_tap(B_OCTUP);
    host_wait_ms(100);
    CHECK(ui.menu == 2, "ABOUT opens");
    shot("kids-about");
    for (i = 0; i < 400u; i++) host_turn(EN_PRESET, 2);
    CHECK(ui.menu_scroll == menu_scroll_max() && ui.menu_scroll > 500, "..its notices to the end (%d)", ui.menu_scroll);
    shot("kids-about-end");
    host_tap(B_OCTDN);
    CHECK(ui.menu == 1, "OCT-: the list");
    host_turn(EN_PRESET, 1);
    CHECK(ui.menu_sel == MI_BACK, "BACK");
    host_tap(B_OCTUP);
    host_wait_ms(300);
    CHECK(!ui.menu && gn.on && gn.page == GP_PLAY, "..shuts it");
    hold();
    {
        static int32_t cap[FS / 4];
        host_cap = cap, host_cap_max = FS / 4, host_cap_n = 0;
        host_key(10, 1);
        host_wait_ms(200);
        host_cap = 0;
        for (i = 0, n = 0; i < host_cap_n; i++) n += (uint32_t)(cap[i] < 0 ? -cap[i] : cap[i]) >> 8;
        n = n * 256u / host_cap_n;
    }
    CHECK(n > 20, "the keys play on under the menu (%u, notes %x, track %u)", n, fm1_in.notes, song.sel);
    host_key(10, 0);
    for (i = 0; i < 5000u; i++) host_turn(EN_PRESET, 1);   /* round and round */
    CHECK(ui.menu_sel < MI_COUNT, "the list wraps");
    hold();
    CHECK(gn.on && ui.menu == 1, "HOME + SAVE again: still the menu");
    for (i = 0; i < NB; i++) {
        if (i == B_OCTDN || i == B_OCTUP) continue;
        on(GP_PLAY);
        hold();
        host_tap(i);
        host_wait_ms(200);
        CHECK(!ui.menu && gn.on, "button %u shuts the menu", i);
    }

    /* the update countdown */
    for (k = 0; k < NEL(PAGES_) + 1u; k++) {
        int menu = k == NEL(PAGES_);
        on(menu ? GP_LOOP : PAGES_[k]);
        if (menu) hold();
        host_wait_ms(1500);
        keep();
        for (i = 3; i; i--) {
            ui.uboot = (uint8_t)i;                     /* (main.c, each second of OCT- + OCT+; it sets ui.force) */
            ui.force = 1;
            host_wait_ms(300);
            CHECK(changed() > 15000u, "page %u: the countdown at %u (%u px)", k, i, changed());
        }
        if (k == 1) shot("kids-uboot");
        ui.uboot = 0;
        ui.force = 1;
        host_wait_ms(900);
        if (menu || (PAGES_[k] != GP_WILD && PAGES_[k] != GP_HOME))
            CHECK(changed() < 600u, "..let go: the page whole again (%u px differ)", changed());
        CHECK(gn.on, "..still Easy");
    }

    /* untouched: it tries the knobs itself, then sleeps, and nothing but the picture changes */
    on(GP_WILD);
    {
        static track_t was[NTRK];
        song_t g;
        host_wait_ms(8000);
        CHECK(!wl.nap, "nine seconds after it was switched on: awake");
        memcpy(was, trk, sizeof was), g = song;
        for (n = i = 0; i < 6000u && wl.nap != 2u; i++) {
            host_frame();
            n |= 1u << wl.try;
        }
        CHECK(wl.nap == 2u && (n & 30u) == 30u, "it tried all four knobs (%x), and sleeps", n);
        host_wait_ms(2000);
        shot("kids-asleep");
        CHECK(!memcmp(was[0].p, trk[0].p, sizeof was[0].p) && !memcmp(g.g, song.g, sizeof g.g), "..and no setting moved");
        host_key(9u, 1);
        host_wait_ms(200);
        CHECK(!wl.nap && wl.n == 1u, "a key wakes it");
        host_key(9u, 0);
        host_wait_ms(13000);
        CHECK(wl.nap == 1u, "it plays again");
        host_turn(EN_K1, 1);
        host_wait_ms(100);
        CHECK(!wl.nap, "a knob wakes it");
        gn.page = GP_HOME, gn.drawn = 0;
        host_wait_ms(40000);
        gn.page = GP_WILD, gn.drawn = 0;
        host_wait_ms(500);
        CHECK(gn_view() == GV_WILD && !wl.nap, "back from another page: awake");
    }
    /* chords, on the sound it opens with and on every other: three keys sound three voices, five sound five, and all of them
     * are in him (his stripes, his eyes). The two arpeggios (LASER, 8-BIT ARP) play one after the other; the drums are drums */
    on(GP_WILD);
    CHECK(gn.own[0] == 1u && !strcmp(GN_SOUNDS[0].name, "GNOME"), "it opens with GNOME");
    for (i = 0; i < GN_NSOUNDS; i++) {
        static const uint8_t K[5] = {4, 8, 11, 16, 20};
        uint32_t j, held, sung;
        if (i) {
            gn_sound_put(0, i);
            host_wait_ms(200);
        }
        CHECK(trk_vmode(&trk[0]) == V_POLY, "%s: many voices", GN_SOUNDS[i].name);
        for (k = 0; k < 5u; k++) {
            host_key(K[k], 1), host_wait_ms(k == 2u || k == 4u ? 120 : 12);
            if ((k != 2u && k != 4u) || trk[0].p[P_AMODE])
                continue;
            for (j = held = sung = 0; j < NVOICE; j++)
                held += trk[0].v[j].active && trk[0].v[j].gate;
            for (j = 0; j < GC_VOICES; j++)
                sung += (gnc.core->voice[j].h.flags & (GC_VF_ACTIVE | GC_VF_ATTACHED)) == (GC_VF_ACTIVE | GC_VF_ATTACHED);
            CHECK(held == k + 1u && (sung == k + 1u || GN_SOUNDS[i].pic == GN_KIT), "%s, %u keys: %u voices, %u in the core", GN_SOUNDS[i].name, k + 1u, held, sung);
            CHECK(wl.kit || (wl.n == k + 1u && !wl.nwait), "%s, %u keys: %u notes in him, %u waiting", GN_SOUNDS[i].name, k + 1u, wl.n, wl.nwait);
            if (!i)
                shot(k == 2u ? "kids-chord-3" : "kids-chord-5");
        }
        for (k = 0; k < 5u; k++)
            host_key(K[k], 0);
        host_wait_ms(500);
    }
    /* a chord struck again while the last one rings: eight of his voices at most (gn_size_flags.h GC_GNOME_VOICES), the new keys' all
     * among them (his are the dearest: all twelve were 110 % of the time there is) */
    gn_sound_put(0, 0);
    host_wait_ms(300);
    for (i = 0; i < 6u; i++) {
        static const uint8_t K[8] = {4, 8, 11, 16, 20, 23, 6, 13};
        uint32_t j, q, all, sung, n8 = i < 3u ? 5u : 8u;
        for (k = 0; k < n8; k++)
            host_key(K[k], 1);
        for (q = all = 0; q < 40u; q++) {
            host_audio_us(3000u);
            for (j = sung = k = 0; j < GC_VOICES; j++) {
                k += gnc.core->voice[j].h.flags & GC_VF_ACTIVE;
                sung += (gnc.core->voice[j].h.flags & GC_VF_ACTIVE) && gnc.core->voice[j].h.note_id;
            }
            all = k > all ? k : all;
        }
        CHECK(GN_VOICES == 12 && all <= 8u && sung == n8, "%u keys struck again: %u of his voices at once, %u held", n8, all, sung);
        host_wait_ms(60);
        for (k = 0; k < n8; k++)
            host_key(K[k], 0);
        host_wait_ms(90);
    }
    host_wait_ms(500);
    gn_sound_put(0, 0);                                /* a song saved before: its Gnome has one voice; loaded, he sings chords */
    trk[0].p[P_VOICE] = V_MONO;
    CHECK(!project_save(2), "(saved)");
    gn_sound_put(0, 38);
    gn_song_boot(2);
    host_wait_ms(200);
    CHECK(gn.own[0] == 1u && trk_vmode(&trk[0]) == V_POLY, "an older song's Gnome: many voices");
    /* a chord on a sound of one voice (the app can ask for it): it sings the newest, the others wait in its hands */
    on(GP_WILD);
    trk[0].p[P_VOICE] = V_MONO;
    host_key(4u, 1), host_wait_ms(100), host_key(8u, 1), host_wait_ms(100), host_key(11u, 1), host_wait_ms(200);
    CHECK(trk_vmode(&trk[0]) != V_POLY && wl.n == 1u && wl.note[0] == kb_note[11] && wl.nwait == 2u && wl.wait[0] == kb_note[4] &&
          wl.wait[1] == kb_note[8], "three keys: one sung, two wait (%u, %u)", wl.n, wl.nwait);
    host_key(11u, 0), host_wait_ms(200);
    CHECK(wl.n == 1u && wl.nwait == 1u, "one let go: one sung, one waits (%u, %u)", wl.n, wl.nwait);
    host_key(4u, 0), host_key(8u, 0), host_wait_ms(200);
    CHECK(!wl.nwait, "none held: none waits");
    gn_sound_put(0, 38);                               /* PIANO: every key sounds */
    host_wait_ms(200);
    host_key(4u, 1), host_key(8u, 1), host_key(11u, 1), host_wait_ms(200);
    CHECK(wl.n == 3u && !wl.nwait, "a sound of many voices: three sung (%u, %u)", wl.n, wl.nwait);
    host_key(4u, 0), host_key(8u, 0), host_key(11u, 0);
    /* the note's colour (C white, D green, E yellow, F blue, G red, A maroon, B light blue), and a sky it shows on:
     * golden for F, F#, A# and B; no note's colour is near a sky of its own, its sun or another note's */
    on(GP_WILD);
    for (i = 0; i < 12u; i++) {
        static const uint16_t BLUE = RGB(0x2E, 0x6C, 0xF2), DAY = RGB(0x5C, 0xB8, 0xFF), GOLD = RGB(0xFF, 0xC4, 0x45);
        host_key(4u + i, 1), host_wait_ms(900);
        k = kb_note[4u + i] % 12u;
        CHECK(wl.col == k && wl.sun == k && wl_hue(0) == WL_HUE[k] && !wl.ring && wl.gold[0] == WL_GOLD(k), "note %u: colour %u, golden sky %u", k, wl.col, wl.gold[0]);
        CHECK(WL_GOLD(k) == (k == 5u || k == 6u || k >= 10u), "..its sky");
        CHECK(WL_GOLD(k) ? far_by(WL_HUE[k], GOLD) > 90 : far_by(WL_HUE[k], BLUE) > 90 && far_by(WL_HUE[k], DAY) > 90, "..it shows on it (%d %d %d)",
              far_by(WL_HUE[k], GOLD), far_by(WL_HUE[k], BLUE), far_by(WL_HUE[k], DAY));
        CHECK(far_by(WL_HUE[k], WL_SUN[k]) > 90, "..and on its sun (%d)", far_by(WL_HUE[k], WL_SUN[k]));
        n = lum(WL_SUN[k]);
        CHECK(n >= 405u && n <= 435u, "..a sun as bright as the others (%u)", n);
        n = lum(WL_HUE[k]) + 50u;                      /* its letter: the readable one of the two (a contrast of 4 to 1 or more) */
        n = WL_LETTER(k) == GX_PAPER ? 995u * 100u / n : n * 100u / (lum(GX_INK) + 50u);
        CHECK(n >= 400u, "..its name reads on it (%u to 100)", n);
        for (n = 0; n < k; n++)
            CHECK(far_by(WL_HUE[k], WL_HUE[n]) > 45, "..far from note %u's (%d)", n, far_by(WL_HUE[k], WL_HUE[n]));
        host_key(4u + i, 0), host_wait_ms(100);
    }
    /* what it sings: AH on every key, and VOWEL goes from OO to EE on each; the word shown is the vowel sung */
    for (k = 0; k < 4u; k++) {
        static const uint8_t AT[4] = {8, 0, 16, 8}, V[4] = {3, 1, 5, 3};
        for (i = 0; i < 16u && gn.amount[0][0] != AT[k]; i++)
            host_turn(EN_K1, gn.amount[0][0] < AT[k] ? 1 : -1);
        host_wait_ms(600);
        if (k == 3u) {                                 /* (as in a song saved before V2) */
            trk[0].p[P_E7] = 12;
            host_wait_ms(200);
        }
        for (i = 0; i < 12u; i++) {
            const gc_voice *v = 0;
            host_key(4u + i, 1), host_wait_ms(400);
            for (n = 0; n < GC_VOICES; n++)
                if (gnc.core->voice[n].h.flags & GC_VF_ACTIVE && gnc.core->voice[n].h.engine == GC_GNOME &&
                    (!v || gnc.core->voice[n].h.start > v->h.start))
                    v = &gnc.core->voice[n];
            n = v ? (v->u.gn.ckey_v / 4u + 32u) / 64u + 1u : 0u;
            CHECK(wl.vow == V[k] && n == V[k], "VOWEL at %u, note %u: vowel %u shown, %u sung", AT[k], kb_note[4u + i] % 12u, wl.vow, n);
            host_key(4u + i, 0), host_wait_ms(300);
        }
    }
    trk[0].p[P_E7] = 0;
    host_wait_ms(1500);
    CHECK(!wl.vow, "silent: none");
    {   /* V2 (speed): a held note's slot ended from outside, as an engine switch does it: its NOTE_OFF in that same block */
        voice_t *v = 0;
        host_key(6, 1), host_wait_ms(100);
        for (i = 0; i < NVOICE; i++)
            if (TSEL->v[i].active && (uint32_t)TSEL->v[i].s[2] == GNC_HELD)
                v = &TSEL->v[i];
        n = gnc.orphans;
        CHECK(v != 0, "a held note's slot");
        if (v) {
            v->active = v->gate = 0, v->stage = 0, v->env = v->env_out = 0;
            host_audio_us(1000000u * CTL / FS + 1u);
            CHECK(!v->s[2] && gnc.orphans == n + 1u, "..ended from outside: swept in the next block");
        }
        host_key(6, 0), host_wait_ms(100);
    }
    /* songs */
    on(GP_WILD);
    CHECK(!wl.top && !song.playing, "free play: no sheet");
    host_tap(B_PLAY);
    host_wait_ms(1500);
    CHECK(song.playing && wl.song == 1u && wl.top == WL_BAND, "PLAY on an empty synth: the first song (%u)", wl.song);
    shot("kids-song");
    for (i = 1; i <= 11u; i++) {
        host_turn(EN_PRESET, i == 11u ? -1 : 1);
        host_wait_ms(400);
        n = (i == 11u ? 9u : i) % GN_NGROOVES + 1u;
        CHECK(song.playing && wl.song == n && gn_view() == GV_WILD, "PRESETS %u: song %u, not %u (view %u)", i, n, wl.song, gn_view());
        CHECK(song.g[G_BPM] == GN_GROOVES[n - 1u].bpm, "..at its tempo");
    }
    /* V2 (speed): the switch in the sound's own steps (seq.c, transport_req 4 then 3): the old song's notes end in a
     * block of their own, no step of either plays while the main loop loads, the new one starts on its step 0 */
    {
        uint32_t was[NTRK], moved = 0, block = 1000000u * CTL / FS + 1u, notes, tries;
        for (tries = 0; tries < 3u; tries++) {         /* the restart asked for at once, after a block, after ten */
            host_wait_ms(700);
            transport_req = 4u;
            if (tries) {
                host_audio_us(block);
                for (i = 0; i < NTRK; i++)
                    was[i] = trk[i].seq_idx;
                host_audio_us(block * (tries == 1u ? 1u : 10u));
                for (i = 0; i < NTRK; i++)
                    moved += trk[i].seq_idx != was[i];
                for (i = 0, notes = 0; i < NTRK; i++)
                    for (k = 0; k < NVOICE; k++)
                        notes += trk[i].v[k].active && trk[i].v[k].gate;
                CHECK(song.playing && seq_quiet && !transport_req && !moved && !notes, "quiet: playing, no step, no note held (%u moved, %u held)", moved, notes);
            }
            gn_gv_load(tries + 1u);
            gn.grv = (uint8_t)(tries + 2u);            /* (as gn_gv_turn) */
            CHECK(transport_req == 3u && song.playing, "loaded: the start asked for");
            for (i = 0, k = gna.mpend; i < NTRK; i++)
                k |= gnh.pending[i] | gna.pend[i] | (gnc.bound[i] != trk[i].eng_req + 1u) | (gnc.preset[i] != trk[i].preset);
            {
                uint8_t was = gn_posts;
                gn_core_host();
                CHECK(!k && gn_posts == was, "..its sounds' own knobs, pages and echo all with the core before it");
            }
            for (n = 0; transport_req && n < 40u; n++)
                host_audio_us(block);
            CHECK(n <= 2u && song.playing && !seq_quiet, "..and there %u blocks after it", n);
            for (i = 0; i < NTRK; i++)
                CHECK(trk[i].seq_idx == 0u && trk[i].seq_pos < 2u * CTL, "track %u on its step 0 (%u)", i + 1u, trk[i].seq_idx);
        }
        seq_last = 0;                                  /* a start waits for its half's last block (audio.c), a stop does not */
        transport_req = 4u;
        host_audio_us(2u * block);
        gn_gv_load(0);
        gn.grv = 1u;
        host_audio_us(12u * block);
        CHECK(transport_req == 3u && song.playing && seq_quiet == 1u, "a loaded song waits for its half's last block");
        transport_req = 2u;
        host_audio_us(2u * block);
        CHECK(!transport_req && !song.playing, "..a stop does not");
        transport_req = 1u;
        host_audio_us(12u * block);
        CHECK(transport_req == 1u && !song.playing, "..PLAY waits too");
        seq_last = 1;
        host_audio_us(2u * block);
        CHECK(!transport_req && song.playing && trk[0].seq_idx == 0u, "..and starts there, on step 0");
        host_wait_ms(700);
        transport_req = 4u;                            /* STOP while it is quiet: stopped, and PLAY plays it again */
        host_audio_us(2u * block);
        transport_req = 2u;
        host_audio_us(2u * block);
        CHECK(!song.playing && !seq_quiet, "STOP in the quiet: stopped");
        transport_req = 1u;
        host_wait_ms(700);
        CHECK(song.playing && trk[0].seq_idx && trk[3].seq_idx, "PLAY: its steps again");
    }
    for (k = 0; k < 4u; k++) {                         /* each track: what the staff shows */
        host_tap(k == 0u ? B_FX : k == 1u ? B_SCL : k == 2u ? B_ENV : B_LFO);
        host_wait_ms(300);
        CHECK(gn_part() == k && wl.part == k && wl.beat == (k == 3u), "track %u: the sheet shows %u, the drums their grid", k + 1u, wl.part + 1u);
        CHECK(k == 3u || wl.bass == (k == 2u), "..the bass clef for the bass alone");
    }
    host_tap(B_FX);
    host_tap(B_PLAY);
    host_wait_ms(700);
    CHECK(!song.playing && !wl.top, "PLAY: stopped, the sheet away");
    host_tap(B_PLAY);
    host_wait_ms(700);
    CHECK(song.playing && wl.top, "PLAY: the same song again");
    host_tap(B_REC);                                   /* a take over the lead, from bar 1 */
    for (i = 0; i < 4000u && !song.rec; i++) host_frame();
    CHECK(song.rec, "REC: recording");
    for (i = 0; i < 6u; i++) {
        host_key(4u + 2u * i, 1), host_wait_ms(200);
        host_key(4u + 2u * i, 0), host_wait_ms(120);
    }
    host_tap(B_REC);
    host_wait_ms(200);
    {
        step_t mine[NSTEP];
        memcpy(mine, trk[0].step, sizeof mine);
        CHECK(steps_sig(&trk[0]) != pat_sig[0], "(the take is on the track)");
        CHECK(wl.top && wl.song, "a take over the lead: still that song");
        n = wl.song;
        host_turn(EN_PRESET, 1);
        host_wait_ms(300);
        CHECK(!memcmp(mine, trk[0].step, sizeof mine) && wl.song == n && gn.grv & GN_GV_NO, "PRESETS: the take kept, SAVE FIRST");
        shot("kids-song-save-first");
        host_tap(B_PLAY);
        host_wait_ms(500);
        host_tap(B_SAVE);
        host_wait_ms(4000);
        CHECK(gn.saved_mine == 1u, "SAVE: SAVED, SAFE TO UNPLUG (%u)", gn.saved_mine);
        host_tap(B_PLAY);
        host_wait_ms(600);
        host_turn(EN_PRESET, 1);
        host_wait_ms(600);
        CHECK(wl.song == n % GN_NGROOVES + 1u, "..saved: the next song (%u after %u)", wl.song, n);
        shot("kids-song-saved");
    }
    on(GP_WILD);
    host_turn(EN_PRESET, 1);
    host_wait_ms(200);
    CHECK(!song.playing && gn_view() == GV_WILD && wl.sign == 1 && gn_shown(0) == 1u && wl.snd == 2u && wl.newt, "no song: PRESETS, the next sound: he spins into it, his sign says it");
    shot("kids-sign");
    host_wait_ms(GN_SIGN_MS);
    CHECK(!wl.sign && !wl.top && !wl.newt, "..the sign goes by itself");
    host_turn(EN_PRESET, 1);
    host_wait_ms(100);
    host_key(9, 1);
    host_wait_ms(GN_SIGN_KEY - 200);
    CHECK(wl.sign == 1 && wl.n == 1, "..a key: he sings, the sign stays a moment");
    host_wait_ms(400);
    CHECK(!wl.sign && wl.n == 1, "..and goes");
    host_key(9, 0);
    host_turn(EN_ALGO, 1);
    host_wait_ms(200);
    CHECK(gn_view() == GV_WILD && wl.sign == 2 && gn_shown(0) == GN_GROUP[1], "ALGORITHM: the next picture's first sound");
    host_tap(B_HOME);
    host_wait_ms(200);
    CHECK(gn.page == GP_HOME && gn_view() == GV_HOME, "..HOME, the sign up: Home at once");
    on(GP_WILD);
    {   /* every sound by the same way as in the lists: ALGORITHM a picture, PRESETS round its sounds; each its own hat */
        static uint8_t seen[GN_NSOUNDS];
        static uint32_t look[GN_NSOUNDS];
        uint32_t j, bad = 0, same = 0;
        for (k = 0; k < GN_NPICS; k++) {
            for (i = GN_GROUP[k]; i < GN_GROUP[k + 1u]; i++) {
                bad += gn_view() != GV_WILD || gn_shown(0) != i || wl.snd != i + 1u || wl.pic != k;
                seen[gn_shown(0)] = 1;
                look[i] = wl.pic | (uint32_t)wl.felt << 8;
                host_turn(EN_PRESET, 1);
                host_wait_ms(120);
            }
            bad += gn_shown(0) != GN_GROUP[k];         /* (round again) */
            host_turn(EN_ALGO, 1);
            host_wait_ms(120);
        }
        for (i = n = 0; i < GN_NSOUNDS; i++)
            for (n += seen[i], j = 0; j < i; j++)
                same += look[i] == look[j];
        CHECK(!bad && n == GN_NSOUNDS && !same, "all %u sounds on his page, each a hat of its own (%u, %u wrong, %u alike)", (unsigned)GN_NSOUNDS, n, bad, same);
    }
    on(GP_WILD);
    host_tap(B_PLAY);
    host_wait_ms(900);
    host_turn(EN_ALGO, 1);
    host_wait_ms(300);
    CHECK(song.playing && wl.song && wl.sign == 2, "a song: ALGORITHM, his sign over the sheet");
    host_turn(EN_PRESET, 1);
    host_wait_ms(300);
    CHECK(!wl.sign && gn_view() == GV_WILD, "..PRESETS: the song's again");
    /* the drums: a key, a friend */
    host_tap(B_PLAY);
    host_wait_ms(500);
    gn_sound_put(0, GN_GROUP[9]);
    for (i = 0; i < NSTEP; i++) step_clear(&trk[0].step[i]);
    host_tap(B_FX);
    host_wait_ms(600);
    CHECK(wl.kit && !wl.beat && !wl.top && wl.part == 0, "a kit, nothing recorded: he and his three friends");
    {
        static const uint8_t KEY[3] = {0, 2, 6};
        for (k = 0; k < 3u; k++) {
            uint32_t was[3];
            memcpy(was, wl.hit_t, sizeof was);
            host_key(KEY[k], 1);
            host_wait_ms(90);
            for (i = 0; i < 3u; i++)
                CHECK((wl.hit_t[i] != was[i]) == (i == k), "key %u: friend %u alone wakes", KEY[k], k);
            CHECK(k == 0u ? wl.flat > wl.clap && wl.flat > wl.tap : k == 1u ? wl.clap > wl.flat && wl.clap > wl.tap : wl.tap > wl.flat && wl.tap > wl.clap && wl.tilt,
                  "..and he stomps, claps or taps (%d %d %d)", (int)wl.flat, (int)wl.clap, (int)wl.tap);
            CHECK(wl.word && wl_fam(gn_kit_note(0, wl.word - 1u)) == k && !wl.n && !wl.nsay, "..its name said, no note's");
            shot(k == 0u ? "kids-boom" : k == 1u ? "kids-snap" : "kids-tick");
            host_key(KEY[k], 0);
            host_wait_ms(700);
        }
        for (i = n = 0; i < GN_NSOUNDS - GN_GROUP[9]; i++) {   /* each kit's sixteen pads: each family is there */
            uint32_t m = 0;
            gn_sound_put(0, GN_GROUP[9] + i);
            host_wait_ms(100);
            for (k = 0; k < 27u; k++)
                m |= 1u << wl_fam(gn_key_note(0, k));
            n += m == 7u;
        }
        CHECK(n == 5u, "all five kits have the three (%u)", n);
        gn_sound_put(0, GN_GROUP[9]);
        host_wait_ms(200);
        /* a beat: recorded, looped, on the grid as the sequencer has it */
        host_tap(B_REC);
        host_wait_ms(200);
        CHECK(wl.beat && wl.top == WL_BAND && !(wl.grid[0] | wl.grid[1] | wl.grid[2]), "REC: an empty grid, where the beat will be");
        /* its fourth knob is KEEP / REPLACE then: a full jar, an empty one (never the sound's fourth amount, nor "K4") */
        k = gn.amount[0][3];
        CHECK(gs.role[3] == KR_KEEP && !gn.replace && red(210, 206) > 24u, "..the fourth jar: KEEP, full (red %u)", red(210, 206));
        host_turn(EN_K4, 1);
        host_wait_ms(200);
        CHECK(gn.replace && red(210, 206) < 12u && red(210, 222) < 12u, "..turned: REPLACE, empty (red %u, %u)", red(210, 206), red(210, 222));
        shot("kids-replace");
        host_turn(EN_K4, -1);
        host_wait_ms(200);
        CHECK(!gn.replace && red(210, 206) > 24u && gn.amount[0][3] == k, "..and back: KEEP, the sound as it was");
        host_tap(B_PLAY);
        for (i = 0; i < 4000u && !song.rec; i++) host_frame();
        CHECK(song.rec, "PLAY: counted in, recording");
        for (k = 0; k < 6u; k++) {
            host_key(KEY[k % 3u], 1), host_wait_ms(90);
            host_key(KEY[k % 3u], 0), host_wait_ms(200);
        }
        host_tap(B_REC);
        host_wait_ms(300);
        CHECK(song.playing && wl.beat && wl.grid[0] && wl.grid[1] && wl.grid[2], "it loops: all three have steps (%x %x %x)", wl.grid[0], wl.grid[1], wl.grid[2]);
        for (i = 0; i < 16u; i++)
            for (k = 0; k < 3u; k++) {
                const step_t *s = &trk[0].step[gn_seq_pos(0) / 16u * 16u + i];
                uint32_t j, has = 0;
                for (j = 0; s->time == ST_NOTE && j < s->n; j++) has |= wl_fam(s->note[j]) == k;
                CHECK(((wl.grid[k] >> i) & 1u) == has, "step %u, friend %u: as the pattern", i, k);
            }
        shot("kids-beat");
        host_tap(B_PLAY);
        host_wait_ms(600);
        CHECK(!song.playing && wl.beat, "PLAY: stopped, all asleep in their boxes");
        CHECK(gs.role[3] == KR_SOUND, "..the fourth knob the sound's again");
    }
    gn_sound_put(0, 0);
    host_wait_ms(300);
    CHECK(!wl.kit && !wl.top, "another sound: no drums, no grid");
    on(GP_PLAY);
    host_turn(EN_PRESET, 1);
    host_wait_ms(100);
    CHECK(gn_view() == GV_PEEK, "the other pages: the lists, as before");
    on(GP_WILD);

    /* no dead button: each, tapped on each page, changes something seen or heard, or draws */
    for (k = 0; k < NEL(PAGES_); k++)
        for (i = 0; i < NB; i++) {
            uint32_t a, b = 0, c = 0, f;
            on(PAGES_[k]);
            if (!i) host_tap(B_SCL);                   /* (FX is track 1: from another track) */
            gn.page = PAGES_[k];
            host_wait_ms(1500);
            a = state();
            keep();
            host_btn(i, 1);
            for (f = 0; f < 60u; f++) {
                host_frame();
                b |= state() != a;
                if (PAGES_[k] != GP_WILD && PAGES_[k] != GP_HOME) c |= changed() > 60u;
                if (f == 8u) host_btn(i, 0);
            }
            CHECK(b || c, "page %u, button %u: nothing", PAGES_[k], i);
            CHECK(gn.on, "page %u, button %u: left Easy", PAGES_[k], i);
        }
    (void)BN;

    /* a random walk */
    for (k = 1; k <= 6u; k++) {
        uint32_t r = k * 2654435761u, menus = 0;
        on(GP_HOME);
        for (i = 0; i < 6000u; i++) {
            r = r * 1664525u + 1013904223u;
            switch ((r >> 24) % 12u) {
            case 0: case 1: case 2: host_btn((r >> 8) % NB, (r >> 16) & 1u); break;
            case 3: case 4: case 5: host_key((r >> 8) % 27u, (r >> 16) & 1u); break;
            case 6: case 7: host_enc[(r >> 8) % 7u] += (int32_t)((r >> 16) % 9u) - 4; break;
            case 8: if (!((r >> 8) % 24u)) { fm1_in.buttons = 0; hold(); } break;
            case 9: if (!((r >> 8) % 30u)) { ui.uboot = (uint8_t)((r >> 16) % 4u); ui.force = 1; } break;
            case 10: if (!((r >> 8) % 8u)) fm1_in.buttons = 0; break;
            default: host_wait_ms((r >> 8) % 90u); break;
            }
            host_frame();
            menus += ui.menu != 0;
            if (!gn.on) { CHECK(0, "walk %u step %u: left Easy", k, i); break; }
            if (ui.menu == 1 && ui.menu_sel == MI_PANEL) ui.menu_sel = 0;    /* (CALIBRATION waits for a hand) */
        }
        CHECK(menus > 20u, "walk %u: saw the menu (%u)", k, menus);
        ui.uboot = 0;
        fm1_in.buttons = 0;
        fm1_in.notes = 0;
    }
    CHECK(!tokens_left && tokens_seen && off_run, "a quiet slot kept its token (%u of %u seen in %u blocks)", tokens_left, tokens_seen, blocks);
    printf("    %u sound blocks looked at, %u swept notes, %u steals\n", blocks, gnc.orphans, gnc.steals);
    printf("gn kids tests %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}

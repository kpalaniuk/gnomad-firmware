/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kyle Palaniuk */
/* The WILD page (firmware/src/gn_wild.c) on the host: plays a script and writes the panel's picture every 45 ms.
 *   cc -O1 -w -DGN_UX_ENGINES=1 -Ibuild/gen -Ifirmware/src -Itests -o build/host-gn/gn_wild_render tests/gn_wild_render.c -lm
 *   gn_wild_render OUT WORD..      s<sound> k<1..4>=<0..16> r<1..4>=<0..16>/<ms> (turned over that time) +<key> -<key>
 *                                  b<n> (button n tapped: ui.c's order, 10 PLAY) n<1|-1> (PRESETS turned) a<1|-1> (ALGORITHM)
 *                                  w<ms> (writes frames: name, ms, pixels sent, its note) q<ms> (does not) p<name> (one picture)
 * A blit takes its time on the panel's 12 MHz SPI (1.333 us a pixel, 15 us a window) and the page's own work WORK us
 * a whole picture of 25 rows of tiles (environment, 0), a row's share as it is drawn: the main loop's frames, 15 ms or as long as the drawing took, follow from that as on the synth. */
#define GN_ENGINES 1
#include "../firmware/src/gn_engines.h"
static void hook(void);
#define WL_FRAME_HOOK hook
static void row_hook(void);
#define WL_ROW_HOOK row_hook                      /* every row: the panel holds what was drawn, to the pixel */
#ifndef GN_KIDS
#define GN_KIDS 1
#endif
#include "gn_host.h"
#include "gn_png.h"
#include <stdio.h>
static const char *out;
static unsigned nf;
static int32_t cap[4096];
static uint16_t whole[240 * 240];                 /* the last whole frame */
/* .. and how far its body jumped since the frame before, 1/64 px: the most a tear can show */
static int32_t jump_sum, jump_max, jump_n;
static int32_t at_was[20];
static unsigned beat_was[4];                      /* .. the drums' steps in it, the step played */
static void hook(void);
static void shot(const char *name)
{
    static uint8_t rgb[240 * 240 * 3];
    char p[600];
    size_t n, i;
    uint8_t *b;
    FILE *f;
    for (i = 0; i < 240 * 240; i++) {
        uint32_t c = swap16(whole[i]);
        rgb[i * 3] = (uint8_t)((c >> 11) * 255 / 31);
        rgb[i * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
        rgb[i * 3 + 2] = (uint8_t)((c & 31) * 255 / 31);
    }
    b = gn_png(rgb, 240, 240, &n);
    snprintf(p, sizeof p, "%s/%s.png", out, name);
    f = fopen(p, "wb");
    if (!f) { perror(p); exit(1); }
    fwrite(b, 1, n, f);
    fclose(f);
    free(b);
}
static double owed;                               /* us the drawing took past its 15 ms frames */
/* a frame ends inside a call: when (us), and the pixels sent till then */
static uint64_t call_px, end_px, sent_px;
static uint32_t call_n;
static double end_us;
static uint32_t end_said;                         /* .. and when the last note it shows came (fm1_ms) */
static void frame(int write)
{
    static unsigned t;
    uint32_t i;
    uint64_t p0 = host_lcd_px;
    uint32_t b0 = host_lcd_blits;
    const char *w = getenv("WORK");
    call_px = p0, call_n = b0;
    uint32_t r0 = wl.row, d0 = wl_done;
    int32_t rows;
    host_cap = cap;
    host_cap_n = 0;
    host_cap_max = 4096;
    host_frame();
    for (i = 0; i < host_cap_n; i += 2u)
        scope_buf[scope_w++ & (SCOPE_N - 1u)] = (int16_t)cap[i];
    rows = (int32_t)wl.row - (int32_t)r0 + (wl_done == d0 ? 0 : (int32_t)((wl_done - d0) * (wl.jars ? 30u : WL_PANEL)));
    owed += (host_lcd_px - p0) * 1.333 + (host_lcd_blits - b0) * 15.0 + (w && rows > 0 ? atof(w) * rows / 25 : 0) - 15000.0;
    if (owed < 0)
        owed = 0;
    if (owed > 1000.0) {                          /* the main loop was late: the clock goes on */
        host_cap_n = 0;
        host_audio_us((uint64_t)owed);
        for (i = 0; i < host_cap_n; i += 2u)
            scope_buf[scope_w++ & (SCOPE_N - 1u)] = (int16_t)cap[i];
        owed = 0;
    }
    if (write && wl_done != t) {                  /* a whole frame of the page's: its picture, its time */
        char n[32];
        t = wl_done;
        snprintf(n, sizeof n, "f%04u", nf++);
        shot(n);
        fprintf(stderr, "%s %u %u %u\n", n, (unsigned)(end_us / 1000), (unsigned)(end_px - sent_px), (unsigned)end_said);
        sent_px = end_px;
    }
}
static void row_hook(void)
{
    if (memcmp((const uint16_t *)host_screen + wl.y * 240, cv_px, 240u * 8u * 2u)) {
        fprintf(stderr, "STALE row %d\n", (int)wl.y);
        abort();
    }
}
static void hook(void)
{
    int32_t i, m = 0, y0 = wl.y;
    memcpy(whole, host_screen, sizeof whole);
    for (i = 0; i < 3; i++)
        beat_was[i] = wl.grid[i];
    beat_was[3] = wl.pos;
    end_px = host_lcd_px;
    end_said = wl.said;
    end_us = (double)host_us + (host_lcd_px - call_px) * 1.333 + (host_lcd_blits - call_n) * 15.0;
    for (i = 0; i < 20; i++) {
        int32_t at;
        wl.y = 32 + i * 8;
        wl_push();
        at = wl.cx + wl.dx[0];
        if (abs(at - at_was[i]) > m) m = abs(at - at_was[i]);
        at_was[i] = at;
    }
    wl.y = y0;
    jump_sum += m;
    jump_n++;
    if (m > jump_max) jump_max = m;
}

int main(int argc, char **argv)
{
    int i, k, v, ms;
    out = argv[1];
    host_easy_gnome();
    gn.page = GP_WILD;
    for (i = 0; i < 30; i++)
        frame(0);
    for (i = 2; i < argc; i++) {
        const char *a = argv[i];
        if (*a == 's') {
            gn_sound_put(0, (uint32_t)atoi(a + 1));
            for (k = 0; k < 40; k++) frame(0);
        } else if (*a == 'k' && sscanf(a, "k%d=%d", &k, &v) == 2) {
            host_turn(EN_K1 + k - 1, v - gn.amount[gn_part()][k - 1]);
            frame(0);
        } else if (*a == 'r' && sscanf(a, "r%d=%d/%d", &k, &v, &ms) == 3) {
            int from = gn.amount[gn_part()][k - 1], n = ms / 15, j;
            for (j = 1; j <= n; j++) {
                int d = from + (v - from) * j / n - gn.amount[gn_part()][k - 1];
                if (d) host_turn(EN_K1 + k - 1, d);
                frame(1);
            }
        } else if (*a == 'b')
            host_tap((uint32_t)atoi(a + 1));
        else if (*a == 'n')
            host_turn(EN_PRESET, atoi(a + 1));
        else if (*a == 'a')
            host_turn(EN_ALGO, atoi(a + 1));
        else if (*a == '+' || *a == '-') {
            host_key(atoi(a + 1), *a == '+');
            if (*a == '+')
                fprintf(stderr, "hit %u %u\n", (unsigned)(host_us / 1000u), (unsigned)fm1_ms);
        }
        else if (*a == 'p') {
            uint32_t d = wl_done;
            for (k = 0; k < 60 && d == wl_done; k++) frame(0);   /* (not half a frame) */
            if (d == wl_done) memcpy(whole, host_screen, sizeof whole);   /* another page is up: as it is */
            shot(a + 1);
            if (wl.beat && beat_was[3] < 16u)     /* (what a beat's picture shows) */
                fprintf(stderr, "%s step %u boom %u snap %u tick %u\n", a + 1, beat_was[3] + 1u, beat_was[0] >> beat_was[3] & 1u, beat_was[1] >> beat_was[3] & 1u,
                        beat_was[2] >> beat_was[3] & 1u);
        }
        else if (*a == 'w' || *a == 'q') {
            uint64_t p0 = host_lcd_px, t0 = host_us, end = host_us + (uint64_t)atoi(a + 1) * 1000u;
            uint32_t b0 = host_lcd_blits, d0 = wl_done;
            jump_sum = jump_max = jump_n = 0;
            while (host_us < end) frame(*a == 'w');
            d0 = wl_done - d0;
            if (d0 && getenv("STATS"))
                printf("%-10s %6u px %4u windows a frame, %5.1f ms SPI, %5.1f frames a second, jumps %4.1f px, most %4.1f\n", getenv("STATS"),
                       (unsigned)((host_lcd_px - p0) / d0), (host_lcd_blits - b0) / d0,
                       ((host_lcd_px - p0) * 1.333e-3 + (host_lcd_blits - b0) * 0.015) / d0, d0 * 1e6 / (double)(host_us - t0),
                       jump_n ? jump_sum / 64.0 / jump_n : 0.0, jump_max / 64.0);
        }
    }
    return 0;
}

/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kyle Palaniuk */
/* Gnomad (FORK.md, "V2: the creature's frames") host test: lcd.c's queue of windows, the panel's link and the audio
 * interrupt played by this file. Random windows are given (as gn_wild.c wl_out does), the interrupt's lcd_pump_irq lands
 * at random between any two accesses to the link or the clock, and other pages' lcd_blit / lcd_fill come in between.
 * Held: a transfer never starts over a running one; no pixel changes while the link reads it; the interrupt never waits
 * for a transfer (more than the 1 us the clock may be off), so the sound is never late by it; after lcd_sync the panel
 * holds exactly the picture given. tests/run_fork_tests.sh builds it: build/host-gn/gn_lcd_queue_test */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rs = 7;
static uint32_t rnd(uint32_t n) { rs = rs * 1664525u + 1013904223u; return (rs >> 8) % n; }
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); exit(1); } } while (0)

/* the clock (24 MHz ticks), the link (8 bits a 16 ticks at 12 MHz), the panel */
static uint64_t now = 1000, done, worst_irq;
static uint32_t irqs, starts_irq, wraps;
static int in_irq, armed, selected, dc, cmd, npar;
static uint8_t par[4], held[240 * 240 * 2];
static const uint8_t *src;
static uint32_t nsrc, at;
static uint16_t win[4], panel[240 * 240], want[240 * 240];
static void lcd_pump_irq(void);
static void interrupt(void)                       /* .. may land here */
{
    uint64_t t = now;
    if (!armed || in_irq || rnd(6))
        return;
    in_irq = 1;
    irqs++;
    lcd_pump_irq();
    if (now - t > worst_irq)
        worst_irq = now - t;
    in_irq = 0;
}
static uint32_t fm1_ticks(void) { now += 1u + rnd(3); interrupt(); return (uint32_t)now; }
static void take(uint8_t b)                       /* a byte at the panel */
{
    if (!dc) {
        cmd = b;
        npar = 0;
        at = 0;
        return;
    }
    if (cmd == 0x2A || cmd == 0x2B) {
        par[npar++ & 3] = b;
        if (npar == 4) {
            win[cmd == 0x2A ? 0 : 2] = (uint16_t)(par[0] << 8 | par[1]);
            win[cmd == 0x2A ? 1 : 3] = (uint16_t)(par[2] << 8 | par[3]);
        }
    } else if (cmd == 0x2C) {
        uint32_t w = win[1] - win[0] + 1u, p = at++ / 2u;
        CHECK(win[0] + p % w < 240u && win[2] + p / w <= win[3], "a pixel outside its window");
        ((uint8_t *)&panel[(win[2] + p / w) * 240u + win[0] + p % w])[(at - 1u) & 1u] = b;
    }
}
static void finish(void)                          /* the running transfer's end: what it read, and that it held still */
{
    uint32_t i;
    if (!nsrc)
        return;
    if (src)
        CHECK(!memcmp(held, src, nsrc), "pixels changed while the link read them");
    for (i = 0; i < nsrc; i++)
        take(held[i]);
    nsrc = 0;
}
static void fm1_lcd_hw_init(void) {}
static void fm1_lcd_baud(uint32_t b) { (void)b; }
static void fm1_lcd_wait(void)
{
    if (now < done)
        now = done;
    finish();
}
static void fm1_lcd_deselect(void) { CHECK(!nsrc, "deselected in a transfer"); selected = 0; interrupt(); }
static void start(const void *p, uint32_t n, int d)
{
    CHECK(!nsrc && now >= done, "a transfer over a running one");
    CHECK(n && n <= sizeof held, "length %u", n);
    starts_irq += (uint32_t)in_irq;
    selected = 1;
    dc = d;
    memcpy(held, p, n);
    src = d ? p : 0;
    nsrc = n;
    done = now + n * 16u;
}
static void fm1_lcd_send_cmd(uint8_t c) { interrupt(); start(&c, 1, 0); interrupt(); }
static void fm1_lcd_send_data(const void *p, uint32_t n) { interrupt(); start(p, n, 1); interrupt(); }
#include "../firmware/src/lcd.c"

static uint16_t ring[2048], other[240 * 32];
int main(void)
{
    uint32_t k, i, j, wins = 0, px = 0;
    lcd_init();
    armed = 1;
    for (k = 0; k < 400000u; k++) {
        uint32_t w = 8u * (1u + rnd(rnd(4) ? 6 : 30)), h = 4, x = 8u * rnd((240u - w) / 8u + 1u), y = 4u * rnd(60), q = rnd(4000);
        if (q < 8u) {                             /* another page: a strip, or a fill */
            w = 1u + rnd(240), h = 1u + rnd(32), x = rnd(241u - w), y = rnd(241u - h);
            if (q < 4u) {
                lcd_sync();
                for (i = 0; i < w * h; i++)
                    other[i] = (uint16_t)rnd(65536);
                lcd_blit(x, y, w, h, other);
                for (i = 0; i < w * h; i++)
                    want[(y + i / w) * 240u + x + i % w] = other[i];
            } else {
                uint16_t c = (uint16_t)rnd(65536);
                lcd_fill(x, y, w, h, c);
                for (i = 0; i < w * h; i++)
                    want[(y + i / w) * 240u + x + i % w] = (uint16_t)(c >> 8 | c << 8);
            }
        } else {
            uint16_t *o = lcd_take(ring, 2048, w * h);
            CHECK(o >= ring && o + w * h <= ring + 2048, "outside the ring");
            wraps += o == ring;
            for (i = 0; i < w * h; i++) {
                o[i] = (uint16_t)rnd(65536);
                want[(y + i / w) * 240u + x + i % w] = o[i];
                if (!(i & 15u))
                    now += 8, interrupt();
            }
            lcd_give(x, y, w, h, o);
            wins++;
            px += w * h;
        }
        if (!rnd(5))
            for (j = rnd(rnd(8) ? 40 : 3000); j; j--)   /* drawing: the main loop's own pumps, the interrupt's */
                now += 20, interrupt(), (void)(rnd(9) || (lcd_pump(), 0));
        if (!rnd(700)) {
            lcd_sync();
            CHECK(!nsrc && lcd_qr == lcd_qw && !lcd_busy, "lcd_sync left something");
            CHECK(!memcmp(panel, want, sizeof want), "the panel's picture, window %u", wins);
        }
    }
    lcd_sync();
    CHECK(!memcmp(panel, want, sizeof want), "the panel's picture at the end");
    /* the window alone: 11 bytes and a command's, 16 ticks each, and the clock's own steps */
    CHECK(worst_irq < 24u * 12u, "the interrupt waited %u ticks", (unsigned)worst_irq);
    CHECK(starts_irq > 1000u && wraps > 1000u, "not tried: %u starts in the interrupt, %u wraps", starts_irq, wraps);
    printf("lcd queue: %u windows, %u pixels, %u interrupts, %u transfers begun in them (at most %.1f us each), %u times round the ring; the panel's picture whole\n",
           wins, px, irqs, starts_irq, (double)worst_irq / 24.0, wraps);
    return 0;
}

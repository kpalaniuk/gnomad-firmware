/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* ST7789-class 240x240 panel on SPI1:
 * PC9 CLK, PC10 DO, PC7 CS, PC8 D/C, backlight PA2 active low. Polled DMA
 * transfers; every source buffer must be in RAM.
 * A pixel transfer is left running (lcd_busy): the next LCD access, or a write
 * to its source buffer (lcd_sync), waits for it, so the main loop works
 * while the last strip of a frame goes out.
 * Windows can also wait in a queue (lcd_give; Gnomad's WILD page): lcd_pump starts the next when the link is free, from
 * the drawing and from the audio interrupt between its blocks, so the panel fills while the sound is worked out. The
 * main loop alone adds; whoever finds the link free takes, and lcd_lock keeps the interrupt off while the main loop
 * does. lcd_sync sends what waits first, so every other access finds the queue empty. */
/* pins and SPI1: hal/fm1_lcd_hw.h */
#ifndef LCD_BAUD
#define LCD_BAUD 4u                /* lsb/(BAUD+1): 4 = 12 MHz */
#endif

static uint8_t lcd_small[64];
static volatile uint8_t lcd_busy;  /* a lcd_data DMA may still run; CS is low */

static void lcd_spin(uint32_t n)
{
    for (volatile uint32_t i = 0; i < n; i++)
        ;
}

#ifndef LCD_QUEUE                  /* with the page that uses it (gn_hooks.h, included later: GN_KIDS, GN_KIDS_WILD) */
#if (defined(GN_KIDS) && !GN_KIDS) || (defined(GN_KIDS_WILD) && !GN_KIDS_WILD)
#define LCD_QUEUE 0
#else
#define LCD_QUEUE 1
#endif
#endif
#if LCD_QUEUE
#define LCD_QN 128u                /* a power of 2 */
static struct { const uint16_t *px; uint16_t n, end; uint8_t x0, x1, y0, y1; } lcd_q[LCD_QN];
static volatile uint8_t lcd_qr, lcd_qw, lcd_lock;      /* the next to go, the next free; the main loop is at it */
static volatile uint16_t lcd_tail; /* the ring its pixels are in: free up to here */
static uint16_t lcd_head, lcd_end; /* .. the next free one; where the running transfer's end */
static uint32_t lcd_t0, lcd_due;   /* when the running transfer began, how long it takes; ticks */
static uint32_t lcd_tpx = 16u * (LCD_BAUD + 1u) * 24u / 60u;   /* a pixel's */
static uint8_t lcd_xy[8];
static uint16_t lcd_row = 0xFFFFu; /* the rows the panel's window has now (0xFFFF: not known) */

static void lcd_word(uint8_t c, const uint8_t *p)      /* a command and its four bytes, waited for */
{
    fm1_lcd_send_cmd(c);
    fm1_lcd_wait();
    if (p) {
        fm1_lcd_send_data(p, 4);
        fm1_lcd_wait();
    }
    fm1_lcd_deselect();
}
static void lcd_win(uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)   /* where the next pixels go; 5 to 9 us */
{
    uint32_t row = y0 << 8 | y1;
    lcd_xy[1] = (uint8_t)x0;
    lcd_xy[3] = (uint8_t)x1;
    lcd_word(0x2A, lcd_xy);
    if (row != lcd_row) {
        lcd_row = (uint16_t)row;
        lcd_xy[5] = (uint8_t)y0;
        lcd_xy[7] = (uint8_t)y1;
        lcd_word(0x2B, lcd_xy + 4);
    }
    lcd_word(0x2C, 0);
}
/* the running transfer done (waited for), its pixels' place is free; then the next window of the queue */
static __attribute__((noinline)) void lcd_next(void)
{
    uint32_t k = lcd_qr & (LCD_QN - 1u);
    if (lcd_busy) {
        fm1_lcd_wait();
        fm1_lcd_deselect();
        lcd_busy = 0;
        lcd_tail = lcd_end;
    }
    if (lcd_qr == lcd_qw)
        return;
    lcd_win(lcd_q[k].x0, lcd_q[k].y0, lcd_q[k].x1, lcd_q[k].y1);
    fm1_lcd_send_data(lcd_q[k].px, lcd_q[k].n * 2u);
    lcd_t0 = fm1_ticks();
    lcd_due = lcd_q[k].n * lcd_tpx + 24u;
    lcd_end = lcd_q[k].end;
    lcd_busy = 1;
    lcd_qr++;
}
/* nothing runs, or it is done: by the clock (24 MHz; the link's is 60 MHz / (LCD_BAUD + 1)), 1 us to spare. lcd_next asks
 * the link itself */
#define LCD_FREE (!lcd_busy || fm1_ticks() - lcd_t0 >= lcd_due)
static void lcd_pump_irq(void)      /* from the audio interrupt: a transfer done, the next one started */
{
    if (lcd_qr != lcd_qw && !lcd_lock && LCD_FREE)
        lcd_next();
}
#define GN_PUMP() lcd_pump_irq()     /* (gn_lean.c mix_block) */
static void lcd_pump(void)          /* from the main loop */
{
    if (lcd_qr == lcd_qw || !LCD_FREE)
        return;
    lcd_lock = 1;
    if (lcd_qr != lcd_qw && LCD_FREE)                   /* (the interrupt may have been faster) */
        lcd_next();
    lcd_lock = 0;
}
/* room for n pixels in ring[size], after what still waits there; waits for the panel when there is none */
static uint16_t *lcd_take(uint16_t *ring, uint32_t size, uint32_t n)
{
    for (;;) {
        uint32_t t, h = lcd_head;
        lcd_lock = 1;
        if (LCD_FREE && (lcd_busy || lcd_qr != lcd_qw))
            lcd_next();
        lcd_lock = 0;
        t = lcd_tail;
        if (!lcd_busy && lcd_qr == lcd_qw)
            lcd_head = lcd_tail = 0, h = t = 0;
        if (h >= t) {
            if (size - h >= n)
                break;
            if (t > n)
                lcd_head = 0;
        } else if (t - h > n)
            break;
    }
    return ring + lcd_head;
}
/* those n = w * h pixels, written now, as a window of the panel */
static void lcd_give(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint32_t k = lcd_qw & (LCD_QN - 1u);
    while ((uint8_t)(lcd_qw - lcd_qr) >= LCD_QN)
        lcd_pump();
    lcd_head = (uint16_t)(lcd_head + w * h);
    lcd_q[k].px = px;
    lcd_q[k].n = (uint16_t)(w * h);
    lcd_q[k].end = lcd_head;
    lcd_q[k].x0 = (uint8_t)x;
    lcd_q[k].x1 = (uint8_t)(x + w - 1u);
    lcd_q[k].y0 = (uint8_t)y;
    lcd_q[k].y1 = (uint8_t)(y + h - 1u);
    __asm__ volatile("" ::: "memory");                  /* (written before the interrupt may see it) */
    lcd_qw++;
    lcd_pump();
}
#endif

static void lcd_sync(void)          /* finish the running transfer (before touching its buffer), and what waits */
{
#if LCD_QUEUE
    if (lcd_qr != lcd_qw) {
        lcd_lock = 1;
        while (lcd_qr != lcd_qw)
            lcd_next();
        lcd_lock = 0;
    }
    lcd_row = 0xFFFFu;
    lcd_due = 0;                                        /* (another page's transfer next: lcd_take waits for that) */
#endif
    if (!lcd_busy)
        return;
    fm1_lcd_wait();
    fm1_lcd_deselect();
    lcd_busy = 0;
#if LCD_QUEUE
    lcd_tail = lcd_end;
#endif
}

static void lcd_cmd(uint8_t c)
{
    lcd_sync();
    fm1_lcd_send_cmd(c);
    fm1_lcd_wait();
    fm1_lcd_deselect();
}

static void lcd_data(const void *p, uint32_t n)
{
    if (!n)
        return;                    /* SPI_CNT = 0 never completes */
    lcd_sync();
    fm1_lcd_send_data(p, n);
    lcd_busy = 1;                  /* completed by lcd_sync */
}

static void lcd_window(uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
{
    lcd_sync();
#if LCD_QUEUE
    lcd_win(x0, y0, x1, y1);
#else
    lcd_small[0] = (uint8_t)(x0 >> 8);
    lcd_small[1] = (uint8_t)x0;
    lcd_small[2] = (uint8_t)(x1 >> 8);
    lcd_small[3] = (uint8_t)x1;
    lcd_cmd(0x2A);
    lcd_data(lcd_small, 4);
    lcd_small[4] = (uint8_t)(y0 >> 8);       /* own bytes: the x transfer may still read [0..3] */
    lcd_small[5] = (uint8_t)y0;
    lcd_small[6] = (uint8_t)(y1 >> 8);
    lcd_small[7] = (uint8_t)y1;
    lcd_cmd(0x2B);
    lcd_data(lcd_small + 4, 4);
    lcd_cmd(0x2C);
#endif
}

static uint16_t lcd_fillbuf[240];

static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, n, k, sw = (uint16_t)((c >> 8) | (c << 8));
    if (!w || !h || x >= 240u || y >= 240u)
        return;
    if (x + w > 240u)
        w = 240u - x;
    if (y + h > 240u)
        h = 240u - y;
    lcd_sync();
    k = 240u / w * w;                       /* whole rows per transfer (narrow fills: one DMA) */
    for (i = 0; i < k; i++)
        lcd_fillbuf[i] = (uint16_t)sw;
    lcd_window(x, y, x + w - 1u, y + h - 1u);
    for (n = w * h; n; n -= k) {
        if (k > n)
            k = n;
        lcd_data(lcd_fillbuf, k * 2u);
    }
}

static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    if (!w || !h)
        return;
    lcd_window(x, y, x + w - 1u, y + h - 1u);
    lcd_data(px, w * h * 2u);
}

/* ST7789V init: reset, then the panel's whole setup as the FM-1's own firmware sends it (porch, gate, VCOM, the
 * supplies, frame rate, both gamma curves), then 16-bit colour, scan direction and IPS inversion. The first FM-1s
 * look right with the power-on defaults; newer panels showed washed-out colours, no reds or a blank screen
 * (#339, #338, #334). Format: cmd, n, n data bytes; cmd 0x00 = wait (data byte: ~ms). */
static const uint8_t LCD_SEQ[] = {
    0x01, 0,                     /* SWRESET */
    0x00, 1, 150,
    0x28, 0,                     /* DISPOFF */
    0x00, 1, 100,
    0x11, 0,                     /* SLPOUT */
    0x00, 1, 120,
    0xB2, 5, 0x0C, 0x0C, 0x0C, 0x00, 0x33,      /* PORCTRL */
    0xB7, 1, 0x56,               /* GCTRL */
    0xBB, 1, 0x18,               /* VCOMS */
    0xC0, 1, 0x2C,               /* LCMCTRL */
    0xC2, 1, 0x01,               /* VDVVRHEN */
    0xC3, 1, 0x1F,               /* VRHS */
    0xC4, 1, 0x20,               /* VDVS */
    0xC6, 1, 0x0F,               /* FRCTRL2: 60 Hz */
    0xD0, 2, 0xA6, 0xA1,         /* PWCTRL1 */
    0xE0, 14, 0xD0, 0x0D, 0x14, 0x0B, 0x0B, 0x07, 0x3A, 0x44,
              0x50, 0x08, 0x13, 0x13, 0x2D, 0x32,       /* PVGAMCTRL */
    0xE1, 14, 0xD0, 0x0D, 0x14, 0x0B, 0x0B, 0x07, 0x3A, 0x44,
              0x50, 0x08, 0x13, 0x13, 0x2D, 0x32,       /* NVGAMCTRL */
    0x36, 1, 0x00,               /* MADCTL: top-left origin, RGB order */
    0x3A, 1, 0x55,               /* COLMOD: RGB565 */
    0xE7, 1, 0x00,               /* SPI2EN off */
    0x51, 1, 0xFF,               /* brightness */
    0x21, 0,                     /* INVON: IPS panel */
    0x13, 0,                     /* NORON */
};

static void lcd_init(void)
{
    uint32_t r, x;
    fm1_lcd_hw_init();
    lcd_spin(2000000u);
    for (r = 0; r < sizeof LCD_SEQ; r += 2u + LCD_SEQ[r + 1u]) {
        if (LCD_SEQ[r] == 0x00u) {                       /* pseudo command: wait */
            lcd_spin(LCD_SEQ[r + 2u] * 25000u);          /* ~1 ms per unit (lcd_spin(3000000) ~ 120 ms) */
            continue;
        }
        lcd_cmd(LCD_SEQ[r]);
        for (x = 0; x < LCD_SEQ[r + 1u]; x++)
            lcd_small[x] = LCD_SEQ[r + 2u + x];
        if (LCD_SEQ[r + 1u])
            lcd_data(lcd_small, LCD_SEQ[r + 1u]);
    }
    fm1_lcd_baud(LCD_BAUD);
    lcd_fill(0, 0, 240, 240, 0);
    lcd_cmd(0x29);
}

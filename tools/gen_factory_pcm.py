#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Kyle Palaniuk
# gnomad-core's scripts/gen_factory_pcm.py; only the folder is another: firmware/gnomad-content here, content/pcm there.
"""Generate the GC-FX1 factory PCM pack (SPEC/30): three original assets,
never recordings, never third-party material.

Exactly 65536 mono PCM16 little-endian frames at 44100 Hz = 131072 B:
  asset 1 "tine"   24000 frames  struck tine, root MIDI 60 (period 168
                                 frames = 262.5 Hz, +5.8 cents; patches
                                 correct with Tune -6). Frames 0..12095 are a
                                 strike (two inharmonic modes + a short
                                 filtered click) over a harmonic body that
                                 settles smoothly to 0.85 of its start;
                                 [12096, 23856) is exactly 70 periods of a
                                 constant tone (click-free loop); the last
                                 144 frames fade to zero.
  asset 2 "string" 24000 frames  plucked string, root MIDI 60 (period 168
                                 frames, as the tine): additive modal
                                 synthesis, 24 harmonics shaped by a pluck
                                 position, higher modes decaying faster, plus
                                 a 4 ms pick noise; 2000-frame end fade.
  asset 3 "knocks" 17536 frames  four 4384-frame percussive slices (log knock,
                                 glass ping, pebble rattle, soft thump), each
                                 at full level on its first frame and fading
                                 over its last 256 (100-ms slices keep useful
                                 energy inside the SPEC/30 500-ms level
                                 window).
Method: sums of exponentially decaying sinusoidal modes and filtered noise
(modal expansion, Julius O. Smith, Physical Audio Signal Processing, online
edition, https://www.dsprelated.com/freebooks/pasp/Modal_Expansion.html, as
already cited by SPEC/12). Every constant here is an authored choice.
Every asset is normalized to a 31000 peak (-0.5 dBFS): the mix bus divides
by 4 (SPEC/20), so factory PCM needs full scale to reach the SPEC/30 window.
All tonal components stay below 3.6 kHz at the root (pre-band-limited for upward
transposition, SPEC/14). Rounds with Rreal; writes <name>.pcm and factory.manifest
(id, name, frames, root, CRC32C, SHA-256);
--check verifies the committed files match a fresh generation.
"""
from __future__ import annotations

import hashlib
import math
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "firmware", "gnomad-content")
TAU = 2.0 * math.pi
SR = 44100.0


def rreal(x: float) -> int:
    return int(math.floor(abs(x) + 0.5)) * (1 if x >= 0 else -1)


def crc32c(data: bytes) -> int:
    crc = 0xFFFFFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ (0x82F63B78 & -(crc & 1))
    return crc ^ 0xFFFFFFFF


class Noise:
    """xorshift32, output in [-1, 1)."""

    def __init__(self, seed: int) -> None:
        self.x = seed & 0xFFFFFFFF

    def __call__(self) -> float:
        x = self.x
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        self.x = x
        return ((x >> 16) - 32768) / 32768.0


def tine() -> list[float]:
    n_total, period, loop0, loops = 24000, 168, 12096, 70
    loop1 = loop0 + period * loops            # 23856
    weights = [1.0, 0.34, 0.16, 0.07, 0.035, 0.015]
    nz = Noise(0x7A11E)
    lp = 0.0
    out = []
    for n in range(n_total):
        ph = TAU * (n % period) / period
        body = sum(w * math.cos((k + 1) * ph) for k, w in enumerate(weights))
        body /= sum(weights)
        if n < loop0:
            u = 1.0 - n / loop0
            a = 0.85 + 0.15 * u * u * u      # settles with zero slope
        else:
            a = 0.85
        # strike: two inharmonic modes and a short low-passed click,
        # windowed to exactly zero before the loop starts
        t = n / SR
        win = max(0.0, 1.0 - n / 9000.0) ** 2
        strike = (0.22 * math.cos(TAU * 5.93 * 262.5 * t) * math.exp(-t / 0.035)
                  + 0.10 * math.cos(TAU * 9.71 * 262.5 * t) * math.exp(-t / 0.018))
        lp += 0.25 * (nz() - lp)
        click = 0.5 * lp * math.exp(-t / 0.002)
        x = a * body + win * (strike + click)
        if n >= loop1:
            x *= (n_total - n) / (n_total - loop1)
        out.append(x)
    return out


def string() -> list[float]:
    n_total, period = 24000, 168
    f0 = SR / period
    nz = Noise(0x57121)
    pos = 0.18
    modes = []
    for k in range(1, 14):
        amp = abs(math.sin(math.pi * k * pos)) / k
        tau = 2.4 / (1.0 + 0.09 * k ** 1.6)
        modes.append((k * f0, amp, tau))
    norm = sum(m[1] for m in modes)
    hp_prev = 0.0
    out = []
    for n in range(n_total):
        t = n / SR
        x = sum(a * math.cos(TAU * f * t) * math.exp(-t / tau)
                for f, a, tau in modes) / norm
        w = nz()
        pick = (w - hp_prev) * 0.5 * math.exp(-t / 0.004)
        hp_prev = w
        x = 0.92 * x + 0.25 * pick
        if n >= n_total - 2000:
            x *= (n_total - n) / 2000.0
        out.append(x)
    return out


def knocks() -> list[float]:
    slice_len, fade = 4384, 256
    out = []
    for s in range(4):
        nz = Noise(0xB00 + 97 * s)
        lp = 0.0
        ph = 0.0
        for n in range(slice_len):
            t = n / SR
            w = nz()
            if s == 0:    # log knock: hollow wooden body
                x = (0.70 * math.cos(TAU * 180.0 * t) * math.exp(-t / 0.12)
                     + 0.35 * math.cos(TAU * 522.0 * t) * math.exp(-t / 0.06)
                     + 0.20 * math.cos(TAU * 1180.0 * t) * math.exp(-t / 0.03))
                lp += 0.3 * (w - lp)
                x += 0.35 * lp * math.exp(-t / 0.003)
            elif s == 1:  # glass ping: bright inharmonic ring
                x = (0.50 * math.cos(TAU * 2350.0 * t) * math.exp(-t / 0.15)
                     + 0.25 * math.cos(TAU * 2950.0 * t) * math.exp(-t / 0.08)
                     + 0.30 * math.cos(TAU * 1210.0 * t) * math.exp(-t / 0.12))
                lp += 0.5 * (w - lp)
                x += 0.25 * lp * math.exp(-t / 0.002)
            elif s == 2:  # pebble rattle: six clicks over 90 ms
                x = 0.0
                for k, (t0, f, g) in enumerate([(0.0, 3100.0, 1.0),
                                                (0.011, 2600.0, 0.8),
                                                (0.026, 3400.0, 0.9),
                                                (0.041, 2200.0, 0.7),
                                                (0.063, 2900.0, 0.75),
                                                (0.088, 2450.0, 0.6)]):
                    if t >= t0:
                        u = t - t0
                        x += g * math.cos(TAU * f * u) * math.exp(-u / 0.008)
                lp += 0.6 * (w - lp)
                x += 0.35 * lp * math.exp(-t / 0.05)
            else:         # soft thump: falling low sine and a breath of noise
                f = 70.0 + 70.0 * math.exp(-t / 0.025)
                ph += TAU * f / SR
                x = math.cos(ph) * math.exp(-t / 0.09)
                lp += 0.1 * (w - lp)
                x += 0.6 * lp * math.exp(-t / 0.03)
            if n >= slice_len - fade:
                x *= (slice_len - n) / fade
            out.append(x)
    return out


ASSETS = [  # id, name, frames, root key, generator, target peak
    (1, "tine", 24000, 60, tine, 31000.0),
    (2, "string", 24000, 60, string, 31000.0),
    (3, "knocks", 17536, 60, knocks, 31000.0),
]


def render(gen, frames: int, peak: float) -> bytes:
    x = gen()
    assert len(x) == frames
    if gen is knocks:  # normalize each slice to the target peak
        y = []
        for s in range(4):
            seg = x[s * 4384:(s + 1) * 4384]
            m = max(abs(v) for v in seg)
            y += [v * peak / m for v in seg]
        x = y
    else:
        m = max(abs(v) for v in x)
        x = [v * peak / m for v in x]
    out = bytearray()
    for v in x:
        q = max(-32768, min(32767, rreal(v)))
        out += (q & 0xFFFF).to_bytes(2, "little")
    return bytes(out)


def main(argv) -> int:
    check = "--check" in argv
    man = []
    total = 0
    ok = True
    for aid, name, frames, root, gen, peak in ASSETS:
        data = render(gen, frames, peak)
        total += len(data)
        man.append(f"{aid} {name} frames {frames} root {root} "
                   f"crc32c {crc32c(data)} sha256 {hashlib.sha256(data).hexdigest()}")
        path = os.path.join(OUT, name + ".pcm")
        if check:
            ok &= os.path.exists(path) and open(path, "rb").read() == data
        else:
            os.makedirs(OUT, exist_ok=True)
            open(path, "wb").write(data)
    assert total == 131072, total
    text = "\n".join(man) + f"\ntotal_bytes {total}\n"
    mpath = os.path.join(OUT, "factory.manifest")
    if check:
        ok &= os.path.exists(mpath) and open(mpath).read() == text
        print("factory pcm ok" if ok else "FACTORY PCM MISMATCH", file=sys.stderr)
        return 0 if ok else 1
    open(mpath, "w").write(text)
    print(text, end="")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

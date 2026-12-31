#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Gnomad (FORK.md, V2): no divide ahead of the test that guards it, in the code built for the synth.

The chip's compiler moves a divide out of a loop to ahead of the test that guards it (`for (..) h = n ? k / n : 0`), and
the chip stops at a divide by 0 (hal/fm1_irq.h turns that trap on). A computer answers 0 and its compiler does not move
the divide, so no host test, sanitizers included, sees it: the first frame of the WILD page ended every start on a synth
(2026-12-30, wl_sky's wave at rest). This reads the listing tools/build.py writes: every divide by a register that the
code after it compares with 0 or 1 before the register changes. A divide that needs a guard goes through wl_div (gn_wild.c).

  tests/gn_div_guard.py [build/felucca.dis]"""
import re
import sys

# Read one by one, 2026-12-30: the source divides here with no guard at all, so the divisor is never 0 (a count of steps,
# bars, tracks or columns; the host tests' sanitizers watch these), and the test after it is only a loop's own entry
KNOWN = {"trk_note_on": 2, "fm1_alnk0_irq": 2, "gn_take_tick": 1, "gs_snapshot": 1, "wl_wire": 1, "gn_draw": 1,
         "scene_loop": 1, "scene_record": 2}


def scan(lines):
    fn, code = None, {}
    for ln in lines:
        m = re.match(r"^([A-Za-z_]\w*):\s*$", ln)
        if m:
            fn = m[1]
            code[fn] = []
            continue
        m = re.match(r"^ ([0-9a-f]+):\t?\s+(?:[0-9a-f]{2} )+\s*(\S.*)$", ln.rstrip())
        if fn and m:
            code[fn].append((m[1], m[2]))
    n, hits = 0, []
    for fn, body in code.items():
        for i, (at, t) in enumerate(body):
            m = re.match(r"(r\d+) = r\d+ / (r\d+) \([su]\)", t)
            if not m:
                continue
            n += 1
            d = m[2]
            if m[1] == d:
                continue
            for to, u in body[i + 1:i + 41]:
                if re.match(rf"ifs? \(\(?{d}( & 0x[Ff]+\))? (==|!=|<=|>|<|>=) [01]\)", u):
                    hits.append((fn, at, t.split("<")[0].strip(" #"), to, u.split("<")[0].strip()))
                    break
                if re.match(rf"{d} (=|<=|[-+*&|^]=|>>=|<<=)", u) or u.startswith("call") and int(d[1:]) < 4:
                    break
    return n, hits


def check(lines):
    n, hits = scan(lines)
    seen, bad = {}, []
    for h in hits:
        seen[h[0]] = seen.get(h[0], 0) + 1
        if seen[h[0]] > KNOWN.get(h[0], 0):
            bad.append(h)
    return n, hits, bad


def self_test():
    head = "f:\n 2000000:\tf4 e1 00 64       \tr6 = r0 / r4 (u) \n"
    late = " 2000004:\t04 4a             \tif (r4 == 0) goto 20 <f+0x1C : 200001c >\n"
    fresh = " 2000004:\t44 22             \tr4 = 2 <x : 2 >\n"
    assert len(check((head + late).splitlines())[2]) == 1
    assert not check((head + fresh + late).splitlines())[2]
    assert not check(head.splitlines())[2]


def main():
    self_test()
    if len(sys.argv) < 2:
        print("gn_div_guard: the check itself is right (no listing given)")
        return 0
    with open(sys.argv[1], encoding="utf-8", errors="replace") as f:
        n, hits, bad = check(f)
    if n < 100:
        print(f"gn_div_guard: only {n} divides in {sys.argv[1]}: not a listing of the firmware")
        return 1
    for fn, at, div, to, test in bad:
        print(f"gn_div_guard: {fn} at 0x{at}: `{div}` runs before `{test}` (0x{to}): the synth stops if it is 0")
    print(f"gn_div_guard: {n} divides, {len(hits) - len(bad)} read by hand, {len(bad)} ahead of their guard")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

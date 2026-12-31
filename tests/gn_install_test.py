#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Kyle Palaniuk
"""tools/gn_install.py against the simulated FM-1 of tests/install_test.py, under the port names it really has: one command
from every firmware, after a cable that came out too, and back to V15's name. No hardware, no mido.
  python3 tests/gn_install_test.py [PACKAGE.fwsc]     (without one: a made-up package of the right shape)"""
import io
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import gn_install  # noqa: E402,F401  (first: it teaches fm1_install the name)

src = (ROOT / "tests" / "install_test.py").read_text()
end = src.index("\n\n\n", src.index("    def next(self)"))         # its simulated synth, not its checks
sim = {"__file__": str(ROOT / "tests" / "install_test.py"), "__name__": "sim"}
exec(compile(src[:end], "install_test.py", "exec"), sim)
I, Fake = sim["I"], sim["FakeFM1"]
ID = "FM-1_466623"
fails = 0


class Synth(Fake):
    """comes back from an install under the new firmware's port name"""
    new = "Gnomad Synth V2"

    def boot(self, identity, name):
        installed = self.gen and not identity.startswith("ota-")
        super().boot(identity, self.new if installed else name)


def package():
    if len(sys.argv) > 1:
        return sys.argv[1]
    raw = bytearray((k * 7 + (k >> 9)) & 0xFF for k in range(I.BLOCKS * I.BLK + 8192))
    for k in range(I.BLOCKS):
        raw[k * I.BLK + I.KEEP] = (ord(ID[k]) + k + 1) & 0xFF if k < len(ID) else 0x7D
    raw[-4096:-4096 + len(I.LOADER_MARK)] = I.LOADER_MARK
    f = tempfile.NamedTemporaryFile(suffix=".fwsc", delete=False)
    f.write(raw)
    f.close()
    return f.name


def install(what, synth, pkg, want, rc=0):
    global fails
    out = io.StringIO()
    got = I.main([pkg, "--yes"], backend=synth, out=out)
    good = got == rc and not synth.bad and synth.identity == want
    good = good and (rc or f"done: the FM-1 runs {want}" in out.getvalue())
    print(f"    {what:<58} {'ok' if good else 'FAIL'}")
    if not good:
        print(out.getvalue())
        fails += 1


pkg = package()
image = I.logical_image(open(pkg, "rb").read())
assert I.product_of(open(pkg, "rb").read()) == ID
for what, identity, name in (("over M-VAVE's V15", "FM-1_015", "FM-1"), ("over Felucca", "FM-1_910", "Felucca"),
                             ("over Gnomad V1", "FM-1_900", "Gnomad Synth V1"), ("over itself", ID, "Gnomad Synth V2")):
    install(what, Synth(image, identity, name, after_write=ID), pkg, ID)
cut = Synth(image, "FM-1_900", "Gnomad Synth V1", after_write=ID, unplug_after=7)
print("    (the cable comes out while it writes:)")
install("the script says so", cut, pkg, "ota-FM-1_900", I.EXIT["lost"])
cut.unplug_after = None
cut.boot("ota-FM-1_900", "Felucca Update")
install("plugged in again, the same command finishes it", cut, pkg, ID)
other = Synth(image, "MOXF_100", "Gnomad Synth V2", after_write=ID)
install("another model under that name is left alone", other, pkg, "MOXF_100", I.EXIT["model"])
print("gn install tests " + ("FAILED" if fails else "ok"))
sys.exit(1 if fails else 0)

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Kyle Palaniuk
"""Build Gnomad: tools/build.py with Gnomad's own package identity and name (FORK.md, "V2: the release").

  tools/gn_build.py [--name "GNOMAD V2 mine"] [--sdk DIR]

The identity (GN_FM1_ID) and the release's name (GN_NAME, GN_RELEASE) are written once, in firmware/src/gn_hooks.h.
The package's marker string and what the synth answers to an installer are both this identity, as build.py passes it to
both. tools/build.py itself is upstream's, byte for byte: without this script it makes the same app under Felucca's
development number, FM-1_900.

--name: what ABOUT, the console and the editor's INFO show (24 characters with "FELUCCA " before it). Default: the
release's, with the release's date (GN_RELEASE_DATE), so the same source gives the same bytes from any checkout, any day.
Needs what BUILDING.md lists (JIELI_TOOLCHAIN, AC79_SDK); build.sh's defaults are used when they are not set."""
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HOOKS = ROOT / "firmware" / "src" / "gn_hooks.h"


def define(name):
    m = re.findall(rf'^#define {name} "([^"]+)"', HOOKS.read_text(), re.M)
    if len(m) != 1:
        raise SystemExit(f"gn_build: {name} must be defined once in {HOOKS.relative_to(ROOT)}")
    return m[0]


def identity():
    """FM-1_<digits>: what the hub, the installers and the phone app know the firmware by"""
    i = define("GN_FM1_ID")
    if not re.fullmatch(r"FM-1_\d{1,15}", i):       # (20 characters of marker string)
        raise SystemExit(f"gn_build: {i!r} is not an FM-1 package identity")
    return i


def main(argv):
    args, name = list(argv), None
    if "--release" in args:
        raise SystemExit("gn_build: --release is Felucca's numbering (FM-1_9XY); see GN_FM1_ID in gn_hooks.h")
    if "--name" in args:
        k = args.index("--name")
        name = args[k + 1]
        del args[k:k + 2]
    date = "" if name else f'#define GN_BUILD_DATE "{define("GN_RELEASE_DATE")}"\n'     # (a build of your own: the day)
    name = name or f"{define('GN_NAME')} {define('GN_RELEASE')}"
    if len("FELUCCA " + name) > 24 or not re.fullmatch(r"[A-Z0-9 .-]+", name):
        raise SystemExit(f"gn_build: the name {name!r} must be capitals, digits, space, '.' or '-', 16 at most")
    os.environ.setdefault("JIELI_TOOLCHAIN", str(Path.home() / ".jieli" / "toolchain"))
    os.environ.setdefault("AC79_SDK", str(Path.home() / "fw-AC79_AIoT_SDK"))
    sys.path.insert(0, str(ROOT / "tools"))
    import build
    build.PRODUCT = identity()
    gen = ROOT / "build" / "gen"
    gen.mkdir(parents=True, exist_ok=True)
    (gen / "gn_name.h").write_text(f'#define FELUCCA_VERSION "{name}"\n' + date)
    print(f"gn_build: {name}, identity {build.PRODUCT}")
    sys.argv = ["build.py", *args]
    return build.main()


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

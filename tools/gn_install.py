#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Kyle Palaniuk
"""Install Gnomad (or go back from it): tools/fm1_install.py, which also knows Gnomad's USB port by its name.

  tools/gn_install.py --info                 what is connected
  tools/gn_install.py gnomad-2.0.fwsc        install it: over M-VAVE's firmware, Felucca, an older Gnomad or this one
  tools/gn_install.py FM-1.fwsc              M-VAVE's official V15 file: back to the stock firmware

The same options, steps and checks. fm1_install.py is Felucca's, byte for byte (FORK.md), and looks for its own names
only: alone it writes Gnomad and then says the FM-1 did not come back, and it finds one that runs Gnomad with
--port Gnomad, but then not the update loader of an install that was cut off."""
import re
import sys

import fm1_install

fm1_install.PORT_RE = re.compile(fm1_install.PORT_RE.pattern + "|gnomad", re.I)

if __name__ == "__main__":
    sys.exit(fm1_install.main())

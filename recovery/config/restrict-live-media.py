#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Require the configured Recovery medium before live-boot can look at other disks."""
from pathlib import Path
import sys

target = Path(sys.argv[1]) / "lib/live/boot/9990-misc-helpers.sh"
text = target.read_text()
marker = "\t# NanoPi Recovery requires its explicit live-media device.\n"
anchor = "\t# or do the scan of block devices\n"
if marker not in text:
    if text.count(anchor) != 1:
        raise SystemExit("The Debian live-boot media discovery contract changed")
    text = text.replace(anchor, marker + "\treturn 1\n\n" + anchor)
    target.write_text(text)

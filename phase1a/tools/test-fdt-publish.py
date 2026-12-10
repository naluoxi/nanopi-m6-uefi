#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Host test of the firmware's selector, raw-FV load and FDT publish entrypoint."""

import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOC = ROOT / "edk2-rockchip/Silicon/Rockchip/RK3588"
BOARD = ROOT / "edk2-rockchip/Platform/FriendlyElec/NanoPi-M6"


def extract(file, name):
    source = file.read_text()
    start = source.index(f"\n{name} (")
    left = source.index("{\n", start)
    right = source.index("\n}", left)
    return source[start:right + 2]


def main():
    platform = BOARD / "Library/RockchipPlatformLib/RockchipPlatformLib.c"
    driver = SOC / "Drivers/FdtPlatformDxe/FdtPlatformDxe.c"
    settings = (SOC / "Include/VarStoreData.h").read_text()
    modes = re.findall(r"^#define (?:FDT_COMPAT_MODE_\w+|CONFIG_TABLE_MODE_FDT)\s+[^\n]+",
                       settings, re.M)
    assert len(modes) == 4
    fixture = Path(__file__).with_name("fdt-publish-host.c").read_text()
    sections = {
        "SETTINGS": "\n".join(modes),
        "SELECTOR": "const EFI_GUID *" + extract(platform, "PlatformGetDtbFileGuid"),
        "REAL_FUNCTIONS": "\n".join(
            "static EFI_STATUS" + extract(driver, name)
            for name in ("FdtOpenIntoAlloc", "LoadPlatformFdt", "BeginRecoveryFdt", "EndRecoveryFdt")
        ),
        "INITIALIZE": "static EFI_STATUS" + extract(driver, "FdtPlatformDxeInitialize"),
    }
    for token, implementation in sections.items():
        fixture = fixture.replace(f"/* {token} */", implementation)
    with tempfile.TemporaryDirectory() as temporary:
        src = Path(temporary) / "test.c"
        exe = Path(temporary) / "test"
        src.write_text(fixture)
        subprocess.run(["cc", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                        str(src), "-lfdt", "-o", str(exe)], check=True)
        subprocess.run([str(exe), *sys.argv[1:]], check=True)


if __name__ == "__main__":
    main()

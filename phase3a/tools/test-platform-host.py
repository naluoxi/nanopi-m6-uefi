#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Run production FDT, CPU ceiling and RTC logic with host-side EFI substitutes."""

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ROCKCHIP = ROOT / "edk2-rockchip/Silicon/Rockchip"
FDT = ROCKCHIP / "RK3588/Drivers/FdtPlatformDxe/M6DevicePolicy.c"
CPU = ROCKCHIP / "RK3588/Drivers/RK3588Dxe/CpuPerformance.c"
RTC = ROOT / "edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/Setup/Rtc.c"


def function(path, name):
    source = path.read_text()
    start = source.index(f"\n{name} (")
    return source[start:source.index("\n}", start) + 2]


def main():
    tests = Path(__file__).with_suffix(".c").read_text()
    tests = tests.replace("/* FDT_IMPL */", "\n".join(
        line for line in FDT.read_text().splitlines() if not line.startswith("#include")))
    tests = tests.replace("/* FDT_TRANSACTION */", "static void" + function(
        FDT.with_name("FdtPlatformDxe.c"), "ApplyM6DevicePolicy"))
    tests = tests.replace("/* CPU_IMPL */", "void" + function(CPU, "ApplyM6CpuPolicy"))
    for name, return_type in (
        ("DaysInMonth", "static UINT8"), ("ValidDate", "static BOOLEAN"),
        ("ValidClock", "static BOOLEAN"), ("ReadSetupTime", "EFI_STATUS"),
        ("ParseFields", "static BOOLEAN"), ("CopyFields", "static void"),
        ("SecondsInCentury", "static UINT32"), ("SaveSetupTime", "EFI_STATUS"),
    ):
        tests = tests.replace(f"/* {name} */", return_type + function(RTC, name))
    with tempfile.TemporaryDirectory() as directory:
        source, executable = (Path(directory) / name for name in ("host.c", "host"))
        source.write_text(tests)
        subprocess.run(["cc", "-fshort-wchar", "-Wall", "-Wextra", "-Werror",
                        "-Wno-unused-parameter", "-I", str(ROCKCHIP / "Include"),
                        str(source), "-lfdt", "-o", str(executable)], check=True)
        subprocess.run([str(executable), *sys.argv[1:]], check=True)


if __name__ == "__main__":
    main()

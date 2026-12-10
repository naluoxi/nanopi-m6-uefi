#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Boot the separate Recovery partition through the RELEASE firmware applications."""
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "phase2a/tools"))
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "phase3a/ipxe"))
from qemu_setup import Qemu, config
from test_netboot import select
from test_qemu_setup import fresh


def order(log):
    return re.findall(rb"order=([0-9A-Fa-f,]*)", log.read_bytes())


def main():
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--disk", type=Path, required=True)
    parser.add_argument("--invalid-disk", type=Path)
    disk_args, rest = parser.parse_known_args()
    sys.argv[1:] = rest
    args = config()
    disk = disk_args.disk.resolve()

    for method in ("tools", "f12", "f11"):
        with Qemu(args.out / method, args.apps, args.qemu, args.firmware, recovery_disk=disk, memory=3072) as vm:
            vm.start("armed")
            vm.console_since("System model", 50)
            log = vm.run / "serial.log"
            original_order = order(log)[-1].rstrip(b",").upper().decode()
            if method == "tools":
                fresh(vm, "left", "left", expect="System Recovery")
                vm.capture("tools-recovery")
                fresh(vm, *(["down"] * 4), "ret", expect="Boot Override")
            else:
                fresh(vm, "esc", expect="FIXTURE READY")
                if method == "f12":
                    fresh(vm, "f12", expect="F12 One-time Boot Menu")
                    vm.console_since("NanoPi System Recovery")
                    vm.capture("f12-picker")
                    select(vm, "NanoPi System Recovery")
                    vm.capture("f12-recovery")
            if method == "f11":
                vm.key("f11")
            else:
                vm.key("left", "ret")
            vm.console_since("FIXTURE RECOVERY FDT STUB BEGIN", 25)
            vm.console_since("Linux version", 90)
            vm.console_since("root@nanopi-recovery", 100)
            vm.capture("recovery-console")
            serial = log.read_text(errors="replace")
            assert "26707a8a" in serial
            vm.uart(b"efibootmgr | grep '^BootOrder:'\r")
            vm.console_since(f"BootOrder: {original_order}", 15)

    with Qemu(args.out / "missing", args.apps, args.qemu, args.firmware) as vm:
        vm.start("fallback")
        vm.console_since("System model", 50)
        fresh(vm, "esc", expect="FIXTURE READY")
        fresh(vm, "f11", expect="System Recovery media or loader unavailable")
        vm.console_since("FIXTURE READY")
        states = order(vm.run / "serial.log")
        assert len(states) >= 2 and len(set(states)) == 1, states
        vm.capture("missing-recovery")
    if disk_args.invalid_disk:
        with Qemu(args.out / "invalid", args.apps, args.qemu, args.firmware,
                  recovery_disk=disk_args.invalid_disk) as vm:
            vm.start("fallback")
            vm.console_since("System model", 50)
            fresh(vm, "esc", expect="FIXTURE READY")
            fresh(vm, "f11", expect="FIXTURE RECOVERY FDT STUB BEGIN")
            vm.console_since("FIXTURE RECOVERY FDT STUB END")
            vm.console_since("FIXTURE READY")
            states = order(vm.run / "serial.log")
            assert len(states) >= 2 and len(set(states)) == 1, states
            vm.capture("invalid-recovery")
    (args.out / "results.txt").write_text("PASS: RELEASE Recovery launcher through Tools and F12, "
        "fixture F11 dispatch, real GPT/ESP and GRUB/Linux boot without NVMe, "
        "preserved BootOrder, and missing-media return.\n"
        + ("PASS: damaged EFI image restored the FDT scope and returned to the fixture.\n"
           if disk_args.invalid_disk else ""))


if __name__ == "__main__":
    main()

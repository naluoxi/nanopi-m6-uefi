#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise the new RTC entry over virt's real serial-only EFI console."""

import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "phase2a/tools"))
from qemu_setup import Qemu, config
from test_qemu_setup import screen


def send(vm, command, marker):
    vm.offset = (vm.run / "serial.log").stat().st_size
    vm.uart(command)
    vm.console_since(marker, timeout=15)


def main():
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware, serial_input=True) as vm:
        vm.start("serial")
        vm.console_since("RTC source", 45)
        for _ in range(8):
            vm.uart(b"\x1b[B")
            time.sleep(0.5)
        send(vm, b"\r", "System Date (YYYY-MM-DD)")
        time.sleep(0.4)
        send(vm, b"\x08" * 10 + b"2028-02-29\r", "2028-02-29 *")
        time.sleep(0.5)
        (vm.run / "rtc-terminal.txt").write_text("\n".join(screen(vm).display) + "\n")
        send(vm, b"\x1b", "Drop pending changes")
        time.sleep(0.35)
        send(vm, b"\x1b[D\r", "FIXTURE READY")
    (args.out / "results.txt").write_text(
        "PASS: serial-only date editing via arrows, backspace and CR; staged date visible; discard returned to caller.\n"
    )


if __name__ == "__main__":
    main()

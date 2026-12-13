#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Check the same EFI application through a serial-only QEMU console."""

import time

from qemu_setup import Qemu, config
from test_qemu_setup import screen


def send(vm, raw, expected):
    time.sleep(0.6)  # Let the previous frame finish writing to the same UART.
    vm.offset = (vm.run / "serial.log").stat().st_size
    vm.uart(raw)
    vm.console_since(expected, timeout=12)


def main():
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware, serial_input=True) as vm:
        vm.start("uart")
        vm.console_since("System model", timeout=50)
        send(vm, b"\x1b[C", "Device Tree Configuration")
        send(vm, b"\x1b[B" * 5 + b"\r", "Device tree compatibility")
        send(vm, b"\x1b[B", "Choose FDT, ACPI,")
        send(vm, b"\r", "ACPI only")
        send(vm, b"\x1b[B\r", "Pending changes")
        send(vm, b"\x1b", "Platform Configuration")
        (vm.run / "terminal-screen.txt").write_text("\n".join(screen(vm).display) + "\n")
        send(vm, b"\x1b", "Discard Changes")
        send(vm, b"\x1b[D", " Yes ")
        send(vm, b"\r", "FIXTURE READY")
        (args.out / "results.txt").write_text(
            "PASS: serial-only UEFI, ANSI Right/Down/Left, CR, standalone ESC, "
            "staged table edit and discard. Raw terminal output preserved.\n"
        )


if __name__ == "__main__":
    main()

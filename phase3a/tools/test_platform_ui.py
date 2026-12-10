#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise the production Setup on virt without supplying fake RK3588S hardware."""

import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "phase2a/tools"))
from qemu_setup import Qemu, config
from test_qemu_setup import fresh, screen, select, state


def accept(vm):
    fresh(vm, "left", "ret")


def text(vm, value):
    codes = {"-": "minus", ":": "shift+semicolon"}
    vm.key(*(codes.get(character, character) for character in value), delay=0.12)


def edit(vm, label, current_length, value):
    select(vm, label)
    vm.key(*(["backspace"] * current_length), delay=0.08)
    text(vm, value)
    vm.key("ret")


def assert_row(vm, label, value):
    end = time.monotonic() + 8
    while time.monotonic() < end:
        rows = screen(vm).display
        if any(label in row and value in row for row in rows):
            return
        time.sleep(0.12)
    raise AssertionError((label, value, rows))


def main():
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware) as vm:
        vm.start("initial")
        vm.console_since("System model", 45)
        vm.capture("main-rtc")
        fresh(vm, "right", "down", "down", "ret", expect="CPU Information")
        assert_row(vm, "CPU Profile", "Not available")
        vm.capture("cpu-configuration")
        fresh(vm, "ret", expect="CPU interface unavailable")
        vm.capture("cpu-details-unavailable")
        fresh(vm, "esc", "down", "ret", expect="CPU configuration unavailable")
        fresh(vm, "esc", "esc", "down", "ret", expect="Dual-role controller")
        vm.capture("usb-configuration")
        fresh(vm, "ret", expect="OTG (gadget-capable)")
        vm.capture("usb-role-selection")
        select(vm, "OTG (gadget-capable)", start_row=5)
        assert_row(vm, "Dual-role controller", "OTG")
        fresh(vm, "esc", "down", "ret", expect="GPU in OS FDT")
        vm.capture("onboard-devices")
        fresh(vm, "ret", expect="Disabled")
        fresh(vm, "down", "ret", expect="Pending changes")
        assert_row(vm, "GPU in OS FDT", "Disabled")
        fresh(vm, "down", "ret", expect="Disabled")
        fresh(vm, "down", "ret", expect="Pending changes")
        assert_row(vm, "NPU in OS FDT", "Disabled")
        fresh(vm, "esc", "down", "ret", expect="Board wiring")
        vm.capture("pcie-configuration")
        fresh(vm, "ret", expect="M-key NVMe")
        fresh(vm, "esc", "left", expect="System model")
        edit(vm, "System Date", 10, "2027-02-29")
        vm.console_since("Invalid date or time")
        vm.capture("rtc-invalid-leap-day")
        fresh(vm, "esc")
        edit(vm, "System Date", 10, "2028-02-29")
        assert_row(vm, "System Date", "2028-02-29 *")
        edit(vm, "System Time", 8, "12:34:56")
        assert_row(vm, "System Time", "12:34:56 *")
        vm.capture("rtc-date-time-staged")
        fresh(vm, "f10", expect="Commit pending settings")
        vm.capture("platform-save-confirmation")
        accept(vm)
        original = state(vm)
        fresh(vm, "ret", expect="System model")
        assert_row(vm, "System Date", "2028-02-29")
        assert_row(vm, "System Time", "12:3")
        vm.capture("rtc-gettime-readback")
        edit(vm, "System Date", 10, "2029-01-01")
        fresh(vm, "esc", expect="Drop pending changes")
        accept(vm)
        assert state(vm) == original
        fresh(vm, "ret", expect="System model")
        assert_row(vm, "System Date", "2028-02-29")
        fresh(vm, "f7")
        vm.capture("main-rtc-80x50")
        assert "Left/Right Tabs" in screen(vm, height=50).display[-2]
        vm.close()
        vm.connection = vm.channel = vm.serial = None

        vm.start("reopened")
        vm.console_since("System model", 45)
        fresh(vm, "right", "down", "down", "down", "ret", expect="Dual-role controller")
        assert_row(vm, "Dual-role controller", "OTG")
        fresh(vm, "esc", "down", "ret", expect="GPU in OS FDT")
        assert_row(vm, "GPU in OS FDT", "Disabled")
        assert_row(vm, "NPU in OS FDT", "Disabled")
        vm.capture("device-policy-persisted")
        fresh(vm, "f9", expect="Load Setup Defaults")
        vm.capture("platform-defaults-confirmation")
        accept(vm)
        assert_row(vm, "GPU in OS FDT", "Tree default")
        assert_row(vm, "NPU in OS FDT", "Tree default")
        fresh(vm, "f10", expect="Commit pending settings")
        accept(vm)
        saved = state(vm)
        assert saved[:3] == (5, 2, 0xFFFF)
        assert [n for n in saved[3] if n in original[3][-2:]] == original[3][-2:]
        fresh(vm, "ret", "right", "down", "down", "down", "ret", expect="Dual-role controller")
        assert_row(vm, "Dual-role controller", "Tree default")
        vm.capture("usb-default-after-save")
    (args.out / "results.txt").write_text(
        "PASS: real EFI RTC readback and discard, leap validation, unsupported CPU handling, "
        "platform submenus, 80x25/80x50, device variables across restart, and saved defaults.\n"
    )


if __name__ == "__main__":
    main()

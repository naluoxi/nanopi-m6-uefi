#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""QMP/HID smoke test of both UEFI applications on virt."""
import time
from qemu_setup import Qemu, config


def run(vm):
    vm.start("gop")
    vm.console_since("FIXTURE MODE", 45)
    time.sleep(1.5)

    def step(name, *keys):
        vm.key(*keys)
        time.sleep(0.25)
        return vm.capture(name).read_bytes()

    main = step("01-main")
    assert step("02-zoom", "f7") != main
    step("03-advanced", "f7", "right")
    step("04-onboard", *["down"] * 2, "ret")
    step("05-storage", "down", "ret")
    step("06-security", "esc", "esc", "right")
    boot = step("07-boot", "right")
    dialog = step("08-current", "ret")
    assert dialog != boot
    assert step("09-restore", "esc") == boot
    # Accepting the highlighted choice must not change the policy.
    step("09a-accept", "ret", "ret")
    assert (vm.run / "09a-accept.png").read_bytes() == boot
    step("09b-disks", *["down"] * 4, "ret")
    step("09c-loaders", "ret")
    step("09d-move", "f6")
    step("09e-review", "esc", "esc", "f10")
    vm.console_since("Save pending changes?")
    vm.key("esc", "esc", "left", "ret")
    vm.console_since("FIXTURE READY")
    step("10-manager", "ret", "right", "right", "right", *["down"] * 7, "ret")
    step("11-all", "f3")
    step("12-tools", "esc", "right")
    step("13-browser", "down", "ret")
    step("13a-files", "ret")
    step("13b-execute", "end", "ret")
    vm.console_since("Run EFI file?")
    vm.key("esc", "esc")
    step("14-exit", "right")
    step("15-reset", *["down"] * 3, "ret")
    vm.console_since("Restart now?")
    step("16-defaults", "esc", "f9")
    vm.key("esc", "esc")
    vm.console_since("FIXTURE READY")
    step("17-picker", "f12")
    step("18-details", "f1")
    vm.offset = (vm.run / "serial.log").stat().st_size
    vm.key("esc", "ret")
    vm.console_since("FIXTURE TARGET ENTERED", 6)
    step("19-return")
    vm.key("esc")
    vm.console_since("FIXTURE READY")
    print("PASS: overlay restoration and direct launch to fixture, return to picker")


if __name__ == "__main__":
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware) as machine:
        run(machine)

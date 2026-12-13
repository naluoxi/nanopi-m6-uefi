#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise EFI file selection and immediate Boot#### mutations in an isolated VM."""

from qemu_setup import Qemu, config
from test_qemu_setup import fresh, screen, select, state, text


def confirm(vm):
    fresh(vm, "left", "ret", expect="Success")
    vm.key("ret")


def main():
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware) as vm:
        vm.start("entry-editor")
        vm.console_since("System model", 45)
        fresh(vm, "right", "right", "right", *(["down"] * 8), "ret", expect="EFI file systems")
        vm.capture("file-systems")
        fresh(vm, "ret", expect="TARGETB.EFI")
        vm.capture("efi-file-browser")
        select(vm, "TARGETB.EFI")
        fresh(vm, "ret", expect="Write the new Boot####")
        confirm(vm)

        fresh(vm, "up", "ret", expect="Boot Manager / BootOrder")
        select(vm, "\\TARGETB.EFI")
        fresh(vm, "ret", expect="EFI device path")
        vm.capture("entry-device-path")
        vm.key("ret")
        select(vm, "\\TARGETB.EFI")
        vm.key(*(["down"] * 1), "ret")  # Rename entry now
        fresh(vm, *(["backspace"] * len("\\TARGETB.EFI")))
        text(vm, "new entry")
        fresh(vm, "ret", expect="Write this change")
        confirm(vm)
        select(vm, "new entry")
        vm.key(*(["down"] * 2), "ret")  # Toggle active now
        confirm(vm)
        assert any("[Off] new entry" in row for row in screen(vm).display)
        vm.capture("renamed-disabled-entry")

        select(vm, "new entry")
        vm.key(*(["down"] * 3), "ret")  # Delete entry now
        vm.capture("delete-confirmation")
        confirm(vm)
        assert not any("new entry" in row for row in screen(vm).display)
        fresh(vm, "esc", "esc")
        result = state(vm)
        assert result[3] == [1, 0, 2, 3, 4], result
    (args.out / "results.txt").write_text(
        "PASS: FAT filesystem and EFI file browse, create, device path, rename, "
        "active flag toggle, delete, original BootOrder restored.\n"
    )


if __name__ == "__main__":
    main()

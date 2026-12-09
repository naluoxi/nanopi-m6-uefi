#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Capture menu pages and check picker rescan, browser and sizing in real EFI."""

import shutil
import time

from qemu_setup import Qemu, config
from test_qemu_setup import fresh, screen, select, state


def snapshot(vm, name):
    vm.capture(name)
    return screen(vm).display


def test_browser(vm):
    fresh(vm, "down", "ret", expect="F12 One-time Boot Menu")
    select(vm, "Browse boot devices / EFI files")
    vm.console_since("EFI file systems")
    vm.capture("file-systems")
    fresh(vm, "ret", expect="a-directory")
    rows = snapshot(vm, "browser-root")
    assert not any("Parent directory" in row for row in rows)
    folders = [next(i for i, row in enumerate(rows) if f"[{name}-directory]" in row) for name in ("a", "z")]
    file_index = next(i for i, row in enumerate(rows) if "TARGETA.EFI" in row)
    assert folders[0] < folders[1] < file_index
    select(vm, "[z-directory]")
    select(vm, "a directory with a deliberately")
    fresh(vm, "end")
    rows = snapshot(vm, "browser-scroll")
    assert any("26 / 26" in row for row in rows), rows
    fresh(vm, "f2", expect="Current location")
    vm.capture("browser-full-path")
    fresh(vm, "esc")
    fresh(vm, "f1", expect="Item details")
    vm.capture("browser-full-filename")
    assert "row is clipped.efi" in "\n".join(screen(vm).display)
    fresh(vm, "esc")
    fresh(vm, "ret", expect="Start this EFI program?")
    vm.capture("file-execution-confirmation")
    fresh(vm, "esc", expect="EFI File Browser")
    # Return through the two real parent levels and launch an actual EFI file.
    fresh(vm, "esc", "esc", expect="TARGETA.EFI")
    select(vm, "TARGETA.EFI")
    vm.console_since("Start this EFI program?")
    fresh(vm, "left", "ret", expect="FIXTURE TARGET ENTERED")
    fresh(vm, "ret", expect="EFI File Browser")
    vm.capture("file-execution-return")
    fresh(vm, "esc", expect="F12 One-time Boot Menu")
    fresh(vm, "esc", expect="EFI file browser")


def test_hotplug(vm):
    fresh(vm, "esc")
    before = state(vm)
    fresh(vm, "f12", expect="F12 One-time Boot Menu")
    vm.capture("f12-before-rescan")
    fresh(vm, "f1", expect="EFI device path")
    vm.capture("f12-device-details")
    fresh(vm, "esc", expect="F12 One-time Boot Menu")

    usb_root = vm.run / "hotplug"
    fallback = usb_root / "EFI/BOOT"
    fallback.mkdir(parents=True)
    shutil.copy2(vm.apps / "SetupFixture.efi", fallback / "BOOTAA64.EFI")
    vm.qmp("blockdev-add", **{"node-name": "usbtest", "driver": "vvfat",
                              "dir": str(usb_root), "fat-type": 16, "label": "TESTUSB", "read-only": True})
    vm.qmp("device_add", driver="usb-storage", drive="usbtest", bus="xhci.0", id="testusb")
    time.sleep(1.5)
    fresh(vm, "f5", expect="TESTUSB")
    vm.capture("f12-rescanned-usb")
    select_details = [i for i, row in enumerate(screen(vm).display) if "TESTUSB" in row]
    assert len(select_details) == 1
    vm.qmp("device_del", id="testusb")
    time.sleep(1.5)
    fresh(vm, "f5", expect="F12 One-time Boot Menu")
    rows = snapshot(vm, "f12-removed-usb")
    assert not any("TESTUSB" in row for row in rows)
    fresh(vm, "esc")
    assert state(vm) == before


def main():
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware) as vm:
        vm.start("menus")
        vm.console_since("System model", 45)
        snapshot(vm, "main")
        fresh(vm, "down", "ret", expect="Hardware revision")
        vm.capture("main-field-details")
        fresh(vm, "esc", "right", expect="Device tree compatibility")
        vm.capture("advanced")
        fresh(vm, "right", expect="Secure Boot state")
        vm.capture("security")
        fresh(vm, "right", expect="Boot Manager / BootOrder")
        vm.capture("boot")
        fresh(vm, "right", expect="EFI file browser")
        vm.capture("tools")
        fresh(vm, "right", expect="Load Setup Defaults")
        vm.capture("exit")
        fresh(vm, "f9", expect="Stage defaults")
        vm.capture("defaults-confirmation")
        fresh(vm, "esc", "right", expect="System model")
        fresh(vm, "f7")
        vm.capture("expanded-console")
        assert "Left/Right Tabs" in screen(vm, height=50).display[-2]
        fresh(vm, "f7")
        fresh(vm, "left", "left", expect="EFI file browser")
        test_browser(vm)
        test_hotplug(vm)
    (args.out / "results.txt").write_text(
        "PASS: six real menus, Main values, paging and long file confirmation, root and parent "
        "navigation, disk details, USB hot-add/remove via F5 rescan, unchanged persistent order.\n"
    )


if __name__ == "__main__":
    main()

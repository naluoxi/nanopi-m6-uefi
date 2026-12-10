#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Select, preview and persist the production boot logo on QEMU/HVF."""

import hashlib
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "phase2a/tools"))
from qemu_setup import Qemu, config
from test_qemu_setup import fresh, screen, select, state
from logo_media import BLOCK, END, START, corrupt_newest, create_disk, make_assets


def sample(image, x=640, y=512):
    return subprocess.check_output(
        ["magick", str(image), "-format", f"%[pixel:p{{{x},{y}}}]", "info:"], text=True
    ).strip()


def outside_partition(disk):
    data = disk.read_bytes()
    return hashlib.sha256(data[:START * BLOCK] + data[(END + 1) * BLOCK:]).hexdigest()


def boot(vm, name, mode, image=None, *, graphical=True, bootlogo=True):
    vm.start(name)
    vm.console_since("FIXTURE LOGO DRIVER Success", 45)
    vm.console_since("FIXTURE RESOURCE DISK Success", 12)
    status = "Success" if graphical and mode != 2 else "Unsupported"
    vm.console_since(f"FIXTURE SPLASH mode={mode} {status}", 12)
    if image and bootlogo:
        vm.console_since("FIXTURE BOOT LOGO2 Success", 12)
    if image:
        return vm.capture(image)


def cold(vm):
    vm.close()
    vm.connection = vm.channel = vm.serial = None


def manager(vm, from_main=True):
    if from_main:
        fresh(vm, "left", "left", expect="Logo Manager")
    select(vm, "Logo Manager")
    vm.console_since("Choose boot logo mode")
    time.sleep(0.25)


def choose(vm, name, expected=None, top=5):
    vm.offset = (vm.run / "serial.log").stat().st_size
    select(vm, name, start_row=top)
    if expected:
        vm.console_since(expected)
    time.sleep(0.25)


def disk_file(vm, name):
    choose(vm, "Browse for BMP", "EFI file systems")
    fresh(vm, "ret", expect="BMP File Browser")
    time.sleep(0.45)
    image = vm.capture("bmp-file-browser")
    assert not any("IGNORED.PNG" in line or "TARGETA.EFI" in line for line in screen(vm).display)
    choose(vm, name)
    return image


def accept(vm):
    fresh(vm, "left", "ret")


def save(vm):
    fresh(vm, "esc", "f10", expect="Save Changes")
    accept(vm)
    state(vm)


def graphics(vm):
    stock = sample(boot(vm, "initial", 0, "default-splash"))
    fresh(vm, "delete", expect="System model")
    manager(vm)
    vm.capture("logo-manager-empty")
    disk_file(vm, "INVALID.BMP")
    vm.console_since("BMP rejected")
    vm.capture("rejected-bmp")
    fresh(vm, "ret", "esc", expect="Logo Manager")
    disk_file(vm, "FIRST.BMP")
    vm.console_since("320 x 180")
    vm.capture("selected-metadata")
    choose(vm, "Preview selected BMP", "press any key")
    assert sample(vm.capture("first-preview")) == "srgb(26,103,189)"
    fresh(vm, "ret", expect="Logo Manager")
    choose(vm, "Import selected BMP", "Commit the selected BMP")
    vm.capture("import-confirmation")
    fresh(vm, "esc", expect="Stored BMP: none")
    choose(vm, "Import selected BMP", "Commit the selected BMP")
    accept(vm)
    vm.console_since("Logo import result")
    vm.console_since("Success")
    fresh(vm, "ret", expect="Stored BMP: 320 x 180")
    save(vm)
    cold(vm)

    assert sample(boot(vm, "custom-cold", 1, "custom-cold-splash")) == "srgb(26,103,189)"
    fresh(vm, "esc", expect="FIXTURE BOOT INFORMATION")
    vm.console_since("System model")
    manager(vm)
    choose(vm, "Preview current logo", "press any key")
    assert sample(vm.capture("stored-preview")) == "srgb(26,103,189)"
    fresh(vm, "ret", expect="Logo Manager")
    disk_file(vm, "REPLACE.BMP")
    vm.console_since("1500 x 180")
    choose(vm, "Import selected BMP", "Commit the selected BMP")
    accept(vm)
    vm.console_since("Logo import result")
    vm.console_since("Success")
    fresh(vm, "ret", expect="Stored BMP: 1500 x 180")
    fresh(vm, "esc", "esc")
    state(vm)
    cold(vm)

    replacement = boot(vm, "replacement-cold", 1, "replacement-cold-splash")
    assert sample(replacement) == "srgb(20,173,82)"
    assert sample(replacement, y=430) == "srgb(0,0,0)"  # Scaled from 180 to 153 pixels.
    fresh(vm, "f12", expect="F12 One-time Boot Menu")
    vm.capture("f12-after-logo")
    fresh(vm, "esc")
    state(vm)
    cold(vm)
    corrupt_newest(vm.logo_disk)

    assert sample(boot(vm, "corrupt-cold", 1, "corrupt-fallback")) == stock
    fresh(vm, "delete", expect="System model")
    manager(vm)
    assert any("CRC Error" in line for line in screen(vm).display)
    vm.capture("corrupt-resource-status")
    choose(vm, "Use built-in default", "Pending: Built-in")
    save(vm)
    cold(vm)

    assert sample(boot(vm, "restored-cold", 0, "restored-default")) == stock
    fresh(vm, "delete", expect="System model")
    manager(vm)
    choose(vm, "Delete custom logo", "Commit deletion")
    accept(vm)
    vm.console_since("Logo deletion result")
    vm.console_since("Success")
    fresh(vm, "ret", expect="Stored BMP: none")
    choose(vm, "Choose boot logo mode", "Disabled")
    choose(vm, "Disabled", "Pending: Disabled", top=3)
    save(vm)
    cold(vm)

    assert sample(boot(vm, "disabled-cold", 2, "disabled", bootlogo=False)) == "srgb(0,0,0)"
    fresh(vm, "delete", expect="System model")


def serial(vm):
    def send(raw, marker):
        time.sleep(0.5)
        vm.offset = (vm.run / "serial.log").stat().st_size
        vm.uart(raw)
        vm.console_since(marker, 15)

    def down(count):
        for _ in range(count):
            vm.uart(b"\x1b[B")
            time.sleep(0.45)

    boot(vm, "uart", 0, graphical=False)
    send(b"\x1b", "FIXTURE BOOT INFORMATION")
    vm.console_since("System model")
    send(b"\x1b[D\x1b[D", "Logo Manager")
    down(2)
    send(b"\r", "Browse for BMP")
    down(3)
    send(b"\r", "EFI file systems")
    send(b"\r", "FIRST.BMP")
    down(3)  # Three sorted directories precede FIRST.BMP on the FAT root.
    send(b"\r", "320 x 180")
    down(5)
    send(b"\r", "Preview unavailable")
    send(b"\r", "Logo Manager")
    down(6)
    send(b"\r", "Commit the selected BMP")
    send(b"\x1b[D\r", "Logo import result")
    send(b"\r", "Stored BMP: 320 x 180")
    (vm.run / "logo-terminal.txt").write_text("\n".join(screen(vm).display) + "\n")


def main():
    args = config()
    args.out.mkdir(parents=True)
    disk = args.out / "resources.img"
    assets = args.out / "fixtures"
    create_disk(disk)
    untouched = outside_partition(disk)
    make_assets(assets)
    with Qemu(args.out, args.apps, args.qemu, args.firmware, serial_input=args.serial_only,
              logo_disk=disk, logo_assets=assets) as vm:
        if args.serial_only:
            serial(vm)
        else:
            graphics(vm)
    assert outside_partition(disk) == untouched
    (args.out / "results.txt").write_text(
        "PASS: UART with no GOP, browse, metadata, preview fallback and import.\n" if args.serial_only else
        "PASS: production BMP filtering, rejected format, preview, import/cancel, replacement/scaling, "
        "cold-boot persistence, ESC/DEL/F12 fixture paths, CRC fallback, restore, deletion and disable. "
        "GPT and all bytes outside the resource partition are unchanged.\n"
    )


if __name__ == "__main__":
    main()

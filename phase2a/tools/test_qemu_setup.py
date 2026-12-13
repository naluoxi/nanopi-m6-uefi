#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Automated tests for the actual EFI application, using QMP HID and UART."""

import re
import time

import pyte

from qemu_setup import Qemu, config


def screen(vm, height=25):
    terminal = pyte.Screen(80, height)
    data = (vm.run / "serial.log").read_bytes().decode("ascii", errors="replace")
    pyte.Stream(terminal).feed(data)
    return terminal


def state(vm):
    data = vm.console_since("FIXTURE READY:", timeout=10)
    del data
    lines = (vm.run / "serial.log").read_bytes()
    matches = re.findall(
        rb"FIXTURE STATE timeout=(\d+) fdt=(\d+) next=([A-Fa-f0-9]{4}) order=([A-Fa-f0-9,]*)",
        lines,
    )
    if not matches:
        raise AssertionError("Fixture did not report variables")
    timeout, fdt, next_id, order = matches[-1]
    return int(timeout), int(fdt), int(next_id, 16), [int(x, 16) for x in order.split(b",") if x]


def fresh(vm, *keys, expect=None, delay=0.18):
    vm.offset = (vm.run / "serial.log").stat().st_size
    vm.key(*keys, delay=delay)
    if expect:
        vm.console_since(expect, timeout=8)


def select(vm, target, start_row=3, col=2):
    term = screen(vm)
    lines = term.display
    candidates = [i for i, line in enumerate(lines) if target in line]
    assert len(candidates) == 1, (target, candidates, lines)
    focused = [
        i for i in range(start_row, 23)
        if term.buffer[i][col].bg == "blue" and term.buffer[i][col].fg == "white"
    ]
    assert len(focused) == 1, (focused, lines)
    delta = candidates[0] - focused[0]
    if delta:
        vm.key(*(["down" if delta > 0 else "up"] * abs(delta)))
    terminal = screen(vm)
    assert terminal.buffer[candidates[0]][col].bg == "blue", (target, terminal.display)
    vm.key("ret")


def text(vm, value):
    vm.key(*[{" ": "spc", "-": "minus"}.get(character, character) for character in value])


def test_graphics(vm):
    vm.start("cold-boot")
    vm.console_since("System model")
    vm.capture("main-80x25")
    raw = (vm.run / "serial.log").read_bytes()
    numbers = [int(re.search(rb"FIXTURE NEW Fixture disk " + name + rb"=([A-Fa-f0-9]{4})", raw)[1], 16)
               for name in (b"A", b"B")]
    first, second = numbers

    fresh(vm, "f1", expect="SMBIOS product name")
    vm.capture("help-dialog")
    fresh(vm, "esc")
    fresh(vm, "right", *(["down"] * 5), "ret", "f6", expect="Vendor")
    vm.capture("advanced-pending")
    fresh(vm, "esc", "right", "right", "down", "down", "down", "f6")
    fresh(vm, "esc", expect="Discard Changes")
    vm.capture("discard-confirmation")
    fresh(vm, "left", "ret")
    initial = state(vm)
    assert initial[:3] == (5, 0, 0xFFFF), initial

    fresh(vm, "ret", "right", *(["down"] * 5), "ret", "f6", "esc", "right", "right", *(["down"] * 7), "ret", expect="F3 Show all")
    # Internal entries are collapsed. Locate the first disk in the visible view.
    time.sleep(0.5)
    a_index = next(i for i, row in enumerate(screen(vm).display) if "Fixture disk A" in row) - 3
    fresh(vm, *(["down"] * a_index))
    fresh(vm, "f6", expect="Fixture disk A")
    vm.capture("reordered-boot-entries")
    fresh(vm, "esc", "down", "down", "ret", expect="Select BootNext")
    select(vm, "Fixture disk A")
    fresh(vm, "down", "f6", "f6", "f10", expect="Save Changes")
    vm.capture("save-confirmation")
    fresh(vm, "left", "ret")
    saved = state(vm)
    expected = initial[3].copy()
    at = expected.index(first)
    bt = expected.index(second)
    expected[at], expected[bt] = expected[bt], expected[at]
    assert saved == (7, 1, first, expected), saved

    fresh(vm, "f12", expect="F12 One-time Boot Menu")
    vm.capture("one-time-boot-menu")
    select(vm, "Fixture disk A")
    vm.console_since("FIXTURE TARGET ENTERED")
    time.sleep(0.7)
    fresh(vm, "esc")
    assert state(vm) == saved, "Boot Override changed the persistent variables"

    fresh(vm, "5", expect="FIXTURE MODE 80x50")
    vm.console_since("System model")
    vm.capture("main-80x50")
    vm.close()

    vm.connection = None
    vm.channel = None
    vm.serial = None
    vm.start("persisted-boot")
    vm.console_since("System model")
    vm.capture("persisted-main")
    fresh(vm, "esc")
    persisted = state(vm)
    assert persisted[:3] == (7, 1, 0xFFFF), persisted
    # Generic virt BDS may reposition its own automatically managed entries
    # during enumeration. Check the relative order of the two user options.
    assert [number for number in persisted[3] if number in numbers] == [second, first], persisted
    assert "FIXTURE TARGET ENTERED" in (vm.run / "serial.log").read_text(errors="replace")
    fresh(vm, "ret", "f9", expect="Load Setup Defaults")
    fresh(vm, "left", "ret", "f10", expect="Save Changes")
    fresh(vm, "left", "ret")
    default = state(vm)
    assert default == (5, 2, 0xFFFF, persisted[3]), default
    return initial, saved, persisted, default


def main():
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware) as vm:
        states = test_graphics(vm)
    (args.out / "results.txt").write_text(
        "PASS: HID tab navigation, help, discard, staged FDT/timeout, BootOrder, "
        "BootNext, immediate EFI target, unchanged override order, variable disk reboot, "
        "80x25 and 80x50 console, scoped defaults.\n"
        + "\n".join(f"{label}: {value}" for label, value in
                    zip(("initial", "saved", "persisted", "defaults"), states)) + "\n"
    )


if __name__ == "__main__":
    main()

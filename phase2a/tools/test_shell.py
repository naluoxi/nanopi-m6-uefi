#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Launch the release Shell FFS through both product entry points on QEMU virt."""

import re
import time

from qemu_setup import Qemu, config
from test_qemu_setup import fresh, select, screen, state

COMMANDS = (
    ("ver", b"Shell v2."),
    ("help", b"Help usage:help"),
    ("map -r", b"Mapping table"),
    ("fs0:", None),
    ("ls", b"TARGETB.EFI"),
    ("bcfg boot dump", b"Fixture disk A"),
)


def command(vm, serial, value):
    if serial:
        vm.uart(value.encode("ascii") + b"\r")
    else:
        codes = {" ": "spc", "-": "minus", ":": "shift+semicolon"}
        vm.key(*(codes.get(character, character) for character in value), "ret", delay=0.13)


def await_prompt(vm, start, sample, mapped):
    end = time.monotonic() + 20
    while time.monotonic() < end:
        output = (vm.run / "serial.log").read_bytes()[start:]
        # TerminalDxe emits cursor/color control sequences inside the prompt.
        text = re.sub(rb"\x1b\[[0-?]*[ -/]*[@-~]", b"", output)
        prompt = re.compile(rb"FS0:\\[^>\r\n]*>", re.I) if mapped else re.compile(rb"Shell>", re.I)
        # Count the prompt after the command, excluding any redraw while typing.
        if sample and sample.lower() in text.lower():
            tail = text[text.lower().rfind(sample.lower()) + len(sample):]
        elif sample:
            tail = b""
        else:
            tail = text
        if prompt.search(tail):
            time.sleep(0.2)
            return
        time.sleep(0.15)
    raise AssertionError(f"Shell prompt/output missing after {sample!r}: {text[-1200:]!r}")


def verify_shell(vm, serial, entry):
    if not serial:
        vm.capture(entry + "-shell-prompt")
    for value, sample in COMMANDS:
        start = (vm.run / "serial.log").stat().st_size
        command(vm, serial, value)
        await_prompt(vm, start, sample, value in ("fs0:", "ls", "bcfg boot dump"))
        if not serial and value in ("ver", "help", "map -r", "ls", "bcfg boot dump"):
            vm.capture(entry + "-" + value.split()[0])
    if serial:
        (vm.run / "shell-terminal.txt").write_text("\n".join(screen(vm).display) + "\n")
    vm.offset = (vm.run / "serial.log").stat().st_size
    command(vm, serial, "exit")
    vm.console_since("EFI program returned")
    vm.console_since("Success")


def start_tools(vm, serial):
    if serial:
        time.sleep(0.7)
        vm.uart(b"\x1b[D")
        vm.console_since("Save Changes and Exit")
        vm.uart(b"\x1b[D")
        vm.console_since("EFI file browser")
        vm.uart(b"\r")
        vm.console_since("Start this EFI program?")
        vm.uart(b"\x1b[D\r")
    else:
        fresh(vm, "left", "left", expect="EFI file browser")
        fresh(vm, "ret", expect="Start this EFI program?")
        vm.capture("tools-shell-confirmation")
        fresh(vm, "left", "ret")
    vm.console_since("Shell>", 30)


def main():
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware, serial_input=args.serial_only) as vm:
        vm.start("serial" if args.serial_only else "hid")
        vm.console_since("FIXTURE SHELL FV Success", 45)
        vm.console_since("System model")
        start_tools(vm, args.serial_only)
        verify_shell(vm, args.serial_only, "tools")
        if args.serial_only:
            vm.uart(b"\r")
            vm.console_since("EFI file browser")
        else:
            fresh(vm, "ret", expect="EFI file browser")
            vm.capture("tools-return")
            fresh(vm, "esc")
            saved = state(vm)
            fresh(vm, "f12", expect="F12 One-time Boot Menu")
            select(vm, "UEFI Shell")
            vm.console_since("Start this EFI program?")
            vm.capture("f12-shell-confirmation")
            fresh(vm, "left", "ret", expect="Shell>")
            verify_shell(vm, False, "f12")
            fresh(vm, "ret", expect="F12 One-time Boot Menu")
            vm.capture("f12-return")
            fresh(vm, "esc")
            assert state(vm) == saved
    (args.out / "results.txt").write_text(
        "PASS: production Shell FV selected; ver, help, map -r, fs0:, ls, bcfg boot dump, exit; "
        + ("serial-only Tools returned to Setup.\n" if args.serial_only
           else "Tools and F12 returned to their menus, boot settings unchanged.\n")
    )


if __name__ == "__main__":
    main()

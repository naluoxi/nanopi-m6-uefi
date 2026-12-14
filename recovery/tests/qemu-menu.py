#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise the Desktop ISO via GRUB, USB keyboard, UART and an unmounted NVMe."""
import argparse
from pathlib import Path
import runpy
import shutil
import time

live = runpy.run_path(str(Path(__file__).with_name("qemu-recovery.py")))
cases = {
    "console": (),
    "desktop": (1,),
    "safe": (2,),
    "ram": (3,),
    "ram-desktop": (4, 0),
    "serial": (4, 1),
    "verbose": (4, 2),
    "offline": (4, 3),
    "software": (4, 4),
    "debug": (4, 5),
}


def exercise(vm, iso, disk, name):
    vm.start_live(name, iso, victim=disk)
    vm.console_since("Advanced Options", 45)
    time.sleep(0.5)
    vm.capture("menu")
    for level, index in enumerate(cases[name]):
        if level:
            vm.console_since("Initramfs Debug Shell")
            time.sleep(0.3)
            vm.capture("advanced")
        vm.key(*(["down"] * index), "ret")
    if name == "debug":
        vm.console_since("(initramfs)", 60)
        vm.capture("debug")
        vm.uart(b"exit\r")
    vm.verify_console()
    if name in ("desktop", "ram-desktop", "software"):
        vm.console_command("timeout 40 sh -c 'until pgrep -x xfdesktop; do sleep 1; done' "
                           "&& echo XFCE_UP", "XFCE_UP", 50)
        if name == "software":
            vm.console_command("grep -zaq LIBGL_ALWAYS_SOFTWARE=1 /proc/$(pgrep -xo xfdesktop)/environ "
                               "&& echo SOFTWARE_OK", "SOFTWARE_OK")
        time.sleep(2)
    if name.startswith("ram"):
        vm.console_command("findmnt -n -t tmpfs,ramfs /run/live/medium && echo RAM_OK", "RAM_OK")
    if name == "offline":
        vm.console_command("! systemctl is-active ssh systemd-networkd && echo OFFLINE_OK", "OFFLINE_OK")
    if name in ("safe", "serial", "verbose"):
        flag = {"safe": "nomodeset", "serial": "systemd.show_status=yes", "verbose": "ignore_loglevel"}[name]
        vm.console_command(f"grep -w '{flag}' /proc/cmdline && echo FLAG_OK", "FLAG_OK")
    vm.console_command("test -b /dev/nvme0n1 && ! grep -q nvme /proc/mounts && "
                       "awk '$7 == 0 {print \"DISK_OK\"}' /sys/block/nvme0n1/stat", "DISK_OK")
    vm.capture("result")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("modes", nargs="*")
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    exe = Path(shutil.which("qemu-system-aarch64")).resolve()
    firmware = exe.parents[1] / "share/qemu"
    sentinel = out / "sentinel.raw"
    live["prepare_victim"](sentinel, invalid=True)
    original = live["digest"](sentinel)
    for case in args.modes or cases:
        with live["RecoveryVm"](out, out, exe, firmware) as machine:
            exercise(machine, args.iso.resolve(), sentinel, case)
        assert original == live["digest"](sentinel)
        print("PASS", case, flush=True)

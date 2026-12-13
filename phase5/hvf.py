# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise the production Setup application with two synthetic GPT disks."""
from pathlib import Path
import re
import sys
import time
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"phase2a/tools"))
from qemu_setup import Qemu, config
from test_qemu_setup import screen

args = config()
devices = []
for disk in "ab":
    devices += ["-drive", f"if=none,id={disk},file={Path(disk+'.raw').resolve()},format=raw",
                "-device", f"virtio-blk-pci,drive={disk},serial=Test{disk}"]


def boot(vm, name):
    vm.start(name)
    vm.console_since("System model", 35)
    vm.key("right", "right", "right")
    vm.console_since("Boot Option #1", 8)
    time.sleep(.4)
    vm.capture("boot")
    return [line for line in screen(vm).display if "Boot Option #" in line]


with Qemu(args.out, args.apps, args.qemu, args.firmware, network=devices) as vm:
    before = boot(vm, "priorities")
    assert "UEFI Hard Disk" in before[0], before
    vm.key("down", "down", "down", "ret", "home")
    time.sleep(.5)
    vm.capture("loaders")
    lines = screen(vm).display
    matches = [i for i, line in enumerate(lines) if "Osa0" in line]
    assert len(matches) == 1, lines
    first = next(i for i, line in enumerate(lines) if "Fixture disk A (" in line)
    tags = re.findall(r"EFI Default #([0-9a-fA-F]{8})", "\n".join(lines))
    assert len(set(tags)) == 4, lines
    log = (vm.run / "serial.log").read_bytes()
    for name in (b"Osa0", b"Osa1", b"Osb0", b"Osb1", b"systemd-bootaa64.efi"):
        assert name in log, name
    for name in (b"Osa2", b"Osb2", b"grubaa64.efi", b"mmAA64", b"update.efi"):
        assert name not in log, name
    vm.key(*(["down"] * (matches[0] - first)), "ret", "f5", "f5", "f5")
    vm.capture("moved")
    assert "Osa0" in next(row for row in screen(vm).display if "Boot Option #1" in row)
    vm.key("f1")
    vm.capture("details")
    vm.key("esc", "f10")
    vm.capture("confirm")
    vm.key("left", "ret")
    time.sleep(1)

for name, disks in (("unplug", devices[4:]), ("empty", []), ("restore", devices)):
    with Qemu(args.out, args.apps, args.qemu, args.firmware, network=disks) as vm:
        rows = boot(vm, name)
        if name == "restore":
            assert "Osa0" in rows[0] and "UEFI Hard Disk" in rows[1], rows
            assert len(rows) == 5, rows
        else:
            assert "UEFI Hard Disk" in rows[int(name == "empty")] and "Osa0" not in str(rows), rows
            assert len(rows) == 4, rows
        vm.key("ret")
        time.sleep(.5)
        vm.capture("choices")
        menu = str(screen(vm).display)
        assert ("Osa0" in menu) == (name == "restore"), menu
        assert ("Osb1" in menu) == bool(disks), menu
        if name == "empty":
            assert "EFI Default" not in menu, menu
        if name == "restore":
            # The first fixed target remains selected when reopening the list.
            vm.key("ret")
            assert "Osa0" in next(line for line in screen(vm).display if "Boot Option #1" in line)
            vm.key("f9", "left", "ret")
            vm.capture("defaults")
            assert "UEFI Hard Disk" in next(line for line in screen(vm).display if "Boot Option #1" in line)
        if name == "unplug":
            # Edit only the visible order while the pinned disk is absent,
            # then restore that order before reattaching.
            vm.key("esc", "f6", "f10", "left", "ret")
            time.sleep(1)
        if name == "empty":
            vm.key("esc", "f6", "f10", "left", "ret")
            time.sleep(1)
print("PASS mixed priorities, multiple ESPs, shim preference, offline filtering and restoration")

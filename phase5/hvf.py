# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise the production Setup application with two synthetic GPT disks."""
from pathlib import Path
import sys
import time
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"phase2a/tools"))
from qemu_setup import Qemu, config

args = config()
devices = []
for disk in "ab":
    devices += ["-drive", f"if=none,id={disk},file={Path(disk+'.raw').resolve()},format=raw",
                "-device", f"virtio-blk-pci,drive={disk},serial=Test{disk}"]

with Qemu(args.out, args.apps, args.qemu, args.firmware, network=devices) as vm:
    vm.start("priorities")
    vm.console_since("System model", 30)
    vm.key("right", "right", "right")
    vm.capture("classes")
    vm.key("down", "down", "down", "down", "ret")
    time.sleep(1)
    vm.capture("disks")
    log = (vm.run / "serial.log").read_bytes()
    for name in (b"Osa0", b"Osa1", b"Osb0", b"Osb1", b"systemd-bootaa64.efi"):
        assert name in log, name
    for name in (b"Osa2", b"Osb2", b"grubaa64.efi", b"mmAA64", b"update.efi"):
        assert name not in log, name
    vm.key("f6")
    vm.capture("moved")
    vm.key("esc", "up", "up", "up", "up", "f5")
    vm.capture("disabled")
    vm.key("f10")
    vm.capture("confirm")
    vm.key("left", "ret")
    time.sleep(1)

# Each run starts a new HVF process against the same pflash variable image.
for name, disks in (("unplug", devices[4:]), ("restore", devices)):
    with Qemu(args.out, args.apps, args.qemu, args.firmware, network=disks) as vm:
        vm.start(name)
        vm.console_since("System model", 30)
        vm.key("right", "right", "right")
        vm.console_since("[Disabled]", 6)
        vm.key("down", "down", "down", "down", "ret")
        vm.console_since("Osb1", 6)
        time.sleep(1)
        vm.capture("priorities")
        log = (vm.run / "serial.log").read_bytes().split(b"Enter Details")[-1]
        assert (b"Osa0" in log) == (name == "restore")
        if name == "restore":
            assert log.index(b"Osa0") < log.index(b"EFI Default")

# The only remaining filesystem is the harness's MBR virtual FAT.
# Its boot file must not qualify as an internal GPT ESP.
with Qemu(args.out, args.apps, args.qemu, args.firmware) as vm:
    vm.start("empty")
    vm.console_since("System model", 30)
    vm.key("right", "right", "right")
    vm.console_since("[USB Device]", 8)
    vm.key("down", "down", "down", "down", "ret")
    vm.console_since("No active candidates", 8)
    vm.capture("absent")

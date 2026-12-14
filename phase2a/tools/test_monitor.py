# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Real Setup with absent RK sensor protocol, with/without virtual NVMe."""
import time

from qemu_setup import Qemu, config
from test_qemu_setup import screen


def check(vm, name, *keys):
    vm.key(*keys)
    time.sleep(0.4)
    rows = "\n".join(screen(vm).display)
    vm.capture(name)
    print(rows, flush=True)
    return rows


if __name__ == "__main__":
    args = config()
    args.out.mkdir(parents=True, exist_ok=True)
    disk = args.out.resolve() / "scratch.raw"
    with disk.open("xb") as f:
        f.truncate(64 * 1024 * 1024)
    for attached in (True, False):
        devices = ["-drive", f"if=none,format=raw,file={disk},id=d0",
                   "-device", "nvme,drive=d0,serial=HealthFixture,bootindex=2", "-trace", "pci_nvme_*"] if attached else None
        with Qemu(args.out, args.apps, args.qemu, args.firmware, network=devices) as vm:
            vm.start("nvme" if attached else "absent")
            vm.console_since("System model", 45)
            rows = check(vm, "main", "right", *(["down"] * 6), "ret")
            assert "Hardware Monitor" in rows and "N/A" in rows
            rows = check(vm, "rails", *(["down"] * 13), "ret")
            assert "RK806" in rows and "N/A" in rows
            rows = check(vm, "health", "esc", "down", "ret")
            assert "Critical Warning" in rows
            assert ("0x00" if attached else "N/A") in rows
            time.sleep(5.2)
            rows = check(vm, "back", "esc", "esc")
            assert "CPU Configuration" in rows and "Pending changes" not in rows
    print("PASS monitor timer, navigation, absent sensors and NVMe health")

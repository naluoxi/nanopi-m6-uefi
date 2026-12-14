# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Confirm that inspecting Setup virtualization fields never stages an edit."""
import time

from qemu_setup import Qemu, config
from test_qemu_setup import screen


if __name__ == "__main__":
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware) as vm:
        vm.start("virtualization")
        vm.console_since("System model", 45)
        vm.key("right", *(["down"] * 7), "ret")
        time.sleep(0.5)
        vm.capture("cpu")
        rows = "\n".join(screen(vm).display)
        print(rows)
        for label in ("Firmware level", "ARM virtualization", "Host extensions", "Mapped PCIe hosts"):
            assert label in rows
        vm.key("ret", "down", "down", "down", "down", "down", "ret")
        time.sleep(0.4)
        vm.capture("pcie")
        assert "Mapped PCIe hosts" in "\n".join(screen(vm).display)
        vm.key("esc")
        time.sleep(0.4)
        rows = "\n".join(screen(vm).display)
        assert "CPU Configuration" in rows and "Pending changes" not in rows
    print("PASS virtualization inventory")

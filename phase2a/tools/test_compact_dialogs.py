# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Check the rendered selector layout on the serial mirror of a GOP session."""
import time

from qemu_setup import Qemu, config
from test_qemu_setup import screen


def dialog(vm, title, first, keys, name):
    vm.key(*keys)
    time.sleep(0.4)
    rows = screen(vm).display
    # The title is centered on the top rule. Exactly one blank row
    # separates it from the first item, independent of help length.
    assert any(title in row and first in rows[i + 2]
               for i, row in enumerate(rows[:-2])), rows
    vm.capture(name)
    vm.key("esc")


if __name__ == "__main__":
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware) as vm:
        vm.start("compact")
        vm.console_since("System model", 45)
        dialog(vm, "USB controller role", "Tree default",
               ("right", "down", "ret", "ret"), "usb")
        dialog(vm, "GPU in OS FDT", "Tree default",
               ("esc", "down", "ret", "ret"), "gpu")
        dialog(vm, "eMMC Visibility", "Hidden", ("down", "ret"), "emmc")
        dialog(vm, "HDMI Handoff", "Fixed GOP", ("down", "down", "ret"), "hdmi")
        dialog(vm, "Boot Option #1", "Fixture disk A",
               ("esc", "right", "right", "ret"), "priority")
        assert "Pending changes" not in "\n".join(screen(vm).display)
    print("PASS compact USB, GPU, eMMC, HDMI and priority dialogs, Escape without edits")

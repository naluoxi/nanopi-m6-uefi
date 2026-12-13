# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Two synthetic NICs with interleaved Boot#### records on a private variable disk."""
import time

from qemu_setup import Qemu, config
from test_qemu_setup import fresh, screen, state


def groups(vm):
    time.sleep(0.3)
    rows = screen(vm).display
    found = [i for i, row in enumerate(rows) if "Network Boot  [Ethernet" in row]
    assert len(found) == 2 and not any("UEFI PXEv4" in row for row in rows), rows
    return found


def run(vm):
    vm.start("grouped")
    vm.console_since("System model", 45)
    fresh(vm, "left", expect="Boot Override")
    groups(vm)
    vm.capture("exit")
    fresh(vm, "esc")
    before = state(vm)
    fresh(vm, "f12", expect="F12 One-time Boot Menu")
    first, second = groups(vm)
    vm.capture("picker")
    position = 3
    for number, row in enumerate((first, second), 1):
        fresh(vm, *(["down"] * (row - position)), "ret", expect="Auto (network priority order)")
        position = row
        time.sleep(0.3)
        lines = "\n".join(screen(vm).display)
        assert f"02:00:00:00:00:0{number}" in lines, lines
        assert lines.count("UEFI PXEv4") == lines.count("Custom method") == 1, lines
        assert "(MAC:" not in lines and lines.index("UEFI PXEv4") < lines.index("Custom method")
        vm.capture(f"adapter-{number}")
        fresh(vm, "esc")
    fresh(vm, "esc")
    assert state(vm) == before


if __name__ == "__main__":
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware, network_groups=True) as machine:
        run(machine)
    (args.out / "results.txt").write_text("PASS: two adapter menus, original order, Escape, unchanged variables.\n")

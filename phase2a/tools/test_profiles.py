# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise Setup slots and a separate writable USB FAT disk across VM boots."""
import struct
import time
import zlib

from pyfatfs.PyFat import PyFat
from pyfatfs.PyFatFS import PyFatFS
from qemu_setup import Qemu, config
from test_qemu_setup import fresh, screen, state


def step(vm, name, keys, expected):
    vm.key(*keys.split(), delay=0.16)
    time.sleep(0.35)
    vm.capture(name)
    view = "\n".join(screen(vm).display)
    assert expected in view, (name, expected, view)
    print("PASS", name, expected, flush=True)


def profiles(vm, run):
    vm.start(run)
    vm.console_since("System model", 45)
    step(vm, "manager", "left left down down down down down ret", "BIOS Profile Manager")


def checksum(data):
    return struct.pack("<I", zlib.crc32(data[:-4]))


def exercise(args):
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    disk = out / "profiles.img"
    with disk.open("xb") as f:
        f.truncate(32 << 20)
    fat = PyFat()
    fat.mkfs(str(disk), fat_type=16, label="PROFILES")
    fat.close()
    devices = ["-drive", f"if=none,format=raw,file={disk},id=profiles",
               "-device", "usb-storage,drive=profiles,bus=xhci.0,bootindex=2"]

    def machine():
        return Qemu(out, args.apps, args.qemu, args.firmware, network=devices)

    export = "ret down down ret down ret ret ret ret"
    file_menu = "down down down down ret down ret "
    with machine() as vm:
        profiles(vm, "save")
        step(vm, "save", "ret d a y ret left ret", "[day]")
        step(vm, "rename", "ret down ret 1 ret left ret", "[day1]")
        step(vm, "export", export, "Export verified")
        step(vm, "replace", "ret " + export, "Replace day1.m6p?")
        step(vm, "replace-confirm", "left ret", "Export verified")
        step(vm, "timeout", "ret esc left " + "down " * 8 + "f6", "[6]")
        step(vm, "preview", "right " + "down " * 5 + "ret ret ret", "6 -> 5")
        step(vm, "cancel", "esc ret ret", "6 -> 5")
        step(vm, "apply", "left ret ret ret", "No changes.")
        step(vm, "defaults", "ret esc f9 left ret left left right", "Boot Option")

    with PyFatFS(str(disk)) as volume:
        raw = volume.readbytes("DAY1.M6P")
        assert raw[:6] == b"M6PF\x01\x01" and raw[-4:] == checksum(raw)
        assert len(raw) == 12 + struct.unpack_from("<H", raw, 6)[0]
        pos = 8
        tags = []
        while pos < len(raw) - 4:
            tags.append(raw[pos])
            pos += 2 + raw[pos+1]
        assert tags == list(range(1, 21)) + [40, 41]
        for name, offset, value in [("board", 5, 2), ("version", 4, 2), ("range", 10, 61),
                                    ("duplicate", 14, 1), ("cpu", 28, 99)]:
            bad = bytearray(raw)
            bad[offset] = value
            bad[-4:] = checksum(bad)
            volume.writebytes(name + ".m6p", bytes(bad))
        volume.writebytes("crc.m6p", raw[:-1] + bytes([raw[-1] ^ 1]))
        volume.writebytes("short.m6p", raw[:10])
        volume.writebytes("large.m6p", bytes(1025))
        updated = bytearray(raw)
        updated[10] = 8
        updated[16] = 1
        updated[-4:] = checksum(updated)
        volume.writebytes("z.m6p", bytes(updated))

    with machine() as vm:
        profiles(vm, "load")
        step(vm, "persistent", "ret", "Load Profile")
        step(vm, "reedit", "esc esc left " + "down " * 8 + "f6", "[6]")
        step(vm, "return", "right " + "down " * 5 + "ret", "[day1]")
        # Sort order: board, cpu, crc, day1, duplicate, large, range, short, version.
        for index, label in enumerate(("board", "cpu", "crc", "day1", "duplicate", "large",
                                       "range", "short", "version")):
            if label == "day1":
                continue
            keys = file_menu if index == 0 else "ret down ret "
            expected = {"board": "Incompatible Profile", "version": "Incompatible Profile",
                        "cpu": "Profile unavailable"}.get(label, "Profile Error")
            step(vm, label, keys + "down " * index + "ret", expected)
            vm.key("ret")
        step(vm, "import", "ret down ret down down down ret", "6 -> 5")
        step(vm, "import-apply", "left ret up up up up ret ret", "No changes.")
        step(vm, "delete", "ret ret down down down ret left ret", "Profile 1       [Empty]")
        step(vm, "multiple", file_menu + "down " * 9 + "ret", "Mainline -> Vendor")
        step(vm, "pending", "left ret esc f10", "8 s")
        fresh(vm, "left", "ret")
        assert state(vm)[:2] == (8, 1)
        print("PASS F10 commits imported fields", flush=True)


if __name__ == "__main__":
    exercise(config())

#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Extract the two raw, GUID-addressed M6 DTBs from the uncompressed FVMAIN."""

import argparse
import struct
from pathlib import Path
from uuid import UUID

ROOT = Path(__file__).resolve().parents[2]
MODULES = ROOT / "edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/DeviceTree"


def align8(value):
    return (value + 7) & ~7


def file_payloads(volume, target_guids):
    if volume[40:44] != b"_FVH" or struct.unpack_from("<Q", volume, 32)[0] != len(volume):
        raise ValueError("Invalid firmware volume")
    offset, _, extended_offset = struct.unpack_from("<HHH", volume, 48)
    if extended_offset:
        extension_size = struct.unpack_from("<I", volume, extended_offset + 16)[0]
        offset = max(offset, extended_offset + extension_size)
    offset = align8(offset)
    while offset + 24 <= len(volume):
        header = volume[offset:offset + 24]
        if header == bytes([255]) * 24:
            return
        guid = UUID(bytes_le=header[:16])
        size = int.from_bytes(header[20:23], "little")
        header_size = 24
        if size == 0xffffff:
            size = struct.unpack_from("<Q", volume, offset + 24)[0]
            header_size = 32
        if not header_size <= size <= len(volume) - offset:
            raise ValueError(f"Invalid FFS file size at {offset:#x}")
        if guid in target_guids:
            yield target_guids[guid], volume[offset + header_size:offset + size]
        offset = align8(offset + size)


def get_dtb(section):
    size = int.from_bytes(section[:3], "little")
    if section[3] != 0x19 or not 12 <= size <= len(section):
        raise ValueError("Expected an FFS RAW section")
    magic, length = struct.unpack_from(">II", section, 4)
    if magic != 0xd00dfeed or not 40 <= length <= size - 4:
        raise ValueError("Invalid DTB header")
    return section[4:4 + length]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fvmain", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    targets = {}
    for name in ("Mainline", "Vendor"):
        inf = (MODULES / f"{name}.inf").read_text()
        guid = next(line.split("=")[1].strip() for line in inf.splitlines()
                    if line.strip().startswith("FILE_GUID"))
        targets[UUID(guid)] = name
    dtbs = {}
    for name, payload in file_payloads(args.fvmain.read_bytes(), targets):
        if name in dtbs:
            raise ValueError(f"Duplicate FFS: {name}")
        dtbs[name] = get_dtb(payload)
    if set(dtbs) != set(targets.values()):
        raise ValueError(f"Expected both board DTBs, saw {sorted(dtbs)}")
    for name, dtb in dtbs.items():
        (args.output / f"{name.lower()}-embedded.dtb").write_bytes(dtb)
        print(f"{name} RAW FFS: {len(dtb)} bytes")


if __name__ == "__main__":
    main()

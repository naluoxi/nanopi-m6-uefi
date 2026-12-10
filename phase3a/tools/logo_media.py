#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Private virt fixtures for the production logo resource store."""

import struct
import zlib
from pathlib import Path
from uuid import UUID

RESOURCE = UUID("2b2df647-13e8-4df8-8263-352ce78ed782")
BLOCK = 512
START = 32768
SLOT = 1024 * 1024
COUNT = 45056
END = START + 2 * SLOT // BLOCK - 1


def gpt_header(current, backup, entries, crc):
    header = bytearray(BLOCK)
    struct.pack_into("<8sIIIIQQQQ16sQIII", header, 0, b"EFI PART", 0x10000, 92, 0, 0,
                     current, backup, 34, COUNT - 34, UUID(int=1).bytes_le, entries, 128, 128, crc)
    struct.pack_into("<I", header, 16, zlib.crc32(header[:92]))
    return header


def create_disk(destination, *, start=START):
    entries = bytearray(128 * 128)
    struct.pack_into("<16s16sQQQ", entries, 0, RESOURCE.bytes_le, UUID(int=2).bytes_le,
                     start, start + 2 * SLOT // BLOCK - 1, 0)
    name = "NanoPi resources".encode("utf-16-le")
    entries[56:56 + len(name)] = name
    crc = zlib.crc32(entries)
    mbr = bytearray(BLOCK)
    struct.pack_into("<B3sB3sII", mbr, 446, 0, b"\0\x02\0", 0xee, b"\xff" * 3, 1, COUNT - 1)
    mbr[510:] = b"\x55\xaa"
    with destination.open("wb") as disk:
        disk.truncate(COUNT * BLOCK)
        disk.write(mbr)
        disk.write(gpt_header(1, COUNT - 1, 2, crc))
        disk.write(entries)
        disk.seek((COUNT - 33) * BLOCK)
        disk.write(entries)
        disk.write(gpt_header(COUNT - 1, 1, COUNT - 33, crc))


def bmp(destination, width, height, rgb):
    stride = (width * 3 + 3) & ~3
    header = struct.pack("<2sIHHIIiiHHIIiiII", b"BM", 54 + stride * height, 0, 0, 54,
                         40, width, height, 1, 24, 0, stride * height, 0, 0, 0, 0)
    border = bytes((0xe0, 0xe0, 0xe0))
    base = bytes(reversed(rgb))
    pad = b"\0" * (stride - width * 3)
    band = min(12, height // 4)
    stripe = border * width + pad
    body = border * band + base * (width - band * 2) + border * band + pad
    destination.write_bytes(header + stripe * band + body * (height - 2 * band) + stripe * band)


def corrupt_newest(disk):
    with disk.open("r+b") as file:
        slots = []
        for slot in range(2):
            position = START * BLOCK + slot * SLOT
            file.seek(position)
            header = file.read(40)
            if header[:8] == b"M6RESOUR":
                seq, length = struct.unpack_from("<QI", header, 16)
                slots.append((seq, length, position))
        _, length, position = max(slots)
        assert length > 54
        file.seek(position + BLOCK + 55)
        old = file.read(1)
        file.seek(-1, 1)
        file.write(bytes((old[0] ^ 0xff,)))


def make_assets(directory):
    directory.mkdir()
    bmp(directory / "FIRST.BMP", 320, 180, (0x1a, 0x67, 0xbd))
    bmp(directory / "REPLACE.BMP", 1500, 180, (0x14, 0xad, 0x52))
    (directory / "INVALID.BMP").write_bytes(b"BM" + b"\0" * 80)
    (directory / "IGNORED.PNG").write_bytes(b"test file for extension filter")

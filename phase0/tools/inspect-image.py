#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Verify the M6 v1.1 packed image without accessing block devices."""

import argparse
import hashlib
import json
import stat
import struct
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory
from zlib import crc32

FIT_OFFSET = 0x100000
IDBLOCK_OFFSET = 0x8000
NVDATA_OFFSET = 0x7C0000
NVDATA_SIZE = 0x30000
SECTOR_SIZE = 512


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def check_gpt(image):
    header = image[SECTOR_SIZE:2 * SECTOR_SIZE]
    require(image[510:512] == b"\x55\xaa", "MBR signature missing")
    require(header[:8] == b"EFI PART", "primary GPT signature missing")
    header_size, expected_crc = struct.unpack_from("<II", header, 12)
    require(92 <= header_size <= len(header), "invalid GPT header size")
    unchecksummed = header[:16] + b"\x00" * 4 + header[20:header_size]
    require(crc32(unchecksummed) == expected_crc, "GPT header CRC mismatch")
    lba, count, entry_size, entry_crc = struct.unpack_from("<QIII", header, 72)
    entries = image[lba * SECTOR_SIZE:lba * SECTOR_SIZE + count * entry_size]
    require(len(entries) == count * entry_size and crc32(entries) == entry_crc,
            "GPT entries incomplete or CRC mismatch")
    partitions = []
    for index in range(count):
        entry = entries[index * entry_size:(index + 1) * entry_size]
        if entry[:16] != b"\x00" * 16:
            first, last = struct.unpack_from("<QQ", entry, 32)
            name = entry[56:128].decode("utf-16-le").rstrip("\x00")
            partitions.append({"name": name, "first_lba": first, "last_lba": last})
    require(any(p["first_lba"] == FIT_OFFSET // SECTOR_SIZE for p in partitions),
            "no GPT partition starts at the FIT offset")
    return partitions


def read_fit(path, external_data_base):
    def get(node, prop=None, kind="s"):
        args = ["fdtget", "-l"] if prop is None else ["fdtget", "-t", kind]
        tail = [node] if prop is None else [node, prop]
        return subprocess.check_output(args + [str(path), *tail], text=True).strip()

    require(get("/configurations/conf", "description") == "nanopi-m6",
            "FIT configuration target mismatch")
    require(get("/configurations", "default") == "conf", "unexpected FIT default")
    require(get("/configurations/conf", "firmware") == "atf-1", "unexpected BL31 entry")
    require(get("/configurations/conf", "loadables").split() ==
            ["edk2", "atf-2", "atf-3", "optee", "nvdata"], "unexpected FIT loadables")
    require(get("/configurations/conf", "fdt") == "fdt", "unexpected SPL FDT reference")
    require(int(get("/images/edk2", "load", "x"), 16) == 0x200000, "unexpected BL33 load address")
    nodes = get("/images").splitlines()
    require(set(nodes) == {"edk2", "atf-1", "atf-2", "atf-3", "optee", "fdt", "nvdata"},
            "unexpected FIT image nodes")
    for name in nodes:
        node = f"/images/{name}"
        size = int(get(node, "data-size", "x"), 16)
        expected = None
        if name == "nvdata":
            offset = FIT_OFFSET + int(get(node, "data-position", "x"), 16)
        else:
            offset = external_data_base + int(get(node, "data-offset", "x"), 16)
            require(get(node + "/hash", "algo") == "sha256", f"{name}: hash type")
            expected = bytes(int(value, 16)
                             for value in get(node + "/hash", "value", "bx").split()).hex()
        yield name, offset, size, expected


def inspect(image):
    partitions = check_gpt(image)
    require(image[IDBLOCK_OFFSET:IDBLOCK_OFFSET + 4] == b"RKNS", "IDB marker missing")
    magic, header_size = struct.unpack_from(">II", image, FIT_OFFSET)
    require(magic == 0xD00DFEED and 40 <= header_size <= len(image) - FIT_OFFSET,
            "invalid FIT header")
    components = {}
    with TemporaryDirectory() as directory:
        header = Path(directory) / "fit.dtb"
        header.write_bytes(image[FIT_OFFSET:FIT_OFFSET + header_size])
        # The bundled Rockchip mkimage pads the header before external FIT data.
        external_data_base = FIT_OFFSET + (header_size + SECTOR_SIZE - 1) // SECTOR_SIZE * SECTOR_SIZE
        prev_end = FIT_OFFSET + header_size
        for name, offset, size, expected in sorted(
            read_fit(header, external_data_base), key=lambda item: (item[1], item[2])
        ):
            require(offset >= prev_end, f"{name}: overlapping FIT data")
            require(offset >= FIT_OFFSET + header_size, f"{name}: invalid payload offset")
            payload = image[offset:offset + size]
            if name == "nvdata":
                require((offset, size) == (NVDATA_OFFSET, NVDATA_SIZE),
                        "NV variable geometry differs from upstream")
                require(len(payload) in (0, size), "partially present NV variable area")
            else:
                require(len(payload) == size, f"{name}: truncated FIT data")
                require(sha256(payload) == expected, f"{name}: SHA-256 mismatch")
                require(offset + size <= NVDATA_OFFSET, f"{name}: overlaps variable area")
            components[name] = {"offset": offset, "declared_bytes": size,
                                "present_bytes": len(payload), "sha256": sha256(payload)}
            prev_end = offset + size
    edk2 = components["edk2"]
    require(edk2["declared_bytes"] == 0x500000, "unexpected EDK2 FV size")
    fv_start = edk2["offset"]
    fv_length, signature, _, fv_header_length = struct.unpack_from("<Q4sIH", image, fv_start + 32)
    require(signature == b"_FVH" and fv_length == edk2["declared_bytes"],
            "invalid EDK2 FV signature or length")
    require(56 <= fv_header_length <= fv_length and fv_header_length % 2 == 0,
            "invalid EDK2 FV header length")
    fv_header_words = struct.unpack_from(f"<{fv_header_length // 2}H", image, fv_start)
    require(sum(fv_header_words) % 65536 == 0, "EDK2 FV header checksum mismatch")
    return {"bytes": len(image), "sha256": sha256(image), "gpt": partitions,
            "idblock_offset": IDBLOCK_OFFSET, "fit_offset": FIT_OFFSET,
            "fit_header_bytes": header_size, "components": components}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--extract", type=Path, help="create a new directory for FIT payloads")
    args = parser.parse_args()
    try:
        metadata = args.image.stat()
        require(stat.S_ISREG(metadata.st_mode), "input must be a regular file")
        require(FIT_OFFSET + 40 <= metadata.st_size <= 0x800000, "unexpected input image size")
        image = args.image.read_bytes()
        report = inspect(image)
        if args.extract is not None:
            args.extract.mkdir()
            for name, component in report["components"].items():
                if name != "nvdata":
                    start = component["offset"]
                    (args.extract / name).write_bytes(image[start:start + component["present_bytes"]])
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()

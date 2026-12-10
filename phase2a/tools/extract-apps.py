#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Extract the unchanged FFS/PE payloads by GUID from uncompressed M6 FVMAIN."""

import argparse
import hashlib
import struct
from pathlib import Path
from uuid import UUID

APPS = {
    UUID("4ba14f5a-91c3-492c-9beb-c5f771bc2bad"): "NanoPiSetup",
    UUID("9d18d358-1882-4c0c-b960-a54e451326de"): "NanoPiBootPicker",
    UUID("7c04a583-9e3e-4f1c-ad65-e05268d0b4d1"): "Shell",
}
NETWORK_APPS = {
    UUID("f614f0ec-22b6-453a-a29e-fb86b04f1611"): "NanoPiNetworkBoot",
    UUID("879db582-c6d9-4ba6-9af6-df6f7bd8ac17"): "IpxeSnp",
}
FIXTURE = UUID("3a6da507-6cb3-47fa-973c-c0f4e845489f")


def firmware_files(volume):
    if volume[40:44] != b"_FVH" or struct.unpack_from("<Q", volume, 32)[0] != len(volume):
        raise ValueError("bad firmware-volume header")
    offset, _, extension = struct.unpack_from("<HHH", volume, 48)
    if extension:
        offset = max(offset, extension + struct.unpack_from("<I", volume, extension + 16)[0])
    offset = (offset + 7) & ~7
    while offset + 24 <= len(volume):
        header = volume[offset:offset + 24]
        if header == b"\xff" * 24:
            break
        size = int.from_bytes(header[20:23], "little")
        if not 24 <= size <= len(volume) - offset or size == 0xffffff:
            raise ValueError(f"invalid FFS at {offset:#x}")
        yield UUID(bytes_le=header[:16]), volume[offset:offset + size]
        offset = (offset + size + 7) & ~7


def application(file, file_type=9):
    if file[18] != file_type:
        raise ValueError("expected EFI_FV_FILETYPE_APPLICATION")
    offset = 24
    while offset + 4 <= len(file):
        size = int.from_bytes(file[offset:offset + 3], "little")
        if not 4 <= size <= len(file) - offset:
            raise ValueError("invalid FFS section")
        if file[offset + 3] == 0x10:
            payload = file[offset + 4:offset + size]
            pe = struct.unpack_from("<I", payload, 0x3c)[0]
            if payload[:2] != b"MZ" or payload[pe:pe + 6] != b"PE\0\0\x64\xaa":
                raise ValueError("expected AArch64 EFI PE")
            return payload
        offset = (offset + size + 3) & ~3
    raise ValueError("missing PE32 section")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("volume", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--acceptance-volume", action="store_true", help="verify the test FV contains only the three product apps")
    parser.add_argument("--logo-driver", action="store_true", help="also extract the production Logo DXE driver")
    parser.add_argument("--network", action="store_true", help="also extract the iPXE launcher and payload")
    parser.add_argument("--recovery", action="store_true", help="also extract the Recovery launcher")
    args = parser.parse_args()
    if args.logo_driver and args.acceptance_volume:
        parser.error("the test driver is copied separately from Acceptance.fv")
    targets = APPS | NETWORK_APPS if args.network else dict(APPS)
    if args.recovery:
        targets[UUID("9786afad-a2e8-4179-8e21-2792605e4c37")] = "NanoPiRecoveryBoot"
    logo = UUID("4b55f0bc-8b1a-11ec-bd4b-f42a7dcb925d")
    if args.logo_driver:
        targets[logo] = "LogoDxe"
    args.output.mkdir(parents=True, exist_ok=True)
    seen = set()
    for guid, file in firmware_files(args.volume.read_bytes()):
        if guid == FIXTURE or (args.acceptance_volume and file[18] != 0xf0 and guid not in targets):
            raise ValueError(f"unexpected FFS {guid}")
        if guid not in targets:
            continue
        if guid in seen:
            raise ValueError(f"duplicate FFS {guid}")
        seen.add(guid)
        binary = application(file, 7 if guid == logo else 9)
        name = targets[guid]
        (args.output / f"{name}.ffs").write_bytes(file)
        (args.output / f"{name}.efi").write_bytes(binary)
        print(f"{hashlib.sha256(binary).hexdigest()}  {name}.efi ({len(binary)} bytes)")
    if seen != targets.keys():
        raise ValueError("missing " + ", ".join(targets[guid] for guid in targets.keys() - seen))


if __name__ == "__main__":
    main()

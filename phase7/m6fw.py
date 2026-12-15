#!/usr/bin/env python3
"""M6 V1 detached signing and TF rescue. SPDX-License-Identifier: BSD-2-Clause-Patent"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

START, END, SIZE = 1048576, 6294016, 6915584
KEY = Path(__file__).with_name("update.pem")


def require(ok, text):
    if not ok:
        raise ValueError(text)


def digest(data):
    return hashlib.sha256(data).digest()


def header(base, data, build):
    require(len(base) == SIZE and len(data) == END - START, "layout")
    require(data[:4] == bytes.fromhex("d00dfeed") and
            int.from_bytes(data[4:8], "big") in range(40, 2561), "FIT header")
    # Only timestamp and BL33 digest may vary in this pinned FIT generation.
    normalized = bytearray(data[:2560])
    normalized[108:112] = bytes(4)
    normalized[372:404] = bytes(32)
    require(digest(normalized).hex() == "af36439662362baa32765cbf1dac8dde6d995c4ff04eaafba46f2e84e23090ae"
            and digest(data[2560:]) == data[372:404], "unexpected FIT or BL33")
    require(re.fullmatch(b"[0-9a-f]{8,40}", build), "revision")
    return struct.pack("<8sIII40s32s32s32s", b"M6V1FIT", 1, START, len(data),
                       build, digest(data), digest(base[32768:START]),
                       digest(base[END:])).ljust(256, b"\0")


def verify(base, package):
    head, sig, data = package[:256], package[256:512], package[512:]
    require(head == header(base, data, head[20:60].rstrip(b"\0")), "incompatible or corrupt package")
    with tempfile.NamedTemporaryFile() as f:
        f.write(sig)
        f.flush()
        subprocess.run(["openssl", "dgst", "-sha256", "-verify", KEY, "-signature", f.name],
                       input=head, check=True)
    return data


def commit(fd, data):
    for pos, buf in [(2560, data[2560:]), (0, data[:2560])]:
        require(os.pwrite(fd, buf, START + pos) == len(buf), "short write")
        os.fsync(fd)
        require(os.pread(fd, len(buf), START + pos) == buf, "verify failed")


def restore(cid, package, backup):
    require("m6.rescue=tf" in Path("/proc/cmdline").read_text().split(), "boot TF rescue first")
    root = Path("/sys/class/block")
    target, = [x for x in root.glob("mmcblk[0-9]") if
               (x/"device/type").read_text().strip() == "MMC" and
               (x/"device/cid").read_text().strip() == cid]
    require((target/"device/name").read_text().strip() == "AT3SFB" and
            int((target/"size").read_text()) == 61079552, "wrong target")
    dev = Path("/dev")/target.name
    fd = os.open(dev, os.O_RDWR | os.O_EXCL | os.O_SYNC)
    try:
        for i, (start, length) in enumerate([(2048, 16384), (32768, 4096),
                                             (65536, 1048576), (1114112, 6291456)], 1):
            p = root/(target.name + "p" + str(i))
            require(int((p/"start").read_text()) == start and
                    int((p/"size").read_text()) == length, "partition mismatch")
        base = os.pread(fd, SIZE, 0)
        data = verify(base, package)
        with backup.open("xb") as f:
            f.write(base[START:END])
            f.flush()
            os.fsync(f.fileno())
        require(backup.read_bytes() == base[START:END], "backup failed")
        if data != base[START:END]:
            commit(fd, data)
        require(os.pread(fd, SIZE, 0) == base[:START] + data + base[END:], "readback")
        print("FIT verified", digest(data).hex())
    finally:
        os.close(fd)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("image", type=Path, help="reference release (ignored for restore)")
    ap.add_argument("package", type=Path)
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--sign", type=Path)
    mode.add_argument("--restore-cid")
    ap.add_argument("--revision")
    ap.add_argument("--backup", type=Path)
    args = ap.parse_args()
    if args.restore_cid:
        require(args.backup, "need independent --backup")
        restore(args.restore_cid, args.package.read_bytes(), args.backup)
    else:
        raw = args.image.read_bytes()
        if args.sign:
            data = raw[START:END]
            head = header(raw, data, args.revision.encode())
            sig = subprocess.check_output(["openssl", "dgst", "-sha256", "-sign", args.sign], input=head)
            verify(raw, head + sig + data)
            args.package.write_bytes(head + sig + data)
        verify(raw, args.package.read_bytes())

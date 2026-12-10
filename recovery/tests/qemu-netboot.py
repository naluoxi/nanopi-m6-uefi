#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Boot Recovery entirely over a private iPXE and Debian live-boot test network."""
import argparse
from pathlib import Path
import shutil
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "phase3a/ipxe"))
from test_netboot import await_view, config, configure, open_picker, prepare, Qemu


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--media", type=Path, required=True)
    boot, rest = parser.parse_known_args()
    sys.argv[1:] = rest
    args = config()
    out = args.out.resolve()
    network, _, http, https = prepare(out, args.apps, None)
    try:
        for name in ("vmlinuz", "initrd.img", "filesystem.squashfs"):
            shutil.copyfile(boot.media / name, out / "web" / name)
        shutil.copyfile(Path(__file__).resolve().parents[1] / "config/recovery.ipxe", out / "web/recovery.ipxe")
        with Qemu(out, args.apps, args.qemu, args.firmware, network=network, network_test=True, memory=3072) as vm:
            vm.start("recovery-netboot")
            await_view(vm, "System model", 45)
            configure(vm, enable=True, url="http://10.0.2.100/recovery.ipxe")
            open_picker(vm)
            await_view(vm, "Linux version", 100)
            await_view(vm, "root@nanopi-recovery:~#", 180)
            vm.capture("recovery-netboot")
        (out / "results.txt").write_text("PASS: production iPXE, HTTP kernel and initramfs, "
                                        "live-boot fetched SquashFS and reached the Recovery shell.\n")
    finally:
        for server in (http, https):
            server.shutdown()
            server.server_close()


if __name__ == "__main__":
    main()

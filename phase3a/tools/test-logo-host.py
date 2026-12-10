#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Build the production logo transaction logic against a fault-injected disk."""
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parents[1] / "edk2-rockchip/Silicon/Rockchip/Library/M6LogoLib"


def body(source, name, kind):
    start = source.index(f"\n{name} (")
    end = source.index("\n}", start)
    return kind + source[start:end + 2]


def main():
    image = (SOURCE / "Image.c").read_text()
    resource = (SOURCE / "Resource.c").read_text()
    types = resource[resource.index("#define RESOURCE_VERSION"):resource.index("\nSTATIC\nEFI_STATUS")]
    functions = [body(image, "M6InspectBmp", "EFI_STATUS"), body(resource, "M6ReadLogo", "EFI_STATUS"),
                 body(resource, "M6WriteLogo", "EFI_STATUS")]
    functions.extend(body(resource, name, "static EFI_STATUS")
                     for name in ("Header", "Latest", "ReadPayload", "WriteAndFlush"))
    harness = (HERE / "test-logo-host.c").read_text().replace("/* TYPES */", types)
    harness = harness.replace("/* IMPLEMENTATION */", "\n".join(functions))
    with tempfile.TemporaryDirectory() as work:
        src, program = Path(work) / "host.c", Path(work) / "host"
        src.write_text(harness)
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                        str(src), "-lz", "-o", str(program)], check=True)
        subprocess.run([str(program)], check=True)


if __name__ == "__main__":
    main()

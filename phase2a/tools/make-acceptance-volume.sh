#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Repackage production FFS files for generic virt; preserve the image payloads.
set -euo pipefail
genfv=$(realpath "${1:?GenFv path}")
source_ffs=$(realpath "${2:?Directory of extracted production FFS files}")
destination=$(realpath -m "${3:?Acceptance FV path}")

# GenFv consumes pre-packaging state bytes, and converts them to erase polarity 1.
python3 - "$source_ffs" "$destination" <<'PY'
from pathlib import Path
import sys

source, destination = map(Path, sys.argv[1:])
staging = destination.parent / "raw-ffs"
staging.mkdir(parents=True, exist_ok=True)
names = ["NanoPiSetup", "NanoPiBootPicker", "Shell"]
if (source / "NanoPiNetworkBoot.ffs").is_file():
    names += ["NanoPiNetworkBoot", "IpxeSnp"]
if (source / "NanoPiRecoveryBoot.ffs").is_file():
    names += ["NanoPiRecoveryBoot"]
for name in names:
    file = bytearray((source / f"{name}.ffs").read_bytes())
    if file[23] != 0xf8:
        raise ValueError(f"unexpected on-flash file state for {name}")
    file[23] ^= 0xff
    (staging / f"{name}.ffs").write_bytes(file)
PY
raw="$(dirname "$destination")/raw-ffs"
files=(-f "$raw/NanoPiSetup.ffs" -f "$raw/NanoPiBootPicker.ffs" -f "$raw/Shell.ffs")
if test -f "$source_ffs/NanoPiNetworkBoot.ffs"; then
  files+=(-f "$raw/NanoPiNetworkBoot.ffs" -f "$raw/IpxeSnp.ffs")
fi
if test -f "$source_ffs/NanoPiRecoveryBoot.ffs"; then
  files+=(-f "$raw/NanoPiRecoveryBoot.ffs")
fi
"$genfv" -b 4096 "${files[@]}" \
  -o "$destination" --FvNameGuid 53664986-bdb6-4f90-82f0-deb19b24a597

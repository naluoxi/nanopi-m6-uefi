#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Emit an isolated, compressed synthetic GPT/ESP with a damaged EFI file.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
source "$root/config/esp.env"
work=$(mktemp -d)
trap 'rm -f "$work"/{disk.raw,esp.fat,bad.efi}; rmdir "$work"' EXIT
cd "$work"
truncate -s 96M disk.raw
truncate -s 64M esp.fat
sgdisk -n 1:2048:+64M -t 1:ef00 -u "1:$RECOVERY_ESP_GUID" disk.raw >&2
mformat -F -i esp.fat -v M6BADTEST ::
mmd -i esp.fat ::/EFI ::/EFI/NanoPi
printf 'damaged EFI fixture\n' > bad.efi
mcopy -i esp.fat bad.efi "::/$RECOVERY_ESP_PATH"
dd if=esp.fat of=disk.raw bs=1M seek=1 conv=notrunc,sparse status=none
zstd -q -c disk.raw

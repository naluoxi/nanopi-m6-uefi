#!/bin/bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Make only new, regular test files. $1 is an AArch64 EFI application fixture.
set -euo pipefail
app=$(realpath "$1")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
for disk in a b; do
  truncate -s 52M "$disk.raw"
  printf 'label: gpt\nsize=16M,type=U\nsize=16M,type=U\nsize=16M,type=L\n' |
    sfdisk "$disk.raw" >&2
  for i in 0 1 2; do
    mkfs.fat -C fs 16384 >&2
    mmd -i fs ::EFI ::EFI/BOOT
    mcopy -i fs "$app" ::EFI/BOOT/BOOTAA64.EFI
    for dir in "Os$disk$i" Tools; do mmd -i fs "::EFI/$dir"; done
    mcopy -i fs "$app" ::EFI/Tools/mmAA64.efi
    mcopy -i fs "$app" ::EFI/Tools/update.efi
    mcopy -i fs "$app" "::EFI/Os$disk$i/grubaa64.efi"
    mcopy -i fs "$app" "::EFI/Os$disk$i/shimaa64.efi"
    if [[ $i == 0 ]]; then
      mmd -i fs ::EFI/Other
      mcopy -i fs "$app" ::EFI/Other/systemd-bootaa64.efi
    fi
    dd if=fs of="$disk.raw" bs=1M seek=$((1+i*16)) conv=notrunc status=none
    rm fs
  done
done
tar czf - a.raw b.raw

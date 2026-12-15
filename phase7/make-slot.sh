#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Build unsigned B files on the isolated Debian arm64 builder, sign off-board.
set -euo pipefail
base=$(dirname "$(realpath "$0")")
mode=${1:?build or sign}
out=${2:?bundle directory}
case $mode in
    build)
        live=${3:?Recovery output}
        mkdir "$out"
        bash "$base/../recovery/build/grub-menu.sh" emmc-b "${4:-desktop}" >"$out/b.cfg"
        grub-script-check "$out/b.cfg"
        grub-mkstandalone --format=arm64-efi --locales='' --fonts='' --themes='' \
            --output="$out/RecoveryB.efi" "boot/grub/grub.cfg=$out/b.cfg" \
            "recovery/vmlinuz=$live/vmlinuz" "recovery/initrd.img=$live/initrd.img"
        cp "$live/filesystem.squashfs" "$out/"
        ;;
    sign)
        private=${3:?signing key outside bundle}
        sha() { openssl dgst -sha256 -binary <"$1" | od -An -tx1 | tr -d ' \n'; printf '  -\n'; }
        { printf 'M6-Recovery-B-v1\n'; sha "$out/RecoveryB.efi"; sha "$out/filesystem.squashfs"; } >"$out/slot.manifest"
        openssl dgst -sha256 -sign "$private" -out "$out/slot.sig" "$out/slot.manifest"
        openssl dgst -sha256 -verify "$base/update.pem" -signature "$out/slot.sig" "$out/slot.manifest"
        ;;
    *) exit 2 ;;
esac

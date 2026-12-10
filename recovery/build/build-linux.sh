#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -euo pipefail
# The caller protects the run directory. Keep returned metadata and media readable by its owner.
umask 022
base=$(cd "$(dirname "$0")" && pwd)
out=${1:?Output directory}
cache=${2:?Linux cache directory}
export RECOVERY_PROFILE=${3:?Profile}
export RECOVERY_SNAPSHOT=${4:-}
commit=${5:?Source commit}
test "$(dpkg --print-architecture)" = arm64
test "$(id -u)" -eq 0
for tool in mmdebstrap mksquashfs grub-mkstandalone grub-script-check xorriso mformat sgdisk mke2fs zstd; do
    if ! command -v "$tool" >/dev/null; then
        echo "Missing $tool. Install the build dependencies with sudo bash recovery/build/install-deps.sh." >&2
        exit 1
    fi
done
mkdir -p "$cache" "$out"
export RECOVERY_ROOT_PATH="$cache/root"
export RECOVERY_APT_CACHE="$cache/apt-archives"
export RECOVERY_REUSE_ROOT=0
if [[ -f "$cache/root-ready" ]]; then
    RECOVERY_REUSE_ROOT=1
elif [[ -e "$RECOVERY_ROOT_PATH" ]]; then
    mv "$RECOVERY_ROOT_PATH" "$(mktemp -d "$cache/failed.XXXXXXXX")/root"
fi
rm -f "$cache/root-ready"

printf 'commit=%s\nprofile=%s\nsnapshot=%s\ncache_reused=%s\nstarted_utc=%s\n' \
    "$commit" "$RECOVERY_PROFILE" "${RECOVERY_SNAPSHOT:-rolling}" "$RECOVERY_REUSE_ROOT" \
    "$(date -u +%FT%TZ)" >"$out/build-info.txt"
dpkg-query -W mmdebstrap xorriso grub-common grub-efi-arm64-bin mtools gdisk e2fsprogs squashfs-tools zstd >"$out/build-deps.tsv"
SECONDS=0
bash "$base/make-root.sh" "$out"
printf 'root_seconds=%s\n' "$SECONDS" >>"$out/build-info.txt"
touch "$cache/root-ready"
SECONDS=0
bash "$base/make-media.sh" "$out"
printf 'media_seconds=%s\n' "$SECONDS" >>"$out/build-info.txt"
cp "$base/../config/recovery.ipxe" "$out/"
(cd "$out" && sha256sum recovery.ipxe >>SHA256SUMS && sha256sum -c SHA256SUMS)

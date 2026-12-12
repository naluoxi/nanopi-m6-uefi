#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
source_tree=$(realpath "${1:?Pass a dedicated iPXE v2.0.0 Git checkout}")
output=$(realpath -m "${2:?Pass the output EFI path}")
revision=12798ec29aa8a64d8675c4378b99f5fe28447afb

test "$(git -C "$source_tree" rev-parse HEAD)" = "$revision"
git -C "$source_tree" diff --quiet HEAD
patch=$(mktemp)
trap 'rm -f "$patch"' EXIT
cat "$here/dhcp-autoboot.patch" "$here/network-path.patch" > "$patch"
git -C "$source_tree" apply "$patch"
trap 'git -C "$source_tree" apply -R "$patch"; rm -f "$patch"' EXIT
export LC_ALL=C TZ=UTC
export SOURCE_DATE_EPOCH=$(git -C "$source_tree" show -s --format=%ct HEAD)

install -d "$source_tree/src/config/local/m6" "$(dirname "$output")"
install -m 644 "$here/general.h" "$here/crypto.h" "$source_tree/src/config/local/m6/"
make -C "$source_tree/src" -j"${M6_IPXE_JOBS:-4}" CONFIG=m6 \
    CROSS_COMPILE="${CROSS_COMPILE:-aarch64-linux-gnu-}" TRUST_EXT=1 bin-arm64-efi/snp.efi
install -m 644 "$source_tree/src/bin-arm64-efi/snp.efi" "$output"
sha256sum "$output"

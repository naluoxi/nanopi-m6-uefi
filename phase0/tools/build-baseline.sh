#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Build from a fresh, fully initialized v1.1 checkout. Output goes outside it.
set -euo pipefail

if [[ $# != 2 ]]; then
    echo "Usage: $0 CLEAN_UPSTREAM_CHECKOUT NEW_EVIDENCE_DIRECTORY" >&2
    exit 2
fi

source_dir=$(realpath "$1")
evidence_dir=$(realpath -m "$2")
case "$evidence_dir/" in
    "$source_dir/"*) echo "Evidence directory must be outside the source tree" >&2; exit 2 ;;
esac
cd "$source_dir"
test "$(git rev-parse HEAD)" = 6a682c0ef3ed74feb8b0d98f1c2aa771ddfbae18
test "$(git describe --tags --always)" = v1.1
test -z "$(git status --porcelain)"
test ! -e workspace
test ! -e RK3588_NOR_FLASH.img
submodules=$(git submodule status --recursive)
test -n "$submodules"
if grep -q '^[^ ]' <<< "$submodules"; then
    echo "A submodule is unavailable or differs from its gitlink" >&2
    exit 1
fi
git submodule foreach --quiet --recursive 'test -z "$(git status --porcelain)"'

mkdir "$evidence_dir"
printf '%s\n' "$submodules" > "$evidence_dir/submodules.txt"
git rev-parse HEAD > "$evidence_dir/upstream-commit.txt"

export LC_ALL=C TZ=UTC
# EDK2 schedules modules itself. Its generated FFS rules rely on serial make
# within a module because DEBUG/*.efi is a side effect of another rule.
unset MAKEFLAGS MFLAGS
{
    date -u --iso-8601=seconds
    uname -m
    cat /etc/os-release
    nproc
    gcc --version
    aarch64-linux-gnu-gcc --version
    aarch64-linux-gnu-ld --version
    python3 --version
    iasl -v
    dtc --version
    make --version
    openssl version
} > "$evidence_dir/tools.txt"
dpkg-query -W > "$evidence_dir/packages.tsv"

/usr/bin/time -v ./build.sh --device nanopi-m6 --release RELEASE \
    2>&1 | tee "$evidence_dir/build.log"
fv=workspace/Build/NanoPi-M6/RELEASE_GCC/FV
cp RK3588_NOR_FLASH.img "$evidence_dir/nanopi-m6_UEFI_Release_v1.1.img"
cp workspace/{idblock.bin,nanopi-m6_EFI.itb} "$fv"/{BL33_AP_UEFI.Fv,NOR_FLASH_IMAGE.fd} "$evidence_dir/"
cp arm-trusted-firmware/build/rk3588_reference_pmic/release/bl31/bl31.elf "$evidence_dir/"
(
    cd "$evidence_dir"
    sha256sum nanopi-m6_UEFI_Release_v1.1.img idblock.bin nanopi-m6_EFI.itb \
        BL33_AP_UEFI.Fv NOR_FLASH_IMAGE.fd bl31.elf > SHA256SUMS
    stat --printf='%s %n\n' nanopi-m6_UEFI_Release_v1.1.img idblock.bin nanopi-m6_EFI.itb \
        BL33_AP_UEFI.Fv NOR_FLASH_IMAGE.fd bl31.elf > sizes.txt
)
test -z "$(git status --porcelain)"

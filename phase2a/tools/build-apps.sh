#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -eo pipefail
# Run at the root of a checkout with the Phase 0 submodules and BaseTools.
board=edk2-rockchip/Platform/FriendlyElec/NanoPi-M6
out=$(realpath -m "${1:?Pass an output directory}")
mkdir -p "$out"
export LC_ALL=C TZ=UTC
export WORKSPACE="$PWD/workspace"
export GCC_AARCH64_PREFIX=aarch64-linux-gnu-
export PACKAGES_PATH="$PWD/edk2:$PWD/edk2-rockchip:$PWD/devicetree:$PWD/edk2-non-osi:$PWD/edk2-platforms:$PWD"
unset MAKEFLAGS MFLAGS
if ! test -x edk2/BaseTools/Source/C/bin/GenFw; then
  make -C edk2/BaseTools > "$out/basetools.log" 2>&1
fi
source "$PWD/edk2/edksetup.sh" --reconfig >/dev/null
for module in NanoPiSetup NanoPiBootPicker Tests/Fixture Tests/NetworkTarget; do
    log="$out/test-${module##*/}.log"
    build -s -n 0 -a AARCH64 -t GCC -b RELEASE -p "$board/NanoPi-M6.dsc"       -m "$board/Setup/$module.inf" -D NANOPI_SETUP_TEST=TRUE       -D FIRMWARE_VER="$(git describe --tags --always)"       > "$log" 2>&1 || { tail -80 "$log"; exit 1; }
done
for app in NanoPiSetup NanoPiBootPicker SetupFixture NetworkTarget; do
    file=$(find workspace -path "*/OUTPUT/$app.efi" -print -quit)
    test -n "$file"
    cp "$file" "$out/"
done
(cd "$out"; sha256sum *.efi > APPLICATIONS.sha256)

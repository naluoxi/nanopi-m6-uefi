#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -euo pipefail
apt-get update
apt-get install -y --no-install-recommends \
    ca-certificates debian-archive-keyring gpg mmdebstrap python3 squashfs-tools \
    xorriso grub-efi-arm64-bin grub-common mtools gdisk e2fsprogs zstd openssh-client

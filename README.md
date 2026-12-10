# NanoPi M6 V1 UEFI Firmware

An independent, board-specific fork of [edk2-porting/edk2-rk3588](https://github.com/edk2-porting/edk2-rk3588), based on upstream [v1.1](https://github.com/edk2-porting/edk2-rk3588/releases/tag/v1.1). The goal is to boot an unmodified ARM64 Linux installer and install and maintain a standard GPT/ESP system on NVMe using distribution kernels.

## Current status

**Phase 2A.1 has passed offline build and QEMU/HVF acceptance. This experimental firmware has not booted on the NanoPi M6 V1.** The `milestone/phase2a` tag identifies source and test tooling. Experimental images and local evidence remain outside Git.

- Phase 0 pinned the build inputs and verified the stock firmware layout.
- Phase 1A embedded the upstream NanoPi M6 V1 Mainline FDT and retained Vendor DTB support.
- Phase 2A and 2A.1 added the classic blue/gray text Setup, standard EFI boot management, a one-time picker, USB rescan and EFI file browsing. The image's own EDK2 Shell passed interactive tests through Tools, the picker and a serial-only console on generic AArch64 QEMU.
- Phase 1B and 2B are pending physical recovery equipment and dedicated test media. The board's startup chain, original-ISO installation and hardware variable persistence remain open.

See the [development status and reuse matrix](STATUS.md), [Phase 2A.1 evidence summary](phase2a/POLISH.md), [handoff](NEXT-SESSION.md) and [upstream pin and lock](phase0/UPSTREAM.md).

## Build and verify

From an isolated Debian amd64 build environment with the [documented dependencies](phase0/BUILD.md):

```sh
git submodule update --init --recursive
git submodule status --recursive | awk '{print $1, $2}' | diff - phase0/submodules.lock
LC_ALL=C TZ=UTC ./build.sh --device nanopi-m6 --release RELEASE
python3 phase0/tools/inspect-image.py RK3588_NOR_FLASH.img
```

See [QEMU/HVF instructions](phase2a/TESTING.md) for firmware applications. The `main` branch contains the M6 project. The `master` branch retains upstream history for reference and synchronization.

## NanoPi System Recovery

Phase 4A passed offline acceptance for the independent Debian ARM64 rescue system. Core and Desktop produce a standard Live ISO and separate eMMC partition images. Both start in a Linux console. Desktop additionally includes on-demand XFCE and GParted. NanoPi eMMC boot remains pending physical acceptance.

On an Apple Silicon Mac with Homebrew QEMU, run:

```sh
bash recovery/build.sh --profile desktop --output .local/recovery-build --clean
```

See the [Recovery build guide](recovery/docs/BUILD.md) for native Debian ARM64, cache reuse, official rolling sources and Debian Snapshot.

## Credits and licenses

This fork builds on the edk2-porting, TianoCore, Rockchip and upstream contributors' work. See the [upstream README](README.upstream.md) for the original documentation, credits and license notices. Upstream component licenses and SPDX identifiers continue to apply, including BSD-2-Clause-Patent for most EDK2 code and the individual licenses for imported Linux DTS and third-party components.

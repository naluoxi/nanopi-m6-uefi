# NanoPi M6 V1 UEFI Firmware

An independent, board-specific fork of [edk2-porting/edk2-rk3588](https://github.com/edk2-porting/edk2-rk3588), based on upstream [v1.1](https://github.com/edk2-porting/edk2-rk3588/releases/tag/v1.1). The goal is to boot an unmodified ARM64 Linux installer and install and maintain a standard GPT/ESP system on NVMe using distribution kernels.

## Current status

[Phase 7 update and recovery guide](phase7/README.md) covers the signed M6FW utility, SD rescue modes, manual firmware recovery and the independent Desktop Recovery slot switch. Keep a verified external fallback before updating. Firmware replacement uses one FIT slot.

**[Phase 6](phase6/MILESTONE.md) has run on NanoPi M6 V1 hardware.** The board cold-boots EDK2 from eMMC. Stock Debian 13.8 and Ubuntu Server 26.04.1 ARM64 installers completed installation to a separate NVMe test disk and the installed systems booted automatically.

![Boot priority selector captured over HDMI on the NanoPi M6](phase6/images/boot.png)

- **Del** opens [Setup](phase6/SETUP.md). Mix a specific EFI loader with [automatic disk, USB and network priorities](phase6/BOOT-PRIORITIES.md). **F12** opens the one-time picker.
- **F11** starts the separately deployed [Desktop Recovery](recovery/docs/DEPLOY.md), even with NVMe removed. Normal Linux boots hide eMMC by default.
- Firmware settings persist. [Runtime boot compatibility](phase5/README.md) accepts Boot#### and BootOrder edits in RAM for the current OS session only. Save lasting preferences in Setup.
- Mainline FDT is the default. See [display handoff](hil/DISPLAY-HANDOFF.md) for fixed GOP and native KMS tradeoffs.

The [verification matrix](STATUS.md) distinguishes hardware tests from simulation. The milestone tracks source and documentation. No firmware image is distributed here.

## Build and verify

From an isolated Debian amd64 build environment with the [documented dependencies](phase0/BUILD.md):

```sh
git submodule update --init --recursive
git submodule status --recursive | awk '{print $1, $2}' | diff - phase0/submodules.lock

ipxe_work=$(mktemp -d)
git clone https://github.com/ipxe/ipxe.git "$ipxe_work/source"
git -C "$ipxe_work/source" checkout --detach 12798ec29aa8a64d8675c4378b99f5fe28447afb
bash phase3a/ipxe/build.sh "$ipxe_work/source" "$ipxe_work/snp.efi"

LC_ALL=C TZ=UTC ./build.sh --device nanopi-m6 --release RELEASE \
    --edk2-flags "-D M6_IPXE_EFI=$ipxe_work/snp.efi"
python3 phase0/tools/inspect-image.py RK3588_NOR_FLASH.img
```

See the [iPXE build requirements](phase3a/IPXE.md) and [QEMU/HVF instructions](phase2a/TESTING.md) for firmware applications. The `main` branch contains the M6 project. The `master` branch retains upstream history for reference and synchronization.

## NanoPi System Recovery

Phase 4A and 4A.1 passed offline acceptance for the independent Debian ARM64 rescue system. Core and Desktop produce a standard Live ISO and separate eMMC partition images. Both start in a Linux console. Desktop additionally includes on-demand XFCE and GParted. Desktop passed a physical eMMC cold boot with NVMe removed.

On an Apple Silicon Mac with Homebrew QEMU, run:

```sh
bash recovery/build.sh --profile desktop --output .local/recovery-build --clean
```

See the [Recovery build guide](recovery/docs/BUILD.md) for native Debian ARM64, cache reuse, official rolling sources and Debian Snapshot.

## Credits and licenses

This fork builds on the edk2-porting, TianoCore, Rockchip and upstream contributors' work. See the [upstream README](README.upstream.md) for the original documentation, credits and license notices. Upstream component licenses and SPDX identifiers continue to apply, including BSD-2-Clause-Patent for most EDK2 code and the individual licenses for imported Linux DTS and third-party components.

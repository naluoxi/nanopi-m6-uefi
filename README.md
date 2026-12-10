# NanoPi M6 V1 UEFI Firmware

An independent, board-specific fork of [edk2-porting/edk2-rk3588](https://github.com/edk2-porting/edk2-rk3588), based on upstream [v1.1](https://github.com/edk2-porting/edk2-rk3588/releases/tag/v1.1). The goal is to boot an unmodified ARM64 Linux installer and install and maintain a standard GPT/ESP system on NVMe using distribution kernels.

## Current status

**Phase 4A.1 passed offline acceptance. NanoPi M6 V1 boot and physical eMMC deployment remain pending.** The `milestone/phase4a` tag records the reviewed source. Firmware images and local evidence stay outside Git.

- Embedded Mainline FDT, classic text Setup, EFI boot management and the firmware's own UEFI Shell.
- CPU and RTC settings, FDT device policies, and persistent boot logo management.
- Embedded SNP iPXE with native PXE alongside DHCP, BOOTP and ProxyDHCP discovery on the iPXE path.
- Independent Debian ARM64 Recovery, with Core and Desktop media, a verified no-cache Desktop build, and tested eMMC launch through the generic HVF harness.

See the [status and reuse matrix](STATUS.md) and [board acceptance queue](NEXT-SESSION.md) for the remaining hardware checks.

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

Phase 4A and 4A.1 passed offline acceptance for the independent Debian ARM64 rescue system. Core and Desktop produce a standard Live ISO and separate eMMC partition images. Both start in a Linux console. Desktop additionally includes on-demand XFCE and GParted. NanoPi eMMC boot remains pending physical acceptance.

On an Apple Silicon Mac with Homebrew QEMU, run:

```sh
bash recovery/build.sh --profile desktop --output .local/recovery-build --clean
```

See the [Recovery build guide](recovery/docs/BUILD.md) for native Debian ARM64, cache reuse, official rolling sources and Debian Snapshot.

## Credits and licenses

This fork builds on the edk2-porting, TianoCore, Rockchip and upstream contributors' work. See the [upstream README](README.upstream.md) for the original documentation, credits and license notices. Upstream component licenses and SPDX identifiers continue to apply, including BSD-2-Clause-Patent for most EDK2 code and the individual licenses for imported Linux DTS and third-party components.

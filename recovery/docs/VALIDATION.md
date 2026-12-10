# Phase 4A offline validation

Phase 4A packages Debian 13 ARM64 with `7.3.4+deb13-arm64` from the official Debian Backports package `7.3.4-1~bpo13+1`. Core carries 359 packages and the optional Desktop ISO carries 553. The latter starts in the same console mode and provides XFCE, a graphical terminal, and GParted on demand. The exact manifests, tool versions, logs, command lines, screenshots and media are archived under `.local/artifacts/phase4a/recovery/`.

## Recovery and ISO

| Evidence | Test |
| --- | --- |
| `hvf-core-release/` | Standard AArch64 UEFI optical El Torito and hybrid disk UEFI boots. Verified local tty1 and ttyAMA0, multi-user state, SquashFS and RAM OverlayFS, and a clean overlay after reboot. |
| `hvf-core-release/optical-network/ssh-test.log` | SLIRP DHCP, isolated wire DNS reply, public-key SSH, remote commands and SCP both directions. GPT/FAT, ext4, Btrfs, mount/unmount, chroot, fsck, ddrescue backup/restore with byte comparison, LUKS and LVM on a separately identified scratch device. Built an AArch64 removable EFI file and checked the PE header and firmware entries. |
| `hvf-core-release/results.txt` | Booted with no NVMe, an empty NVMe and an NVMe with damaged GPT metadata. Before/after digests of the two disposable NVMe images matched. Boot without a NIC remained usable. |
| `hvf-desktop-acceptance/` | Started XFCE from the Linux console, opened the terminal and GParted on a 64 MiB synthetic disk, then returned to the console. |
| `hvf-netboot/` and `logs/hvf-netboot.log` | The iPXE binary extracted from RELEASE obtained DHCP and downloaded the actual Recovery kernel and initramfs. The Linux initramfs fetched the matching SquashFS over a private HTTP endpoint and reached the shell. |
| `hvf-emmc-complete/` and `hvf-emmc-final/` | Used the production Tools and Picker binaries, actual firmware-volume Recovery launcher and candidate GPT/FAT/ext4 image. All three entry flows reached the Debian shell without NVMe. Linux `efibootmgr` matched the preboot BootOrder. Missing media and an invalid EFI file returned control. |

QEMU used generic AArch64 virt with HVF, two CPUs and 3 GiB for standalone Recovery, and the firmware fixture used 3 GiB for Recovery child boots. The fixture receives F11 and loads the exact RELEASE application by FFS GUID. It stubs the M6 FDT scope interface so Linux receives the QEMU virt tree. The host FDT test runs the production scope functions against the real embedded trees and checks removal and restoration of the previous Vendor table. This leaves board BDS timing, RK3588S hardware initialization and the actual M6 kernel handoff for hardware acceptance. No NanoPi network connection, reboot or storage change occurred in this phase.

The Debian config enables Rockchip PCIe host and built-in 8250 DesignWare, with MMC, Rockchip regulators/PHYs, GMAC, PHY and NVMe modules in the initramfs. It carries Rockchip DRM as a module and EFI framebuffer support. The virtio-gpu XFCE acceptance demonstrates the software desktop path. M6 HDMI, GOP framebuffer lifetime and Rockchip DRM handoff still need board evidence.

## Firmware regression

CT 101 built NanoPi M6 V1 RELEASE from `509f25824ff52b094778c826f93c29d219072e28`. Later commits add independent media, tests and documentation. The exact command in the configured firmware checkout was:

```sh
export LC_ALL=C TZ=UTC
/usr/bin/time -v ./build.sh --device nanopi-m6 --release RELEASE \
  --edk2-flags "-D M6_IPXE_EFI=$IPXE_EFI"
```

The build and package took 2:47.32 with GCC 14.2.0 on Debian 13 amd64. The iPXE input came from the Phase 3A.3 locked build. BaseTools passed 303 checks. The fixture repacked the RELEASE FFS payloads and verified each PE against the original extraction. Both embedded FDT files, Shell, Logo and iPXE payloads matched the accepted Phase 3A.3 bytes. GPT, IDB, FIT offsets and component extents, and Variable Store bounds stayed fixed. BL33 consumed 1,697,576 of 5,242,880 bytes, leaving 3,545,304 bytes. Recovery Linux files are carried by the ESP/root image outside BL33.

The host checks passed for FDT publication and Recovery scoping, platform policy and Logo storage. The HVF evidence includes Setup 80×25 and 80×50, BootOrder/BootNext, file browser, Shell, CPU/RTC controls, graphics and serial Logo tests, and iPXE DHCP/static IP/DNS/HTTP/TFTP/TLS/ProxyDHCP. The regression folder records which harness generated each result.

## Build and artifact provenance

The Recovery build inputs match commit `a5fe4b85ec17f68eb7ac149d5c5bbad58d043bc5`. The initial Core debootstrap-equivalent pass used mmdebstrap 1.5.7 and took about 187 seconds. After development fixes, the final cached Core root stage took 19.19 seconds and Core media packaging took 11.36 seconds. Desktop reused a copy of the Core cache and installed its profile in 1:42.61, then built its ISO in 1.13 seconds. Those measurements are separate from test runs.

See `ARTIFACTS.tsv` in the private archive for exact byte sizes and SHA-256. Core output is under `media/memdisk/`, Desktop under `media/desktop/`, iPXE files under `network/`, and EDK2 under `firmware/`. Previous experiments remain available separately from these delivery copies. Build instructions are in [DESIGN.md](DESIGN.md) and the board handoff is in [DEPLOY.md](DEPLOY.md).

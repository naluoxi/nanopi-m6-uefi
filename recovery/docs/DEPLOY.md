# eMMC staging and first board acceptance

This procedure is for a separate hardware session after the eMMC, a working spare TF, reader, UART, HDMI and an independent scratch installation target are available, and the user has authorized board deployment.

Use the Desktop profile's matching ESP and live partition images for the first deployment. It still boots to the console. Start XFCE from the local display with `startx /usr/bin/startxfce4` when needed. The [build guide](BUILD.md) identifies the expected outputs.

| Candidate area | 512-byte logical sectors or offset | Content |
| --- | --- | --- |
| Primary GPT | LBA 0–33 | Existing partition table and protected entry intervals |
| Rockchip IDB start | LBA 64, 32 KiB | Existing loader |
| Rockchip FIT | LBA 2048, 1 MiB | Existing firmware partition through LBA 18431 |
| Variable Store | 0x7c0000, 192 KiB | Existing region within the reserved firmware partition |
| Logo resources | 16–18 MiB | Existing resource partition type and two-slot format |
| Recovery ESP | 32–544 MiB | FAT32 with the standalone EFI loader containing its kernel and initramfs. PARTUUID `3b49a761-d3b5-4b20-b078-6e9d767ef3ec` |
| Recovery live | 544–3616 MiB | ext4 wrapper and read-only SquashFS payload. PARTUUID `26707a8a-c865-4fea-9b61-d27f853dc279` |
| Future Recovery slot | 3616–6688 MiB | Space for future independent updates |
| Backup GPT | Actual end of attached eMMC | Recreate from the verified geometry of that eMMC |

1. Establish a known-good spare TF cold boot, UART capture and offline rollback before connecting or writing the new eMMC. With the system on known-good boot media, verify the eMMC by CID, capacity, sysfs path and GPT. Record a separate checksum-backed backup of any existing contents and protect the production NVMe and the current TF.
2. Check the eMMC geometry and the existing layout. The 8 GiB QEMU GPT fixture contains the candidate partition layout but its Rockchip boot regions are empty. Use the separate packed RELEASE image only for already authorized firmware staging, with the current variable-store and Logo preservation boundaries from the firmware build guide. Copy the separately verified Recovery ESP and live payload only to the matching Recovery partitions. Preserve firmware, Logo and EFI variable ranges during future Recovery replacements. Stage first install on the new eMMC with independent verification of both ends of each written extent.
3. Boot the eMMC with the production NVMe physically disconnected. Capture cold boot and test F11, then Tools and F12, and verify the board Mainline FDT, eMMC root PARTUUID, UART, HDMI and USB keyboard. Record `findmnt`, `lsblk`, the boot log, and the model from `/sys/firmware/devicetree/base/model`. Verify there was no BootOrder change.
4. On the isolated Ethernet network, verify link negotiation, DHCP, DNS, public-key SSH and file transfer. Check the current host fingerprint from the console. Verify read-only RootFS and disappearance of a temporary file across a cold start. Test malformed or missing Recovery artifacts using separate lab media. A missing EFI loader or EFI image failure should return to normal firmware; Linux/initramfs failures after handoff require booting a known-good medium.
5. Reconnect production NVMe only after the independent path succeeds. Recheck table, filesystems and SMART without mounting production filesystems read-write. Use a separately identified disposable disk for write/repair tests. If eMMC exit or boot selection is unreliable, power down under the hardware plan, remove the new eMMC and use the known-good spare TF. Retain MaskROM as a separate low-level recovery path.

Follow [Phase 1B](../../phase1a/PHASE1B.md) and the Phase 2B physical UI checks independently. This procedure preserves the ordinary unmodified installer and NVMe boot path.

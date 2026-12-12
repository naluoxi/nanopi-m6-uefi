# Next session handoff

Start from `main` or the annotated `milestone/phase4a` tag. Phase 3A.1 through 4A.1 passed offline acceptance. The `milestone/phase2a` tag preserves the earlier public baseline. `master` retains the upstream reference. Keep the [pinned gitlinks](phase0/submodules.lock).

The private publication handoff is under `.local/closeout/phase4a/`. It indexes the accepted firmware, Desktop Recovery media, SHA-256 sums, build logs and test screenshots. Build records retain the original source IDs. The published commits group those changes by feature. Rebuilding may change the image bytes because the firmware includes a Git description. The simulated Recovery GPT disk is for QEMU. For physical deployment identify the actual eMMC and use the matching ESP and live partition images.

## Board handoff after HIL.5A and HIL.2.1

The HIL.2.1 investigation found insufficient free sectors. HIL.5A ran first so that production storage could be migrated offline. Keep Debian online and verify live state before intervening. Until the CNC heatsink is fitted, keep load light and builds off-board. Use wired Ethernet for SSH, CH343 UART for reliable input and PicoKVM on the independently powered hub for HDMI. Avoid USB backfeed.

- TF is absent. eMMC p1 holds the firmware area, p2 resources, p3 Recovery ESP and p4 Recovery live files. Keep all four intact. The accepted build displays a pre-publication Git description ending in g509f2582.
- F11 cold booted without NVMe. Tools and F12 also reached Desktop Recovery. The default is a shell with RAM overlay. Use the local tty for `startx /usr/bin/startxfce4`. Wired DHCP can change address and SSH host keys regenerate. Check the host key through UART on each boot. Reconnecting NVMe and later adding its ESP did not cause automatic mounting or writes in Recovery.
- NVMe p1 remains ext4 with its original start LBA 16384 and identifiers. NVMe p2 is a new 512 MiB FAT32 ESP mounted at /boot/efi. The Debian GRUB menu uses the firmware Mainline FDT with acpi=off and UUID-based root. Both the regular Debian loader and standard BOOTAA64.EFI fallback are on NVMe. Kernel and initramfs hashes were preserved. The Debian update-grub hook is installed. A new kernel was not installed or tested.
- Boot0008 reached GRUB through NVMe fallback. Linux efibootmgr created Boot000F and read it back, but the entry and order change disappeared after power-off. Shell bcfg registered the NVMe Debian loader as Boot000E first. BootF100 still starts Recovery. These numbers and filesystem aliases are observations only. Always inspect current device paths before use.
- Private evidence lives in `.local/artifacts/hil/phase5a-recovery/` and `.local/artifacts/hil/phase2.1-nvme-boot/migration/`. Preserve the sparse pre-migration partition backup and block map together. Read plan.md and migration.md before considering any restore. Never replay deployment scripts or apply old GPT geometry to the live system.

## Waiting for review

No further writes, physical interventions or power cycles without authorization. HIL.3 backlog includes four-core SMBIOS reporting versus eight online CPUs, invalid RTC after power loss, intermittent PicoKVM HID after resets and failed Debian USB gadget Ethernet. Recovery observations include duplicate F12 labels, missing wireless firmware, SMART daemon exit without a suitable disk, USB enumeration delays and busy read-only loop devices during shutdown. Recheck after reconnecting hardware.

Future authorized work includes the [unmodified ARM64 ISO plan](phase1a/PHASE1B.md) using a separate target, [GMAC and iPXE tests](phase3a/IPXE.md), CPU/RTC/Logo checks and independent rescue TF validation. MaskROM and RAM-loader reads passed, USB restore writes remain untested. Firmware updating, Watchdog, Runtime MMC and Secure Boot remain parked.

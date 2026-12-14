# Next session handoff

Check the local feature/virtualization branch for [Phase 6.10](phase6/VIRTUALIZATION.md) before using the earlier baseline [milestone/phase6](phase6/MILESTONE.md). Inspect the current Git state and identify the installed disk before any new hardware session. Old feature branch names and build IDs below describe past tests.

[Phase 6.9](recovery/docs/MENU.md) is deployed and accepted. Phase 6.10 RELEASE 5c675d3e is on eMMC and awaits review. KVM passed. Keep the PCIe SMMU mappings and EL2 handoff unchanged. MT7922 VFIO registration failed its coherency check. Production Debian is back online. Use wired SSH first. Keep the prior EFI and SquashFS rollback files outside the active live directory. Upstream synchronization is deferred.

As of 2026-12-14, RELEASE 5c675d3e booted the **production KIOXIA 512 GB NVMe**. The spare disk is no longer installed. The replacement TF was sampled previously but did not appear as a block device during 6.9. [RTC retention and TF read checks](phase3a/HIL3.md#2026-12-14-battery-and-replacement-tf) are recorded separately. Leave the card unchanged.

Use SSH over mDNS first for Linux administration. Reserve PicoKVM for preboot interaction, display verification or recovery when SSH is unavailable. Confirm storage identity and visibility before deployment. Normal Debian hides eMMC by default. Use Recovery SSH for eMMC maintenance when needed. Keep the production NVMe, GPT, variables and logo slots intact.

Review the [mixed priority policy](phase6/BOOT-PRIORITIES.md) before changing boot preferences. Runtime registration is session-only. Public HTTPS trust, long-term RTC drift and native KMS compatibility remain separate issues. Runtime MMC remains frozen. No board action is scheduled by this handoff.

## Earlier test notes

Historical Phase 6.7 on `feature/aptio-setup`. Installed RELEASE `b5ad467d`. [Boot policy](phase6/BOOT-PRIORITIES.md). The first option can be a specific loader with a generic hard disk class behind it. No special Windows loader probe. Preserve the test NVMe, production disk remains separate. Board screenshots and timing in private phase6/ and phase6/67/, release and readback under phase6/r11/. No push.

Historical Phase 6.6 on `feature/aptio-setup`. Installed RELEASE `a63b9515` and the Desktop root from `57c177b7`. Old Recovery image retained as phase6.orig at the live medium root. Evidence under the private Phase 6 directory in 66/ and r8/. No change to network boot priorities. No publication authorized.

Historical Phase 6 on `feature/aptio-setup`. Installed RELEASE `c1c5c05d` and checked direct readback. [Setup notes](phase6/SETUP.md). The test NVMe now runs Debian. F12 direct launch reached GRUB and Linux Boot0015, SSH active, CNC fitted. Review the private HDMI album at `.local/artifacts/hil/phase6/Setup-Phase6.pdf`. Keep the production disk separate. No push.

Historical HIL.5.5 branch `fix/display-handoff`. Installed RELEASE `c93ae19c`, verified by direct readback. [HDMI evidence](hil/DISPLAY-HANDOFF.md) and private `.local/artifacts/hil/phase5.5-display-handoff/uart/graphical/RUN.md`. Owner will install manually. Keep Fixed GOP for Debian 13.8 through installation and first desktop boot. For a complete HDMI-QP kernel, select Advanced → Onboard Devices → HDMI Handoff → Native, save and reset. Final state at closeout: NVMe scratch disk discarded and rechecked blank, physical Debian USB connected, KVM virtual media detached, iPXE restored disabled, outlet off, no CNC cooling. Confirm physical state before further work. No publication authorized.

Previous checkpoint branch was `feature/runtime-boot-compat`. Installed RELEASE `bc382d90`. [Phase 5.4](phase5/README.md) is enabled, with strict mode available. Runtime MMC remains frozen. Both stock installers reached first boot. The test NVMe partition table was then cleared from F11 for the owner's manual installation. Board off, virtual media detached, production disk absent. Check current state before any further work. No publication authorized. Private evidence in `.local/artifacts/hil/phase5.4-runtime-compat/NOTES.md`. Keep the [pinned gitlinks](phase0/submodules.lock).

The private publication handoff is under `.local/closeout/phase4a/`. It indexes the accepted firmware, Desktop Recovery media, SHA-256 sums, build logs and test screenshots. Build records retain the original source IDs. The published commits group those changes by feature. Rebuilding may change the image bytes because the firmware includes a Git description. The simulated Recovery GPT disk is for QEMU. For physical deployment identify the actual eMMC and use the matching ESP and live partition images.

## Board handoff after HIL.5A and HIL.2.1

The HIL.2.1 investigation found insufficient free sectors. HIL.5A ran first so that production storage could be migrated offline. Keep Debian online and verify live state before intervening. Until the CNC heatsink is fitted, keep load light and builds off-board. Use wired Ethernet for SSH, CH343 UART for reliable input and PicoKVM on the independently powered hub for HDMI. Avoid USB backfeed.

- TF is absent. eMMC p1 holds the firmware area, p2 resources, p3 Recovery ESP and p4 Recovery live files. Keep all four intact. Current board firmware is 3d348163. HIL.3 rollback is 84eb2c6a.
- F11 cold booted without NVMe. Tools and F12 also reached Desktop Recovery. The default is a shell with RAM overlay. Use the local tty for `startx /usr/bin/startxfce4`. Wired DHCP can change address and SSH host keys regenerate. Check the host key through UART on each boot. Reconnecting NVMe and later adding its ESP did not cause automatic mounting or writes in Recovery.
- NVMe p1 remains ext4 with its original start LBA 16384 and identifiers. NVMe p2 is a new 512 MiB FAT32 ESP mounted at /boot/efi. The Debian GRUB menu uses the firmware Mainline FDT with acpi=off and UUID-based root. Both the regular Debian loader and standard BOOTAA64.EFI fallback are on NVMe. Kernel and initramfs hashes were preserved. The Debian update-grub hook is installed. A new kernel was not installed or tested.
- Boot0008 reached GRUB through NVMe fallback. Linux efibootmgr created Boot000F and read it back, but the entry and order change disappeared after power-off. Shell bcfg registered the NVMe Debian loader as Boot000E first. BootF100 still starts Recovery. These numbers and filesystem aliases are observations only. Always inspect current device paths before use.
- Private evidence lives in `.local/artifacts/hil/phase5a-recovery/` and `.local/artifacts/hil/phase2.1-nvme-boot/migration/`. The owner requested removal of the sparse pre-migration root image. Remaining metadata cannot restore its data. Read plan.md and migration.md before considering any restore. Never replay deployment scripts or apply old GPT geometry to the live system.

## HIL.4 review

See [installation media and network boot](hil/STANDARD-ARM64.md) and the private evidence index under `.local/artifacts/hil/phase4-standard-arm64/evidence.md`. HIL.3 was accepted. All five stock USB images reached installer UI on the board. Use UART for Debian, HDMI for Ubuntu and both for Fedora. Two Ubuntu releases were tested without console overrides. No distribution-by-transport cross product is required. Official Debian netboot over HTTP and network Recovery are the representative iPXE cases. Automatic TFTP passed first-stage EFI and transferred GRUB, but did not reach its menu. Native PXEv4 was intermittent. Keep the network unchanged. iVentoy was dropped. Superseded by HIL.4.2.

Wait for review before further hardware work. A later clean install test needs a separate blank target. Shut down and isolate power before swapping drives. Physically remove the production SSD. Verify the spare model, capacity and serial and keep all eMMC partitions intact. Only after the owner schedules the test, use an unmodified installer, create the new disk's own ESP and check automatic boot after removing installation media, a distribution kernel update and a second cold start. Preserve the production fallback and Boot000E.

Keep the [HIL.3 record](phase3a/HIL3.md) and private `.local/artifacts/hil/phase3-platform/` evidence. Preserve the original firmware, resource snapshots and both GPT copies. Expected settings are CPU Default, Mainline FDT, USB Host, built-in logo, 5 seconds and Debian first. The gadget unit failure in Host mode is expected. OTG requires explicit selection. Recovery follow-up includes duplicate F12 labels, missing wireless firmware, SMART daemon exit without a suitable disk, USB enumeration delays and busy read-only loop devices during shutdown. Check battery polarity before fitting. Independent rescue TF is unverified.

RTC battery remains disconnected. Keep UART available for USB reset issues. MaskROM and RAM-loader reads passed. Disaster-recovery writes, firmware updating, Watchdog, Runtime MMC, hiding eMMC and Secure Boot remain parked.

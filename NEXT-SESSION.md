# Next session handoff

Start from `main` or the annotated `milestone/phase4a` tag. Phase 3A.1 through 4A.1 passed offline acceptance. The `milestone/phase2a` tag preserves the earlier public baseline. `master` retains the upstream reference. Keep the [pinned gitlinks](phase0/submodules.lock).

The private publication handoff is under `.local/closeout/phase4a/`. It indexes the accepted firmware, Desktop Recovery media, SHA-256 sums, build logs and test screenshots. Build records retain the original source IDs. The published commits group those changes by feature. Rebuilding may change the image bytes because the firmware includes a Git description. The simulated Recovery GPT disk is for QEMU. For physical deployment identify the actual eMMC and use the matching ESP and live partition images.

## Board handoff after HIL.2

The board was left powered in Setup Main with the old unreliable TF removed and production NVMe attached. Verify live state before sending input. The SoC lacks its heatsink. Keep board work light and check temperatures in Linux. Use UART first and PicoKVM over an independently powered hub for HDMI and HID. Use wired Ethernet for management when Linux services are available. Avoid direct USB backfeed during cold starts.

HIL.1 verified MaskROM, RAM loader and eMMC readback. Recovery writes via MaskROM and a separate rescue TF still need validation. In HIL.2 the accepted Phase 4A image booted twice from eMMC without TF. The build string `milestone/phase2a-28-g509f2582` reflects the original offline build before publication. Do not reflash based on that string. The private HIL.2 directory `.local/artifacts/hil/phase2-emmc-boot/` contains RESULTS.md, raw backups, readback, serial traces and screenshots. Do not replay the destructive deployment scripts.

- DEL and F12 worked over UART. Tools and F12 launched Shell. HID navigation worked initially but failed after reset despite USB configured state. Logical USB disconnect/reconnect on the KVM restored direct keyboard reports. Recheck web keyboard separately. Avoid reconnecting while KVM storage is in use.
- Mainline FDT was verified via the configuration array and Linux compatible strings. Debian 13.5 ran kernel 7.3.4+deb13-arm64 from NVMe through Shell with its own initramfs and no external DTB. The one-shot test used acpi=off, ro, rootflags=noload and init=/bin/bash. SSH and Docker were not started. Check current filesystem mapping before any repeat. Never assume FS0.
- The NVMe has no ESP. Obtain separate approval for any production boot file or partition change. No persistent Debian boot route was installed.
- Check SMBIOS four-core reporting against eight Linux CPUs, invalid RTC time, and eMMC hardware boot partitions appearing in the picker. Preserve CPU defaults.

## After review and new authorization

1. Check HID across resets with UART fallback. Test unmodified ARM64 USB ISO and automatic FDT selection without kernel overrides. Use only a scratch installation target. See [Phase 1B](phase1a/PHASE1B.md).
2. Verify GMAC1, DHCP, iPXE and iVentoy using the [network matrix](phase3a/IPXE.md). Test CPU, RTC and Logo separately.
3. Follow the [deployment plan](recovery/docs/DEPLOY.md) only after approval. The eMMC GPT already reserves the Desktop ESP and live partitions. Preserve firmware, variables and resources. Verify F11, Tools and F12, independent cold boot without NVMe, OverlayFS, UART, HDMI, public-key SSH, XFCE and GParted.
4. Validate the replacement TF as an independent recovery medium when available.

No further power cycles, physical interventions or writes without authorization. Firmware updates, Watchdog, Runtime MMC and Secure Boot remain parked.

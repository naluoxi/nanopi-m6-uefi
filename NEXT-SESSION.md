# Next session handoff

Start from `main` or the annotated `milestone/phase4a` tag. Phase 3A.1 through 4A.1 passed offline acceptance. The `milestone/phase2a` tag preserves the earlier public baseline. `master` retains the upstream reference. Keep the [pinned gitlinks](phase0/submodules.lock).

The private publication handoff is under `.local/closeout/phase4a/`. It indexes the accepted firmware, Desktop Recovery media, SHA-256 sums, build logs and test screenshots. Build records retain the original source IDs. The published commits group those changes by feature. Rebuilding may change the image bytes because the firmware includes a Git description. The simulated Recovery GPT disk is for QEMU. For physical deployment identify the actual eMMC and use the matching ESP and live partition images.

## Board acceptance order

This queue is for the next authorized physical session. Preserve the active TF and production NVMe. Obtain separate authorization before board writes, reboot, shutdown, power cycling or media changes.

1. Connect UART and PicoKVM. Confirm early serial capture, HDMI and keyboard input. With independently identified spare TF media, prove a known-good cold boot and the rollback path before any new board test.
2. Boot the newer EDK2 from the spare TF. Record the exact image SHA-256, cold-boot UART log, displayed firmware version and Linux device-tree model. Verify the embedded Mainline FDT handoff.
3. Exercise DEL, F11 and F12, BIOS Setup and the Shell. Before Recovery is staged, check that F11 returns to normal boot when media is absent. Check firmware-stage variable persistence separately from the known MMC runtime limit.
4. Boot an unmodified official ARM64 ISO from USB. Keep production NVMe isolated and use a scratch target for any installation. Follow the [Phase 1B test plan](phase1a/PHASE1B.md).
5. Confirm GMAC1 link and DHCP, then verify iPXE automatic discovery from the local iVentoy deployment. Capture the resolved boot target and successful chainload. Use the [network test matrix](phase3a/IPXE.md) to distinguish native PXE, iPXE and server behavior.
6. Verify CPU settings and readback, RTC, Logo Manager and logo fallback. Record firmware clock settings separately from Linux CPUFreq.
7. Stage **Desktop Recovery** on the independently verified 32 GB eMMC according to the [deployment plan](recovery/docs/DEPLOY.md). Verify each written extent and retain the spare TF rollback.
8. With production NVMe physically disconnected, cold boot the eMMC and verify F11, Tools and F12. Confirm that Linux mounts the Recovery PARTUUID read-only, uses a RAM OverlayFS and keeps BootOrder.
9. Test the Recovery HDMI console, UART, public-key SSH, XFCE and GParted. Exercise disk writes only on the identified scratch target.

Record hardware results separately from the [offline acceptance](STATUS.md). The next session remains focused on board validation. Firmware updates, Watchdog, Runtime MMC and Secure Boot stay parked.

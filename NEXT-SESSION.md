# Next session handoff

The Phase 2A public baseline remains in `main` and `milestone/phase2a`. `master` retains the upstream reference. Phase 3A through iPXE/DHCP/PXE has passed offline acceptance. Phase 4A lives in the local `feature/system-recovery` branch, based on Phase 3A.3 commit `34133947`. Keep the [pinned gitlinks](phase0/submodules.lock) and read the [current status](STATUS.md) before building or deploying.

Phase 4A artifacts are under `.local/artifacts/phase4a/recovery/`. The [Recovery design](recovery/docs/DESIGN.md) describes the build and startup paths. The [validation report](recovery/docs/VALIDATION.md) records the firmware commit, Recovery profiles, checksums and runnable harnesses. Phase 4A.1 adds the [Recovery build entry point](recovery/docs/BUILD.md) and [cold build evidence](recovery/docs/ACCEPTANCE-4A1.md) under `.local/artifacts/phase4a.1/recovery/`. The simulated GPT disk exists solely for QEMU. The actual eMMC must be provisioned using its independently verified identity and geometry.

## Physical acceptance queue

1. Preserve the working TF and NVMe. Wait for known-good spare TF, reader, UART/HDMI or equivalent capture, eMMC and an independent test target. Obtain authorization before board writes, reboot, shutdown or media changes.
2. Prove a cold boot from known-good spare TF. Follow [Phase 1B](phase1a/PHASE1B.md) to verify the Mainline FDT and the unmodified official installer on a scratch target. Run Phase 2B for physical keyboard, HDMI, UART, hotkeys, Shell and variable durability.
3. Use the [eMMC deployment plan](recovery/docs/DEPLOY.md) to validate independent Recovery, first with the production NVMe physically disconnected. Confirm the eMMC PARTUUID, board FDT, all three firmware routes, public-key SSH, read-only media and fallback behavior.
4. Keep firmware updating, Watchdog, Runtime MMC and production media hiding out of that first Recovery deployment. Firmware and Recovery update paths can then be tested independently.

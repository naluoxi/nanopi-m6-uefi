# Next session handoff

Use `main` or the annotated `milestone/phase2a` tag for the accepted source baseline. It derives from edk2-rk3588 v1.1. `master` is the upstream reference. Keep the pinned [recursive gitlinks](phase0/submodules.lock) and distinguish newly built images from the archived acceptance build.

The accepted image is `nanopi-m6-v1-phase2a.1-release.img`, 6,915,584 bytes, SHA-256 `8a501ec1705e02b2ab8516225d1de8569cb8d211c6a8fc74cb681052229fa368`. It stays in the private artifact archive together with its build log and QEMU/HVF evidence. The public source tree preserves the built firmware sources and dependency selections. Public commits have different identifiers from the original offline builds, and the build embeds its Git description.

## Physical acceptance queue

1. Wait for known-good spare TF cards and reader, UART or equivalent console capture, and an isolated test NVMe. Preserve the working TF, production NVMe and existing startup chain.
2. Phase 1B uses the [original ISO and recovery plan](phase1a/PHASE1B.md). Confirm the Mainline FDT handoff, installer device visibility, a standard install on the isolated NVMe, independent boot with USB removed, and boot after a distribution kernel update.
3. Phase 2B checks DEL, F12, ESC, OsIndications, video, UART, physical USB HID and the Shell on NanoPi M6 V1. Measure variables during pre-boot, after a warm reset and after a cold start. Leave the current system out of the experiment.
4. Collect UART, HDMI, current FDT and boot-path evidence by stage. Separate a firmware-enumeration issue from a kernel/installer driver issue and a variable-store durability issue.

## Phase 3A recommendation

Keep it paused until explicitly authorized. Start with narrowly scoped CPU controls and RTC readback using existing firmware interfaces. Make platform validation, failure handling and rollback observable first. Keep Logo import and iPXE separate. Obtain Phase 1B and Phase 2B evidence before claiming native board or installer compatibility.

See the [Phase 2A.1 report](phase2a/POLISH.md), [development matrix](STATUS.md) and [private archive convention](phase0/ARCHIVE.md).

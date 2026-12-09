# Phase 2A build and simulation

## Build server

Use an isolated Debian build container. From the project checkout in the container, with the recursive gitlinks in [submodules.lock](../phase0/submodules.lock) materialized:

```sh
export LC_ALL=C TZ=UTC
unset MAKEFLAGS MFLAGS
/usr/bin/time -v ./build.sh --device nanopi-m6 --release RELEASE
```

The RELEASE image is `RK3588_NOR_FLASH.img`; preserve it and the `workspace/Build/NanoPi-M6/RELEASE_GCC/FV` products before building applications for simulation. The Phase 2A release evidence records source commit, recursive versions, package versions, timing, full build log, firmware volume inventory and component hashes. The two simulation applications use the board DSC. The fixture is only enabled through the test build define:

```sh
bash phase2a/tools/build-apps.sh .local/artifacts/phase2a/apps
```

Transfer the EFI binaries, application logs and hashes into an ignored local directory. The accepted simulation combined production app sources from the release commit and the virt fixture from `714bd08c`. The latter change only handles the next-boot fixture case.

## Mac with Apple Silicon

The existing Mac tools were QEMU 11.1.3 (HVF available), Colima 0.10.3 and Lima 2.3.0. The existing OpsCairn/VZ instances were inspected and left alone. The tests use the Homebrew QEMU AArch64 EDK2 pflash and a private writable variable disk on `virt,accel=hvf`, 1 vCPU and 512 MiB. No Linux guest, Mac compilation VM, network interface or PVE AArch64 software emulation is needed.

The harness uses QMP for USB HID and PNG captures, UART socket input for terminal testing, and a virtual FAT directory for the application and fixture. The fixture starts via standard `EFI/BOOT/BOOTAA64.EFI`. Each suite needs a fresh output directory and owns a separate variable disk. The graphics suite retains that disk across its two QEMU processes. All suites stop their process on success or failure. Private sockets use a temporary directory under /tmp to stay within the macOS socket path limit, and are removed on exit. Keep fixtures, disks, logs and screenshots under `.local/`.

```sh
export PYTHONDONTWRITEBYTECODE=1
root=.local/artifacts/phase2a/qemu
apps=$root/apps
uv run --with pyte==0.8.2 python phase2a/tools/test_qemu_setup.py --apps "$apps" --out "$root/recheck-graphics"
uv run --with pyte==0.8.2 python phase2a/tools/test_boot_entries.py --apps "$apps" --out "$root/recheck-entries"
uv run --with pyte==0.8.2 python phase2a/tools/test_uart_setup.py --apps "$apps" --out "$root/recheck-uart"
```

Set `--qemu` and `--firmware` for alternate QEMU or EDK2 paths. Screen capture uses macOS `sips`. For a short capture use `qemu_setup.py` with the same arguments. Command, action sequence, UART bytes, screenshots and results are saved per run. Use production firmware only for offline parsing until dedicated hardware media and explicit authorization are available.

## Hardware acceptance handoff

Once separately authorized, use a known-good spare TF with a verified loader and firmware image. Keep the current card and production NVMe available for recovery. Follow the isolation and recovery procedure in the [Phase 1B plan](../phase1a/PHASE1B.md), comparing Phase 1A and 2A media. Record firmware SHA-256 and UART/HDMI from power-on. Check DEL, F12, ESC, Enter and timeout with USB HID and UART, including a variable store with the previous key mappings. Inspect Setup from standard OsIndications when the backing variable supports the request. Use Shell or an EFI probe to record FDT and physical USB/NVMe enumeration. Boot an unmodified ARM64 ISO through F12, then run the distinct installation test on a separate writable NVMe. Observe raw and rebooted BootOrder/BootNext from both firmware and OS to distinguish firmware-stage writes, BDS refresh and OS-runtime persistence.

If the test fails, save the last UART/video evidence, remove test media and restore the known-good card and original NVMe configuration. Do not attempt to repair the production ESP as part of an offline or initial UI test.

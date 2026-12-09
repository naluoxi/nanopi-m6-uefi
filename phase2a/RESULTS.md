# Phase 2A offline acceptance

The M6 V1 RELEASE image was built in an isolated Debian build container from `3f73fb2ed104e2b479d35311689103efb556a62c` in 4 min 48.77 s. The development branch is `phase2a/setup-tui`, descended from Phase 1A `18f39b88`. Subsequent commits change test fixtures, automation and documentation only. The pinned dependencies were retained. No changes were pushed.

## Firmware evidence

Paths below are relative to `.local/artifacts/phase2a/`.

| Evidence | Result |
| --- | --- |
| `firmware/nanopi-m6-v1-phase2a-release.img` | 6,915,584 bytes, SHA-256 `31f57192dd25db2fd62434e3a37836144034516a3e6d525d54f78dfe9895a37a` |
| `firmware/build.log`, `commit.txt`, `packages.tsv`, `submodules.txt` | Clean full AARCH64 RELEASE, BaseTools 303 tests passed, GCC AArch64 Debian package 14.2.0, Python 3.13.5, DTC 1.7.2. The first attempt and compile fixes are retained separately. |
| `firmware/BL33_AP_UEFI.Fv.map` | 5,242,880 bytes fixed, 1,553,952 used and 3,688,928 free. Usage increased 24,944 bytes from Phase 1A. |
| `firmware/FVMAIN.Fv`, `fvmain-volinfo.txt`, `setup-apps.txt` | Generated uncompressed FVMAIN is 9,205,760 bytes, up 147,584. Its generated alignment padding leaves 8 reported free bytes; fixed media capacity is governed by the compressed outer BL33. Production Setup and Picker are present, test fixture absent. Both embedded PE binaries are byte-identical to the binaries executed in QEMU. |
| `firmware/layout.json`, `phase1a-comparison.txt` | GPT and IDB region byte-identical to Phase 1A. FIT remains at 0x100000, all component offsets and lengths are unchanged. Variable Store remains 0x7c0000 with span 0x30000, beyond the short image. Payload hash checks passed; recompiling TF-A at the same pinned version changed only its embedded build clock in the first BL31 segment. |
| `firmware/dtb/` | Both extracted OS DTBs match Phase 1A byte for byte. DTC decompilation, board nodes and the Phase 1A host checks for GUID selection, RAW FDT bounds, ACPI reclaim pool and UEFI table installation passed. The earlier schema result applies to the identical Mainline DTB; a fresh schema run was not required for this branch. |
| `firmware/FIRMWARE.sha256` and `acceptance.sha256` | Image, firmware payload and curated acceptance evidence digests. |

The exact command and simulation instructions are in [TESTING.md](TESTING.md). This phase establishes a successful full build and component regression. Full image byte-for-byte reproducibility was not tested.

## Executed interaction tests

| Suite | Assertions and evidence |
| --- | --- |
| `qemu/graphics-verified-final/` | Native Mac QEMU/HVF, real EFI application, USB HID. Tabs, focus, 80×25, 80×50, help, discard, save, staged timeout/FDT, BootOrder priority, BootNext, direct F12 launch, unchanged same-session BootOrder and scoped defaults. Screenshot captures and UART logs are under `cold-boot/` and `persisted-boot/`. |
| `qemu/entries-acceptance/` | Browse virtual FAT for an EFI executable, create Boot####, display its device path, rename, toggle active, delete, and restore original order. Screenshots capture the actual browser, device path and dialogs. |
| `qemu/uart-acceptance/` | Serial-only console, ANSI right/down/left, CR and standalone ESC. Advanced table edit reaches the staged state and discard returns it to the last saved value. `uart/terminal-screen.txt` and raw serial log are saved. |
| `qemu/apps-final/` | SHA-256 manifest for the production applications and virt fixture. QEMU was stopped after the suites. |

In graphics testing, the saved state was Timeout 7, Vendor FDT, BootNext 0003 and order `0001,0000,0002,0004,0003`. Direct launch of the test EFI target kept all four values. A new QEMU process reused the variable disk, booted BootNext and consumed it. Timeout 7, Vendor FDT and the relative order of user entries 0004 and 0003 survived. Generic virt BDS rearranged its own managed entries: `0001,0004,0003,0000,0002`. F9 followed by F10 restored Timeout 5, Mainline and FDT-only while preserving the then-current order. The fixture routes F12 to the production picker application. It does not exercise the board's own BDS key registration.

## Hardware boundary and next phase

Read-only SSH on 2026-12-09 at 20:53 CST showed the existing system online since December 7 at 19:12, kernel `7.3.4+deb13-arm64`, root on `/dev/nvme0n1p1`, and BootCurrent 0003. `device-readonly.txt` contains the evidence. No firmware was flashed and no hardware reboot, startup change or EFI write was performed.

Actual M6 DEL/F12/ESC/OsIndications, GOP/HDMI, UART and keyboard timing, Shell from FV, MMC/NVMe/USB enumeration, vendor/mainline OS handoff and installer behavior require board verification. Generic virt pflash does not cover TF/eMMC runtime persistence or the board's variable-store failure paths. Keep Phase 1B and Phase 2B gated by spare recovery media. For Phase 3A, first bind CPU and RTC work to existing platform interfaces and readback, then add isolated Logo or iPXE features with their own evidence. No Phase 3A work is in this delivery.

The newer [Phase 2A.1 acceptance](POLISH.md) adds the refined text UI, a hotplug test and interactive validation of the packaged Shell. This page remains the original Phase 2A build record.

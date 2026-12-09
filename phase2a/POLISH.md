# Phase 2A.1 Polish & Acceptance

This milestone preserves the classic BIOS text UI and pauses at offline acceptance. See the original [Phase 2A scope](RESULTS.md) and [M6 hardware test handoff](TESTING.md).

## Interface changes

- Setup now centers the title and spaces the six tabs. The blue/gray text palette and firmware glyphs remain. A text border separates fields and context help. Narrow consoles stack help below the fields. The bottom two lines show navigation and actions. Only pending edits have a persistent marker.
- Main separates label and value columns. Clipped values end with an ellipsis and Enter opens a complete value. F7 toggles between the original text mode and the largest shared console mode. Exit restores the original mode.
- F12 puts device descriptions, recognizable transport, volume labels and available capacity in the list. Capacity can describe a partition or file system when that is the handle the firmware resolves. F1 shows complete device path and Boot#### when present. F5 reconnects and enumerates again, discarding stale fallback candidates without committing BootOrder. Session-discovered entries are separate from persistent Boot####. Exact duplicate paths are suppressed.
- The file browser sorts directories before files, alphabetically within each group. It shows the selected device and directory, omits a parent at the root and supports Page Up/Down, Home/End and a position count. F1 shows the complete selected name, F2 the complete current location. Confirmation describes the selected executable and can scroll; cancel or EFI program return leaves the browser available. The boot option and file protocols still use the original filename. Display follows the existing ASCII-safe terminal policy, so glyphs outside that repertoire appear as question marks.

## Text geometry and display

The pinned `edk2/MdeModulePkg/Universal/Console/GraphicsConsoleDxe/GraphicsConsole.c` derives possible text columns and rows from GOP width, height and the font cell dimensions. The driver centers each text grid with DeltaX/DeltaY offsets. The RK3588 DSC leaves video width/height at zero so the existing driver chooses the video mode. The logical text console only exposes modes shared by its attached outputs through ConSplitterDxe. F7 selects an advertised text mode without changing the GOP resolution or requiring pixel drawing.

On QEMU's 1280×1024 framebuffer the 80×25 grid consumes 640×475 pixels. Switching to 80×50 makes it 640×950 and reduces the margins above and below the UI from about 275 to 37 pixels. Horizontal margins remain because the simulated HDMI/serial console pair still offers 80 columns. Physical M6 output modes, margins and serial behavior await board acceptance.

## Shell method

The locked Rockchip FDF already packages `ShellPkg/Application/Shell/Shell.inf` under FFS GUID `7c04a583-9e3e-4f1c-ad65-e05268d0b4d1`. The shared DSC links the standard Level 1–3, Driver, Debug and Install command libraries. The project reuses this Shell without modifying ShellPkg. The first offline Shell launch exposed a testable integration regression. A proposed board-wide BaseSortLib override redirected Shell device-path sorting to a stub that asserts. The final DSC uses the existing UefiSortLib mapping for both Setup and Shell.

The harness extracts original production Setup, Picker and Shell FFS files by GUID from the uncompressed FVMAIN, repackages only those three files in an isolated test FV, and checks every FFS and executable against the production volume. The EFI fixture mounts this FV in generic QEMU and launches Setup and Picker by firmware-file path. Each application resolves Shell in its own FV before searching other volumes. This avoids accidentally exercising the copy in generic QEMU firmware. The automated suite verifies that Shell returns to its caller using normal UEFI Boot Manager services. This covers the application's firmware-volume launch mechanism; the RK3588S boot chain, physical consoles, native hotkey timing and full board-FV dispatch still require a board test.

## Evidence and reproduction

The evidence root is `.local/artifacts/phase2a/polish/`. Its `firmware` directory contains the new image, source version, package versions, build log, volume inventory, DTB regression and SHA-256 manifest. The `hvf` directory contains the QEMU command lines, variable disk, QMP input sequences, real screenshots, UART streams and per-suite reports.

Build the full `nanopi-m6` RELEASE in an isolated Debian build container with [the documented command](TESTING.md). To reproduce the Shell test, extract the three applications, build the fixture and create the test FV with pinned GenFv:

```sh
python3 phase2a/tools/extract-apps.py FVMAIN.Fv acceptance/extracted
bash phase2a/tools/make-acceptance-volume.sh edk2/BaseTools/Source/C/bin/GenFv \
  acceptance/extracted acceptance/virt/Acceptance.fv
python3 phase2a/tools/extract-apps.py acceptance/virt/Acceptance.fv acceptance/virt/recheck \
  --acceptance-volume
bash phase2a/tools/build-apps.sh acceptance/fixture
```

Put `Acceptance.fv`, `SetupFixture.efi` and the two production Setup/Picker EFI files in the directory passed to the scripts as `--apps`. Use a fresh ignored `--out` directory for each run. Run `test_polish.py`, `test_shell.py` once with graphical USB HID and once with `--serial-only`, and `test_qemu_setup.py`, `test_boot_entries.py` and `test_uart_setup.py` through the Mac QEMU/HVF tooling in [TESTING.md](TESTING.md).

## Screenshot evidence

The QEMU screenshots and terminal captures are in the private archive. The local index lists all six menus, mode and help screens, the F12 hotplug sequence, EFI file browser, dialogs, Shell command output and both return paths. The public reproducibility instructions above generate equivalent UI evidence from a local build.

## Acceptance result

| Check | Result |
| --- | --- |
| RELEASE | Original local build `81257741`, isolated Debian build container, 2 min 57.06 s. `nanopi-m6-v1-phase2a.1-release.img` is 6,915,584 bytes with SHA-256 `8a501ec1705e02b2ab8516225d1de8569cb8d211c6a8fc74cb681052229fa368`. |
| Fixed firmware capacity | BL33 5,242,880 bytes, 1,557,776 used, 3,685,104 free. Compared with Phase 2A, used space increased 3,824 bytes. GPT, IDB, FIT component sizes/offsets and variable-store bounds remain unchanged. The BL31 difference against earlier images is the build timestamp. |
| DT and build regression | BaseTools 303 passed. Both embedded OS DTB payloads are byte-identical to Phase 1A. DTC, DT schema, board-node checks and host FDT selection/publication tests passed. |
| Firmware Shell identity | 1,105,920-byte AArch64 PE from the final image, SHA-256 `70896f8c90d0409e9c8881b673be862eb4a05a5409bc9843293073baea55c09d`, identical to the original Phase 2A image's Shell. The test FV preserves all three FFS files and executable payloads exactly. |
| Shell interaction | Both Tools and F12 reached UEFI Interactive Shell v2.2 and its `Shell>` prompt. `ver`, `help`, `map -r`, `fs0:`, `ls`, `bcfg boot dump` and `exit` passed through USB HID on both paths and through serial-only Tools. Both menus reopened after exit and the graphics suite verified the boot settings were unchanged. |
| UI and boot regression | Six suites passed. Tests cover resize, real USB hot-add and removal with F5 rescan, boot detail, FAT browser ordering and paging, the actual EFI file launch/return, saved/discard/defaults, boot-entry lifecycle, 80×25 and 80×50, BootNext consumption and reboot persistence. |
| Board | This milestone used only offline and virtual environments. It performed no NanoPi SSH operation, flash, startup-chain edit or reboot. QEMU processes were stopped after their tests. Phase 3A awaits approval. |

The private acceptance manifest covers 156 evidence files.

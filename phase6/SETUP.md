# NanoPi Setup and Boot Picker

Phase 6.7 adds [single-page mixed boot priorities](BOOT-PRIORITIES.md) and clears the inherited EFI application watchdog on entry to Setup and F12.

The two AArch64 EFI applications share a renderer and the existing Setup settings model. The design follows classic PC setup conventions. No vendor artwork, binary UI library or external font is required.

## 6.1 Display

Display.c caches the printable ASCII subset of the firmware HII bitmap font. The active GOP mode supplies the pixel dimensions. The renderer composites changes in memory, compares logical cells with the previous frame and transfers their bounding rectangle with one GOP BLT per changed frame. Empty frames require no BLT. Menus do not clear the hardware screen between keystrokes. A returned EFI program or logo preview invalidates the previous frame. F7 cycles font scale without changing the HDMI mode. On a text-only console F7 continues to select text modes.

The serial mirror writes changed rows to active UART terminals. A smaller terminal clips the mirrored grid to its own dimensions. Without GOP or a compatible default font, Setup lays out the screen against Simple Text Output directly. Hardware cursor visibility, text attributes and text mode are restored on exit.

## 6.2 Interaction

Console.c supplies modal choices, review prompts, messages and editors. Selection starts on the pending value where present. Escape restores the saved background. Long messages can be paged. Destructive actions default to No. Standard boot selections run immediately. Selecting a file for execution still prompts, and a failed EFI return displays the error.

## 6.3 Pages

- Main groups identity, processor, memory, clock and storage. Enter on a static value reveals its full text.
- Advanced separates the device tree from peripheral choices and provides a hardware snapshot using the existing SCMI and regulator interfaces. A setpoint is not a sensor measurement.
- Security reports SecureBoot, SetupMode, the presence and sizes of PK, KEK, db and dbx, and the pending runtime boot policy. No key management is enabled.
- Boot stages priorities, compatibility and timeout. F1 expands the current help. F5/F6 or minus/plus adjust supported fields.
- Tools opens the file system picker directly and retains Shell, logo, iPXE and Recovery.
- Save & Exit includes save or discard with reset, a review of pending settings and one-time launch targets. Immediate edits to individual Boot#### records retain their own confirmation.

## 6.4 Boot inventory

F3 in Boot Manager reveals disconnected GPT entries and firmware-internal records. Filtering never deletes an entry. A present partition does not guarantee that every saved loader still exists. F12 uses the existing live candidate scan. It does not apply the management filter to the boot policy.

Short HD paths resolve against a present partition signature. The longest matching whole-device Block I/O path supplies disk capacity. The pinned NvmExpressDxe exposes namespace data via Identify. The model comes from the ComponentName2 child name when the driver reports the expected layout. Unknown layouts retain a generic disk label.

Phase 6.7 supersedes the 6.4 drive submenus. Enter on any Boot Option selects an online loader or a class. Network method order and the standard BootOrder editor remain available.

## 6.5 Acceptance

RELEASE c1c5c05d on the isolated Linux builder, 6,915,584 bytes.
SHA-256 `4e78b7f1012dc555728acb42557aed47cc4d53323d23531f3845d70b0fd5be60`.
Use the [network build](../phase3a/IPXE.md) inputs and the [Setup harness](../phase2a/) fixture, including the extracted FV applications, Shell and Acceptance.fv.

```sh
./build.sh --device nanopi-m6 --release RELEASE --edk2-flags "-D M6_IPXE_EFI=$IPXE_EFI"
python3 phase0/tools/inspect-image.py RK3588_NOR_FLASH.img
# On the Apple Silicon host, APPS points to the prepared test bundle.
for suite in gop qemu_setup shell uart_setup boot_entries polish; do
  uv run --with pyte==0.8.2 python "phase2a/tools/test_$suite.py" \
    --apps "$APPS" --out "$OUT/$suite" || exit 1
done
```

- Build checks passed for BaseTools (303), image layout, FDT, platform fixups and logo storage. The BL33 FV had 0x35df70 bytes free.
- QEMU/HVF passed all six suites. Tests include pixel equality after cancelling the option dialog, accepting an unchanged choice, execution and return of a fixture target, File Browser navigation, USB insertion/removal by rescan, BootOrder, BootNext, variable disk reboot, Shell and serial-only input. The test fixture supplies a generic AArch64 platform.
- Board checks used HDMI capture and USB HID with the CNC enclosure fitted. The final image was installed from Recovery by replacing the FIT header and BL33 only. Direct readback matched. Within the sampled first 18 MiB and last MiB, bytes outside the patch were unchanged. F11 was used on the preceding iteration to enter Recovery. DEL, F7, all six pages, grouped priorities, F3, F9 staging, F10 review and discard, Shell ver/exit, Reset and F12 direct Debian boot were exercised on the final image. No physical serial test or network OS install was run in this pass.
- Real hardware exposed multiple SNP handles for a single controller. The status dialog now lists each distinct protocol pointer once. BootNext also filters disconnected partitions. F3 restores the extended list. The Setup build field retains git describe, while the footer shows the revision.
- Local evidence in `.local/artifacts/hil/phase6/` includes the final HDMI album, test captures, logs and readback. The visual review checks screen contents. No panel-level latency or flicker measurement is claimed.

## 6.6 Section headings and one-time network boot

The headings on Main, Boot and Save & Exit use blue text and a rule with additional space on taller screens. Only navigation entries have a chevron. Saved BootOrder, BootNext and Network Boot Priorities retain the individual EFI options.

F12 and Boot Override share a temporary view. The adapter identity is the binary device path through the MAC node. A single Ethernet adapter gets one Network Boot row. The method dialog shows the MAC once and includes the enabled native methods in priority order. The firmware-volume iPXE client joins the group when enabled and there is one unambiguous adapter. With multiple adapters it remains separate because it controls interface selection. An explicit method runs its original load option. Auto tries the group's options in order and stops on success, cancellation or security violation. Cancel leaves the setup policy intact.

RELEASE `a63b9515`, 6,915,584 bytes, SHA-256
`f8a09779c5e8cf86f841d180886f1dbf4af78b695bff5126ddd991d44d3143e4`.
The CT build passed BaseTools and image, FDT, platform and logo checks. Local evidence is under `.local/artifacts/hil/phase6/r8/`. The six original HVF suites passed. For the seventh suite rebuild the fixture from the current test source and run `test_network_groups.py` as above with a fresh output directory. It seeds two synthetic adapters and checks grouping, order, address, cancellation and variable state. It does not initiate network transfers.

PicoKVM hardware checks covered DEL, grouped pages, both one-time network menus on the built-in Ethernet adapter, reset and direct Debian launch. iPXE stayed disabled per saved policy. No full network installation was repeated. The eMMC FIT header and BL33 were independently read back. The Recovery root update is documented in [Recovery build notes](../recovery/docs/BUILD.md).

## 6.8 Compact dialogs

Selectors show the title and choices with one blank row above the list. The network method picker identifies the adapter by MAC in the title. Item Help explains when settings apply. Text editors retain Enter and Esc without a repeated footer. Confirmation prompts, errors and file paths remain visible.

The CT 101 RELEASE from `57efb986` was written from Recovery and verified by direct readback. Board HDMI and HID checks covered the current Boot Option, CPU profile and cap, USB, eMMC, HDMI, network configuration, timeout editor and network override. These checks closed dialogs without saving changes. Run `phase2a/tools/test_compact_dialogs.py` with the same HVF fixture arguments as test_gop.py to verify title spacing and dismissal on the console mirror.

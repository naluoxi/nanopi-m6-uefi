# Phase 3A.1 platform settings

## Platform audit and behavior

| Setup control | Source and effect | Boundary |
| --- | --- | --- |
| Advanced → CPU Configuration | The pinned RK3588 DXE clock code uses SCMI clock IDs 0, 2 and 3 and the existing CPUL/CPUB OPP tables. The M6 extension exposes a boot-service protocol with measured rate, eligible OPPs, apply status and available RK860x rail setpoints. | Four Cortex-A55 cores and two pairs of Cortex-A76 cores on the M6 target. No temperature provider or readable little-cluster rail interface is exposed to Setup. The QEMU environment advertises no RK3588S CPU provider. |
| Default, Power Saving, Performance and independent caps | Persist one board-scoped M6CpuPolicy variable. Default defers to the original upstream policy. Power Saving selects the lowest eligible OPP and Performance the highest eligible OPP. Individual selections support exact OPPs, giving a Custom profile when settings differ. | At the next restart, the cap logic runs after the existing SCMI clock policy. Entries above the measured baseline or outside the upstream tables are rejected. Selected clusters keep the existing rail configuration. This is a clock cap in firmware, with no promise of comparable power savings to OS DVFS. |
| Main → System Date and System Time | Store civil date/time edits in the current Setup transaction. Save merges untouched fields with a fresh GetTime, calls SetTime, then reads back within two seconds. A BIOS default restore leaves the running RTC and EFI keys intact. | Gregorian date validation, 2000–2099, and 24-hour time. If both fields are needed to recover an invalid clock, one partial edit will be rejected on save. An unverifiable successful SetTime is reported as uncertain because an RTC write is not a transactional EFI variable. |
| RTC status and source | NanoPi M6 board configuration selects Rtc8563PlatformDxe and the PCF8563-family library on I2C6 address 0x51. FriendlyElec's V1 schematic sheet 26 marks HYM8563TS at U3835 and an RTC_BAT1 backup circuit. The pinned Mainline and BSP trees use the same RTC address. | The circuit drawing does not establish that a battery is fitted or has retention. On this board, an oscillator-invalid flag is reported to Setup instead of silently writing the build timestamp. Read errors and invalid time are shown separately. QEMU uses its own EFI time service. |
| Advanced → USB Configuration | Change dr_mode on the embedded OS FDT DWC3 controller at FC000000. Mainline uses a direct node, Vendor uses the wrapper's child. Tree default preserves Mainline Host or Vendor OTG. Explicit Host and OTG are available. | An archived Linux test used OTG for a gadget connection. This choice leaves UEFI USB, ACPI, VBUS wiring, PHYs, connector negotiation and Linux gadget configuration alone. Fixed peripheral role and electrical behavior need board validation. |
| Advanced → Onboard Devices | GPU and NPU can follow the embedded tree or have their consumer status set to disabled. The Mainline tree has three NPU cores and Vendor has a single aggregate node. | No GPU/NPU rail, clock, thermal or IOMMU edits. The OS may probe these devices when the tree's default enables them and a driver is present. |
| Advanced → PCIe Configuration | Read-only board-wiring page. The M6 DSC fixes the two Combo PHY routes, and the PCB provides M-key NVMe and E-key PCIe. | No link speed, bifurcation or mux switches are exposed on this board. |
| Advanced → compatibility and OS tables | The Phase 1A Mainline/Vendor selection and FDT/ACPI selection still use the upstream variables. | This phase adds no new ACPI control or storage changes. |

The pinned firmware tables list 408–1800 MHz for Cortex-A55 and 408–2400 MHz for Cortex-A76. Setup derives the narrower runtime list from SCMI readback and the table, never from a user-entered voltage or an assumed chip speed. Linux CPUFreq uses the kernel and its existing OPP/supply topology. There is no OS CPU cap and no dynamic CPU OPP edit.

Source anchors are [RK3588 CPU OPP and SCMI code](../edk2-rockchip/Silicon/Rockchip/RK3588/Drivers/RK3588Dxe/CpuPerformance.c), [M6 platform DSC](../edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/NanoPi-M6.dsc), [HYM8563-compatible time library](../edk2-rockchip/Silicon/Rockchip/Library/Pcf8563RealTimeClockLib/Pcf8563RealTimeClockLib.c), and [board FDT policy](../edk2-rockchip/Silicon/Rockchip/RK3588/Drivers/FdtPlatformDxe/M6DevicePolicy.c).

## Persistence and failure handling

UEFI Setup tracks new policies alongside BootOrder and the existing FDT settings. Changes are staged, saved with variable readback and checked against the original values for conflicting updates. If a variable write/readback or a clock save fails, previously written variables are restored in reverse order where possible. RTC writes run last. Failed RTC readback can leave the clock in an uncertain state, which Setup reports. F9 stages deletion of the two M6 policy variables, discards pending clock edits and retains the existing boot and security scope. RTC timezone metadata remains owned by the existing UEFI service.

The CPU driver derives a per-cluster clock ceiling from the original live firmware rate. It verifies changes and attempts to restore the original rate if the SCMI write/readback fails. A failed restoration is exposed through the CPU Information page. The caps add no regulator write; upstream voltage programming is skipped on a selected cluster. Pending and observed CPU values are separate. The frequency and rail values shown through the board protocol require native SCMI and I2C hardware.

## Device-tree changes

The existing FdtPlatformDxe path applies the M6 device policy only to a private ACPI-reclaim copy of the selected embedded tree after stock fixups and before installing the standard FDT configuration table. Board identity, compatible string and node path are checked. If any requested change fails, the complete edited copy is discarded and the original FDT continues to boot. ACPI-only and external DT override paths do not consume this policy. The stock RAW files and kernel OPP graph are unchanged.

## Tests and evidence

Build in the existing isolated Debian environment with `LC_ALL=C TZ=UTC ./build.sh --device nanopi-m6 --release RELEASE`. The normal image inspection and Phase 1A FDT tests are unchanged in scope. Run the host test with both final extracted DTBs:

```sh
python3 phase3a/tools/test-platform-host.py mainline-embedded.dtb vendor-embedded.dtb
```

This compiles the production FDT policy against libfdt and tests real DTB inputs. CPU and RTC branches are executed against explicit host substitutes, covering invalid rates, rollback and RTC validation independently of RK3588S hardware. Reuse the [Phase 2A.1 acceptance volume](../phase2a/POLISH.md) and native HVF tooling to run `test_platform_ui.py` and `test_platform_serial.py` along with the Phase 2A suites. The production Setup/Picker/Shell binaries are extracted from the same release volume. Evidence lives in the private `.local/artifacts/phase3a/platform-settings/` tree.

## Pending hardware checks

Use independent test media after Phase 1B/2B authorization. Capture firmware SCMI rates across a reset and regulator readings on each supported cluster. Verify Linux still sees the original cpufreq OPPs. Compare post-handoff Mainline and Vendor nodes and run USB Host/gadget checks by port with the control link independent from USB. Check physical HYM8563 time, oscillator-invalid recovery and retention separately. Phase 3A.2 and 3A.3 are outside this milestone.

## Offline acceptance record

- The clean NanoPi M6 V1 RELEASE was built from `559c12843ed103e5359cc7f4b14903c38c9cd9a2` in 4 min 49.95 s. The archived image is `nanopi-m6-v1-phase3a.1-release.img`, 6,915,584 bytes, SHA-256 `f781da583b56474e14212bd1bdbac5166b872ed8d6b420b73814bd36830a63a9`.
- BaseTools passed 303 tests. Both embedded DTBs exactly match Phase 1A. The CT DT Schema check, node checks, FDT publication host regression and policy host tests passed. The host test covers rejection and preserving the complete original FDT when a later requested edit fails.
- GPT and IDB are byte-identical to Phase 1A and Phase 2A.1. FIT offsets, sizes and Variable Store geometry are unchanged. BL31 differs only in its timestamp. Fixed BL33 capacity is 5,242,880 bytes, with 1,562,736 used and 3,680,144 free.
- Eight Mac HVF suites passed. New tests cover CPU-provider absence, the four platform submenus, RTC leap-day validation and actual EFI SetTime/GetTime, staged and discarded edits, policy persistence and scoped defaults across a simulated restart, 80×25/80×50 and serial-only date editing. Prior tests cover USB hotplug, boot management, file browsing and the two Shell entries, including serial-only Shell. The packaged Shell payload is byte-identical to Phase 2A.1.
- The private `SCREENSHOTS.md` links all new pages, validation and confirmation screens, persisted state and terminal output. The archive also holds the complete CT log, volume map, hashes, test results and the exact executable payloads.

The [Phase 3A.2 supplemental CPU audit](LOGO-MANAGER.md#rk3588s-cpu-topology) relates the fixed CPUL, CPUB01 and CPUB23 hardware names to the observed Linux policies.

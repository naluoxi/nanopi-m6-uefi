# NanoPi M6 UEFI Setup Utility

Phase 2A uses an original text layout with a blue header and footer, gray content, blue focus, and contextual help. Setup and the one-time picker are separate board applications sharing the same console, file and boot libraries. The production platform remains the Phase 1A M6 V1 firmware on the pinned edk2-rk3588 v1.1 baseline.

## Upstream UI audit and decision

| Layer | Pinned EDK2 source | Role in Phase 2A |
| --- | --- | --- |
| HII database and packages | `MdeModulePkg/Universal/HiiDatabaseDxe`, `MdeModulePkg/Library/UefiHiiLib` | Keep the database and package services for existing drivers. VFR is the source language and compiles to IFR describing forms and questions; the database stores those packages and strings. |
| Form interpretation and display | `MdeModulePkg/Universal/SetupBrowserDxe`, `MdeModulePkg/Universal/DisplayEngineDxe` | The browser handles IFR, config routing, form callbacks and question state. The display engine presents browser data. Changing just its renderer still binds the six project pages to the browser's form workflow. |
| Default FrontPage and managers | `MdeModulePkg/Application/UiApp/FrontPage.c`, `MdeModulePkg/Library/BootManagerUiLib`, `MdeModulePkg/Library/DeviceManagerUiLib` | Upstream FrontPage routes to boot/HII forms, including device forms installed by drivers. The M6 substitutes the new app as the boot manager menu. Existing HII providers and services remain available to firmware clients. |
| Standard BDS and boot services | `MdeModulePkg/Universal/BdsDxe`, `MdeModulePkg/Library/UefiBootManagerLib` | Enumerate boot options, load and start EFI applications, manage Boot#### and Key####, and resolve removable media paths. Setup uses these services directly. |
| Console | `MdePkg/Include/Protocol/SimpleTextInEx.h`, `SimpleTextOut.h`, `MdeModulePkg/Universal/Console/ConSplitterDxe` | Logical EFI input and output, shared by available physical consoles. Setup waits for EFI scan codes via Text Input Ex with Simple Text Input fallback. |
| Video and serial | `MdeModulePkg/Universal/Console/GraphicsConsoleDxe`, `MdeModulePkg/Universal/Console/TerminalDxe` | GraphicsConsole renders text over GOP. TerminalDxe maps terminal sequences to scan codes and text output to terminal control sequences over Serial I/O. Setup renders at the text-protocol layer. |

A Display Engine replacement would affect every HII client and inherit form navigation. A direct GOP UI would require a separate rendering path for UART and future network clients. The board-local text application owns the layout, focus and actions. It uses standard variables and boot APIs, existing Shell and file protocols, and preserves the upstream HII configuration services for driver forms.

## Modules and extension points

The source root is `edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/Setup/`.

| Source | Responsibility |
| --- | --- |
| `Setup.c` | Page/row tables, item help, key dispatch, page-local focus and setup actions. Extend a page through a row descriptor and bind the action to a real backend. |
| `Console.c` | Mode-size queries, navigation and scan-code input, text layout, selection, help, confirmation and error dialogs. Layout divides the space according to current columns and rows. |
| `Info.c` | SMBIOS product, revision, core count and memory, firmware version, target SoC/architecture, EFI time service status and published FDT state. Missing information appears as unknown. EFI time service status cannot diagnose an RTC battery. |
| `Settings.c` | Read saved variables, stage edits, apply bounded defaults, check for intervening changes and roll back prior writes on a save failure where possible. A failed rollback can leave partial changes and is reported. |
| `Boot.c` | Inspect Boot#### and device paths, edit order, stage BootNext, add/edit/delete allowed options and perform direct launch through UEFI boot services. Boot categories and device paths protect platform-defined and other ineligible entries. |
| `Files.c` | Enumerate SimpleFileSystem and present whole Block I/O devices, browse directories, choose EFI files, discover available ARM64 removable media paths and start the upstream Shell. |
| `NanoPiSetup.inf`, `NanoPiBootPicker.inf` | Two firmware applications with distinct GUIDs. The production DSC/FDF compiles and embeds both. |
| `Tests/Fixture.inf` | Test-only virt launcher/EFI targets. The production FDF excludes it. |

Future UART and TCP/Web TTY should provide the same EFI console semantics, including geometry, color, cursor movement and normalized scan codes. The UI already runs over serial-only TerminalDxe. A future network adapter must define input ownership, session lifetime and authorization before it can expose the same settings. The UI has no GOP dependency, network listener or browser-specific configuration path.

## Actions, state and persistence

- **Main** reads firmware and hardware data. Storage opens device enumeration. **Advanced** selects Mainline/Vendor FDT and FDT/ACPI/both. **Security** displays the SecureBoot variable read-only. **Boot** contains Boot Order, Add EFI Entry, BootNext, Timeout and Boot Override. **Tools** opens the upstream Shell and EFI file browser. **Exit** saves or reloads settings, optionally exits, stages defaults, or requests an explicit reset.
- Left/right changes tabs. Up/down moves focus. Enter selects. ESC returns or requests confirmation before discarding dirty edits. F1 opens help. F5/F6 adjusts priority or timeout. F9 stages 5 seconds, Mainline and FDT-only. F10 confirms and saves before exiting. F9 preserves Boot####, BootOrder, BootNext and key databases.
- BootOrder, BootNext, Timeout and both device-tree settings are staged. New entry, rename, active flag and deletion are explicitly confirmed immediate operations. Discard leaves an already confirmed immediate operation in effect. Boot Override confirms and directly launches the chosen option/file without setting BootNext or reordering BootOrder. Once saved, standard BDS consumes BootNext. If BDS previously cached a BootNext that was replaced, Setup requests a reset before the replacement can take effect.
- FDT and configuration-table changes apply on the next restart. Phase 1A's own DXE selection and gFdtTableGuid install logic still publish the embedded tree. ACPI choices use the upstream tables and inherit the Phase 1A limitations. TF/eMMC firmware-stage persistence still uses the original backend; OS-runtime durability is unverified and remains a later phase.

## Board BDS and maturity

`NanoPi-M6.dsc` selects the Setup GUID as `PcdBootManagerMenuFile`, so the stock BDS firmware-UI OsIndications route resolves to Setup. `Silicon/Rockchip/Library/PlatformBootManagerLib/PlatformBm.c` enables board-specific behavior through `PcdNanoPiSetupUi`. DEL maps to the standard menu Key#### and F12 to a hidden application option for the picker. ESC requests a switch from splash to boot information in the existing wait callback; detection shares the normal Timeout window. Enter retains normal continue behavior. Timeout zero removes the normal window. F2 is not registered as a new Setup shortcut; a pre-existing variable store may retain an older F2 mapping. F11 is reserved until Recovery has a real entry point.

| Function | Implemented or reused | Remaining validation/development |
| --- | --- | --- |
| Six-tab UI and console controls | Board apps, real virt USB HID and TerminalDxe | M6 GOP/video modes, USB keyboard timing, physical UART scan sequences |
| DEL/F12/ESC and OsIndications | Board BDS source and firmware-volume verified | M6 timing with fast boot and existing Key####, OsIndications and ReadyToBoot behavior, splash transition |
| Boot editor, picker and settings | Real virt variables, EFI launches, reorder, edit, defaults and persistence | M6 USB/NVMe/MMC boot, native Shell FV dispatch, installer and runtime writes |
| CPU, RTC, logo, network, Secure Boot, update, Recovery | Existing platform services and extension points | Add controls when the backend and readback are testable; future network and recovery modules |
| Mainline/Vendor | Both trees and publication-selection code retained | Phase 1B actual FDT and official media acceptance |

See [build and simulation](TESTING.md) and [Phase 2A results](RESULTS.md).

[Phase 2A.1](POLISH.md) verifies the exact packaged Shell in a controlled firmware volume on virt, F12 USB hotplug rescan and the refined UI. See the [current reuse matrix](../STATUS.md) for the hardware acceptance boundary.

[Phase 3A.1](../phase3a/PLATFORM-SETTINGS.md) extends the existing page registry with Advanced submenus and RTC editing. It keeps the same text renderer and stages platform values in the existing save/discard/defaults flow.

[Phase 3A.2](../phase3a/LOGO-MANAGER.md) adds Tools → Logo Manager, with a shared extension-filtered browser, staged mode changes and confirmed image operations on the boot disk resource partition. Only preview and splash require GOP.

[Phase 3A.3](../phase3a/IPXE.md) adds a preboot network configuration page, a Tools action and an FV-backed iPXE Boot#### entry. The existing boot picker and staged BootOrder/BootNext still operate on standard EFI variables.

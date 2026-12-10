# Development status

| Stage | Status | Scope |
| --- | --- | --- |
| 0 | Accepted offline | Upstream v1.1 pinned, complete baseline build, layout and offline provenance checked. |
| 1A | Accepted offline | NanoPi M6 V1 Mainline and Vendor DT payloads, default FDT publication and installer audit. |
| 1B | Waiting for recovery equipment | Original ARM64 ISO, real M6 FDT handoff, NVMe install and distribution kernel upgrade. |
| 2A | Accepted offline | Six-tab text Setup, Boot#### management, one-time picker and board BDS integration. |
| 2A.1 | Accepted offline | Layout, text modes, USB hotplug rescan, EFI file browser and interactive acceptance of the production UEFI Shell. |
| 2B | Waiting for recovery equipment | Physical HDMI, UART, USB keyboard and board BDS hotkeys, boot device enumeration and variable durability. |
| 3A.1 | Accepted offline | Firmware CPU settings, RTC editing and embedded FDT policies. See the [platform report](phase3a/PLATFORM-SETTINGS.md). |
| 3A.2 | Accepted offline | BMP Logo Manager, optional firmware-disk resource partition, boot splash and recovery to built-in logo. See the [Logo Manager report](phase3a/LOGO-MANAGER.md). |
| 3A.3 | Accepted offline | [Embedded ARM64 iPXE](phase3a/IPXE.md), three preboot boot methods, DHCP/PXE discovery and ordinary EFI boot options. |
| 4A | Accepted offline | [System Recovery](recovery/docs/DESIGN.md) with Debian ARM64 Core/Desktop, dedicated eMMC candidate layout, Live ISO and iPXE. |
| 4A.1 | Accepted offline | [One-command Recovery builds](recovery/docs/BUILD.md), recorded packages and [cold Desktop ISO/eMMC verification](recovery/docs/ACCEPTANCE-4A1.md). |
| 4B | Waiting for hardware and authorization | [Board deployment and acceptance](recovery/docs/DEPLOY.md) with spare media and the production NVMe isolated. |

## Current reuse and verification

| Capability | Reuse | Evidence or remaining check |
| --- | --- | --- |
| Mainline/Vendor FDT | Platform policy plus Rockchip FdtPlatformDxe | Embedded trees, selection and publication tested offline. Original installer boot on M6 is Phase 1B. |
| Setup and F12 | Board apps, EDK2 text protocols, ConSplitterDxe, GraphicsConsoleDxe, TerminalDxe and BDS | QEMU 80×25/80×50, USB HID and UART interaction passed. DEL, F12, ESC and OsIndications timing on the board are Phase 2B. |
| Boot#### and device selection | UefiBootManagerLib, EFI variables, Block I/O and Simple File System | Direct EFI start, staged BootOrder, BootNext, firmware-stage persistence, dynamic media and hotplug were exercised on virt. Physical media, OS-runtime persistence and power-loss behavior remain unverified. |
| Shell | Existing ShellPkg and firmware volume lookup | The exact embedded binary ran from both UI entry points with USB HID and from Tools with serial input. Native RK3588S volume dispatch remains a board test. |
| CPU and RTC | Upstream CPU/SCMI configuration and RTC services | M6 SCMI caps and RTC save/readback integrated. Host and virt checks cover control logic. Actual clock, regulator and power-off RTC behavior await hardware validation. |
| USB, GPU and NPU | Board-scoped changes to the embedded Mainline/Vendor FDT | Node, compatible and error checks exercised with the real DTBs. USB roles and Linux driver behavior await board checks. |
| Boot Logo | Existing FriendlyElec HII image, Platform Logo, GOP, BootLogoLib and BootLogo2 | Validated user BMP import, storage, splash, fallback and UART management on virt. Physical firmware media, HDMI and OS handoff await board testing. |
| iPXE network boot | Rockchip GMAC/SNP, NetworkPkg native gates, pinned iPXE SNP application and UefiBootManagerLib | Tested on virt with isolated DHCP/PXE/ProxyDHCP, static IPv4, DNS, HTTP, TFTP and TLS. Native M6 GMAC1, physical link, DHCP server interoperability and iVentoy remain hardware acceptance. |
| Recovery | Linux EFI Stub through GRUB, Debian live-boot, UefiBootManagerLib and scoped board FDT | Core and Desktop boot without NVMe on virt. Desktop eMMC starts in the shell and can launch XFCE. Native NanoPi launch, display and eMMC geometry require board verification. |
| Recovery builds | Debian ARM64 mmdebstrap, GRUB, Live Boot, Mac HVF and a native Debian entry point | Desktop no-cache, Core Snapshot and cached Desktop builds completed. The [build guide](recovery/docs/BUILD.md) documents public inputs and Git-tracked package records. |
| Network TTY and Secure Boot | Existing network, console and security foundations | Optional native TCP/Web TTY after Recovery. Reliable updating precedes production storage hiding and Runtime MMC. |

Further source paths and prior evidence are in the [baseline matrix](phase0/ARCHITECTURE.md), [Setup architecture](phase2a/ARCHITECTURE.md) and [project roadmap](phase0/PROJECT.md).

# Development status

**Phase 7 is on the board for review (2026-12-15).** [TF rescue, signed updates and Recovery slots](phase7/README.md) passed the documented board checks. Firmware 5d5838b1, Recovery A active, Debian cold boot verified with TF parked. The TF was then armed for separate storage and verified. Debian was shut down and the outlet switched off. Confirm card removal before powering on. The update is single-slot. No automatic firmware rollback or fwupd support.

**Accepted through Phase 6.12.** [Setup profiles](phase6/PROFILES.md) passed board acceptance on 2026-12-14. See the [roadmap](phase0/PROJECT.md#phase-68-之后的开发路线). Automatic recovery and security remain separate future work.

| Stage | Status | Scope |
| --- | --- | --- |
| Phase 6.13 | Retention gate failed, reset fix deployed | [Reset and boot intent](phase6/RESET-RETENTION.md). No runtime replay. |
| Phase 6.12 | RELEASE 2a20c3b2 accepted | [BIOS Profile Manager](phase6/PROFILES.md). Four local slots, USB import/export and staged preview. |
| Phase 6.11.1 | Mainline M-key supply handoff | [NVMe power and SMART verification](phase6/NVME-HANDOFF.md) |
| Phase 6.11 | Board, host and HVF tested | [Hardware Monitor](phase6/MONITOR.md). Seven thermal channels, five clocks, six voltage setpoints and controller SMART. |
| Phase 6.10 | Board KVM and Setup passed, PCI assignment blocked | [ARM virtualization](phase6/VIRTUALIZATION.md). No EL2 or IOMMU disable switches. |
| Phase 6.9 | Desktop deployed, board and HVF tested | [Recovery GRUB menu](recovery/docs/MENU.md), five-second CLI default, XFCE and RAM boot. |
| 2026-12-14 hardware follow-up | Short RTC retention passed, TF sampled read-only | [Battery and replacement card](phase3a/HIL3.md#2026-12-14-battery-and-replacement-tf). FAT metadata warnings remain. |
| Phase 6.8 | Board and HVF tested | [Compact Setup dialogs](phase6/SETUP.md), contextual help and adapter identification. |
| Phase 6.7 | Board and HVF tested | [Mixed loader and class priorities](phase6/BOOT-PRIORITIES.md), version 1 policy import, offline pin retention and local Setup/F12 watchdog cancellation. Board idle windows 335 s and 330 s. Multi-ESP removal and return tested in HVF. |
| Phase 6.6 | Board and HVF tested | [Network menu grouping](phase6/SETUP.md) and [Recovery MT7922](recovery/docs/BUILD.md). |
| Phase 6.1–6.5 | Board and HVF tested | [GOP Setup and F12](phase6/SETUP.md) c1c5c05d. HDMI review, modal dialogs, disk grouping, direct launch and serial fallback in simulation. |
| HIL.5.5 | Board tested | [HDMI handoff](hil/DISPLAY-HANDOFF.md) c93ae19c. Fixed GOP default for incomplete KMS, Native selectable. Physical Debian 13.8 graphical installation, XFCE, three final USB cold starts through DHCP, Testing graphical installer, Ubuntu 26.04.1 Server in both modes, F11 and network GRUB. See build-specific results. |
| 5.4 | Board tested | [Session boot writes](phase5/README.md) enabled. Stock Debian 13.8 and Ubuntu Server 26.04.1 via virtual USB installed with default GRUB registration and booted automatically. Ubuntu Live needed temporary networkd matching correction for DHCP. Debian passed three cold boots, GRUB reinstall and discovery without a fallback. Runtime changes do not survive reset. |
| 5 | Historical strict mode | [Two-level boot policy](phase5/README.md), eMMC Hidden with F11 override and [Runtime write protection](hil/RUNTIME-EFI.md). Debian 13.8 default NVRAM registration failed. Official installer fallback and no-NVRAM selections completed the install. First reboot and three cold boots passed. |
| 0 | Accepted offline | Upstream v1.1 pinned, complete baseline build, layout and offline provenance checked. |
| 1A | Accepted offline | NanoPi M6 V1 Mainline and Vendor DT payloads, default FDT publication and installer audit. |
| 1B | Partial board coverage | Mainline FDT reached Linux. Five original ARM64 ISOs reached installer UI. HIL.4.2 installed Ubuntu and Debian on a spare disk with installer kernel updates. Both needed initial fallback selection. |
| 2A | Accepted offline | Six-tab text Setup, Boot#### management, one-time picker and board BDS integration. |
| 2A.1 | Accepted offline | Layout, text modes, USB hotplug rescan, EFI file browser and interactive acceptance of the production UEFI Shell. |
| 2B | Partial board coverage | HDMI, UART, DEL, F12, USB input and enumeration exercised. HID across resets and variable durability need more testing. |
| 3A.1 | Accepted offline | Firmware CPU settings, RTC editing and embedded FDT policies. See the [platform report](phase3a/PLATFORM-SETTINGS.md). |
| 3A.2 | Accepted offline | BMP Logo Manager, optional firmware-disk resource partition, boot splash and recovery to built-in logo. See the [Logo Manager report](phase3a/LOGO-MANAGER.md). |
| 3A.3 | Accepted offline | [Embedded ARM64 iPXE](phase3a/IPXE.md), three preboot boot methods, DHCP/PXE discovery and ordinary EFI boot options. |
| 4A | Accepted offline | [System Recovery](recovery/docs/DESIGN.md) with Debian ARM64 Core/Desktop, dedicated eMMC candidate layout, Live ISO and iPXE. |
| 4A.1 | Accepted offline | [One-command Recovery builds](recovery/docs/BUILD.md), recorded packages and [cold Desktop ISO/eMMC verification](recovery/docs/ACCEPTANCE-4A1.md). |
| HIL.0 | Accepted on the board | UART, HDMI observation, power cycling and SSH passed on the existing EDK2 v1.1 → TF GRUB → NVMe Debian path. |
| HIL.1 | Accepted on the board | MaskROM detection, RAM loader and eMMC sample reads matched Linux. Persistent USB recovery writes remain untested. |
| HIL.2 | Accepted on the board | Phase 4A RELEASE verified after writing to eMMC. Two cold starts without TF, Setup, F12, Shell, Mainline FDT and one-shot NVMe Debian read-only shell. |
| HIL.5A | Board tested before NVMe resize | Desktop eMMC partitions verified by direct readback. Cold F11 without NVMe, Tools, F12, Mainline FDT, tmpfs overlay, wired SSH, HDMI, XFCE and GParted passed. With NVMe present neither partition was automatically mounted and Linux reported zero sectors written or discarded. |
| HIL.2.1 | Board migration complete | Offline ext4 shrink, dedicated 512 MiB NVMe ESP, Debian arm64 GRUB, standard fallback and firmware-created Debian entry. Verified automatic return from F11, root and ESP mounts, SSH and Docker. |
| HIL.3 | Accepted on board | [Setup, SMBIOS, RTC, FDT and boot logo](phase3a/HIL3.md). Local fixes on top of Phase 4A. |
| HIL.4 | Initial installer and network coverage | [Official ARM64 media and network boot](hil/STANDARD-ARM64.md). No new installation or post-installation cold boot tested. |

The [Phase 6 milestone](phase6/MILESTONE.md) records the final Setup build and its source equivalents. Phase 6 used a spare NVMe. The production NVMe was back in service for the December 14 RTC check. See the [handoff](NEXT-SESSION.md) before hardware work.

## Current reuse and verification

| Capability | Reuse | Evidence or remaining check |
| --- | --- | --- |
| Mainline/Vendor FDT | Platform policy plus Rockchip FdtPlatformDxe | Mainline table verified in Shell and Linux on M6. Vendor mode confirmed in Setup, F11 uses Mainline. Stock installer results are listed above. |
| Setup and F12 | GOP, HII glyphs, text console and BDS | Board HDMI and USB HID, HVF dialogs and earlier UART checks. [Renderer and coverage](phase6/SETUP.md). |
| Boot policy | UefiBootManagerLib, BootOrder, BootNext, ESP discovery and device paths | Fixed loaders and automatic classes share one list. Multiple disks and ESPs tested in HVF. Absent pins survive. |
| Runtime variables | Platform FVB and variable driver | Setup persists. Runtime Boot#### and BootOrder edits are session-only by default. Strict mode rejects nonvolatile edits. |
| Shell | Existing ShellPkg and firmware volume lookup | The exact embedded binary ran from both UI entry points with USB HID and from Tools with serial input. Tools and F12 both launched the embedded Shell on M6. |
| CPU and RTC | Upstream CPU/SCMI configuration and RTC services | M6 SCMI caps and RTC save/readback integrated. Host and virt checks cover control logic. Board reports eight cores after the SMBIOS fix. Three SCMI domains, profile persistence and UTC edits passed. Initial tests lacked a battery. With the battery fitted, RTC time survived a short mains interruption. Long-term drift is unmeasured. |
| USB, GPU and NPU | Board-scoped changes to the embedded Mainline/Vendor FDT | Node, compatible and error checks exercised with the real DTBs. OTG restored the UDC. Host is the default. GPU and NPU disable/restore verified. |
| Boot Logo | Existing FriendlyElec HII image, Platform Logo, GOP, BootLogoLib and BootLogo2 | Validated user BMP import, storage, splash, fallback and UART management on virt. Real USB import, replacement, eMMC slots, deletion and cold HDMI splash verified. |
| iPXE network boot | Rockchip GMAC/SNP, NetworkPkg native gates, pinned iPXE SNP application and UefiBootManagerLib | Tested on virt with isolated DHCP/PXE/ProxyDHCP, static IPv4, DNS, HTTP, TFTP and TLS. [Board evidence](hil/STANDARD-ARM64.md) covers GMAC1, DHCP discovery, the Debian EFI first stage, HTTP installer and network Recovery. HIL.4.1 subsequently passed three native PXEv4 and three iPXE Auto cold boots. Public HTTPS chain validation remains unresolved. iVentoy was dropped. |
| Recovery | Linux EFI Stub through GRUB, Debian live-boot, UefiBootManagerLib and scoped board FDT | Core and Desktop boot without NVMe on virt. Desktop eMMC starts in the shell and can launch XFCE. Verified on M6 over UART and HDMI, including XFCE and GParted with NVMe physically absent. |
| Recovery builds | Debian ARM64 mmdebstrap, GRUB, Live Boot, Mac HVF and a native Debian entry point | Desktop no-cache, Core Snapshot and cached Desktop builds completed. The [build guide](recovery/docs/BUILD.md) documents public inputs and Git-tracked package records. |
| Network TTY and Secure Boot | Existing network, console and security foundations | Optional native TCP/Web TTY after Recovery. Runtime MMC frozen. Hidden eMMC is the OS default. |

Further source paths and prior evidence are in the [baseline matrix](phase0/ARCHITECTURE.md), [Setup architecture](phase2a/ARCHITECTURE.md) and [project roadmap](phase0/PROJECT.md).

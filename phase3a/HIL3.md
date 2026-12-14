# HIL.3 · NanoPi M6 V1 · 2026-12-12

Private hardware evidence lives under `.local/artifacts/hil/phase3-platform/`. All tests used eMMC without TF and an unmodified NVMe Debian boot path. CT 101 built AArch64 RELEASE off-board. No benchmarks or voltage changes. The board ran without the CNC heatsink.

## Firmware fixes and checks

- `6b9e2754` removes the sample four-core argument in PlatformSmbiosDxe. Type 4 uses PcdCoreCount (8 in RK3588Base.dsc.inc), one package and one thread per core. This remains a platform count, not runtime topology detection. Removed unsupported legacy voltage capabilities and the use of a sampled clock as maximum. SdramLib decodes the DDR generation using the same OS register version and extended bits as its size calculation. Type 17 now agrees with DDR training. Setup shows 8 cores and 6144 MiB, Shell smbiosview reports 8/8/8, Linux dmidecode reports RK3588S, 8/8/8 and 6 GB LPDDR5. FriendlyElec NanoPi M6, ARM64 and the Git build description were checked. Revision 0 and memory vendor TBD are upstream placeholders. No part manufacturer or board revision inference.
- `6931b2cb` guards RK3588Dxe/Display.c ResetKeyHandler. Plain UART F6 reset the board twice instead of editing the pending timeout. The handler now verifies both left modifiers and valid shift state before restoring display variables and resetting. Plain F6 subsequently incremented the timeout from 5 through 12 without a reset. The destructive recovery chord was not exercised.
- `84eb2c6a` runs the existing discovery policy before the splash when Custom is saved. Prior to this change the resource was readable in Setup but cold boot showed the built-in image. After the change the same saved image appeared on HDMI from eMMC. Default and disabled modes retain the previous discovery timing.
- Each revision passed BaseTools (303 checks), image inspection, embedded DTB extraction and board checks, host CPU/RTC/FDT and logo tests. Each update wrote only bytes [0x100000,0x600a00), covering FIT metadata and BL33. eMMC direct reads matched. Compared the first 18 MiB and final MiB around each update including GPT, IDB, variables and resources. Keep the original Phase 4A image and the live pre-update backup. Never copy a whole build image over the provisioned disk.
- Final image SHA-256 `2822ff509463070743280e8c15710f2cbc5eea1713b95ecb28045be31fb65a06`, 6,915,584 bytes. BL33 has 3,545,480 bytes free. The build description ends in g84eb2c6a. Use the commit and hash for provenance, not the build date.

## Board observations

| Check | Result |
| --- | --- |
| Setup | All six tabs, UEFI Shell, keyboard navigation, F7, F9, F10, discard, file browser, F12 rescan and direct boot. Security readout unavailable on this build. F9 retained the stored BMP. |
| Boot management | Temporary entry targeting the existing Recovery EFI file created, renamed, deactivated, reactivated, moved up, saved and selected by BootNext. Debian remained first. Recovery saw BootCurrent 000F and no BootNext. Removed the test option and verified the original order. F12 Shell independently dumped the original order. |
| CPU | SCMI CPUL/CPUB01/CPUB23 MHz. Default and Performance 1800/2400/2400, Saving 408/408/408, Custom 600/816/1008 after reset. Default restored. Supported choices only. Invalid request rejection tested on host, no corrupt variables injected. Linux owns three schedutil policies. No rail changes requested or load tests. |
| RTC | Setup SetTime and readback, warm reset and Linux hwclock UTC agreed within seconds. Cold loss reproduced. HYM8563 at I2C6 address 0x51 registered as rtc0. Driver invalid-clock output and firmware error agree with the VL bit in the seconds register. Direct VL ioctl unsupported, no forced concurrent register access. Board has an unpopulated battery connection. |
| USB | Mainline tree default host explains the absence of the UDC. Selecting OTG produced fc000000.usb, usb0 and a running gadget service with no Debian edits. No data link attached. Restoring host restores the known failed unit. Wired management remained available. |
| GPU/NPU | Disabled GPU and all three mainline NPU nodes, confirmed no matching platform devices. Restored tree defaults. NPU driver functionality was not tested. |
| FDT | Setup observed Vendor active after reset. F11 via HID with Vendor saved booted the eMMC overlay with friendlyarm,nanopi-m6 Mainline and BootCurrent F100. Reset returned to Vendor Setup. Restored Mainline before production boot. |
| HID | The powered hub and PicoKVM delivered DEL, F12, F11, Setup navigation, Shell ver and GRUB navigation. Configured UDC and writable keyboard endpoint observed. Logical reconnect followed by navigation passed. Early attempts during HDMI reacquisition can miss the key window. No conclusive controller defect. Keep UART available. |

## RTC battery

[Board documentation](https://wiki.friendlyelec.com/wiki/index.php/NanoPi_M6#RTC) specifies [Molex 53398-0271](https://www.molex.com/en-us/products/part-detail/0533980271), vertical 2-circuit 1.25 mm PicoBlade. Cable housing [51021-0200](https://www.molex.com/en-us/products/part-detail/0510210200). [M6 schematic sheet 26](https://wiki.friendlyelec.com/wiki/images/8/85/NanoPi_M6_2405_SCH.PDF#page=26) marks RTC_BAT1 as a 3 V coin cell, pin 1 positive, pin 2 ground. Check cable polarity before connecting. See the follow-up below.

### 2026-12-14 battery and replacement TF

- **RTC.** On first power-up after battery installation both Setup and Recovery reported invalid time. After network synchronization in Recovery, the system and HYM8563 agreed at 11:39:22 UTC. Recovery shut down normally. The main power outlet remained off for at least 65 seconds.
- **Before OS time synchronization.** Setup showed 2026-12-14 11:41:02 UTC and advanced to 11:41:24 after refreshing the page. Debian on the production NVMe logged the RTC setting system time to 11:41:49 UTC at boot +1.67 s. The OS had not yet synchronized with NTP. SSH and Docker were active. This verifies short-term retention under the tested wiring. Battery life, long-term drift and residual rail voltage were not measured.
- **Replacement card.** The 32 GB SDHC card reported 31,268,536,320 bytes and SDR104 at 148.5 MHz. Two direct-read passes over the same 32 distributed 8 MiB windows, including both ends, yielded 32 matching SHA-256 pairs. No I/O errors were observed. The card stayed unmounted with zero writes.
- **FAT32.** Read-only `fsck.fat -n` returned 1 for an invalid empty boot-sector label and an uninitialized free-cluster summary. No repair or formatting was performed. This sample does not validate full writable capacity, endurance or bootability. The replacement card is not yet a prepared rescue medium.
- **Evidence.** Private archive `.local/artifacts/hil/tf-rtc-20261214/` contains the HDMI captures, card identity, read checks, clock logs and SHA-256 manifest.

## Final regression

Two complete unattended socket cycles returned to Boot000E with timeout 5 and no TF or BootNext. Mainline, eight CPUs, SSH, Docker, Clash and the BuildKit worker returned. Kernel, initramfs, GRUB configuration and both EFI files matched the starting hashes. No exhaustive business-volume comparison was performed. Direct checksums of the Recovery ESP and live filesystem matched the deployment manifest. Resource generations 1 and 2 held the two test images. The newest record is now a generation 3 deletion marker with the previous image retained in the other slot by design. This is logical deletion, not a secure erase. The Linux runtime variable persistence limitation is unchanged.

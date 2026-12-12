# HIL.4 — NanoPi M6 V1 installation media

Use the standard AArch64 fallback file on the USB EFI filesystem. The whole-device entry of a virtual CD can return Not Found even when its El Torito FAT image is accessible. In that case choose the FAT volume in F12. Verify the virtual LUN again after USB resets. Do not modify the ISO or inject a DTB.

## Network regression

* On 84eb2c6a both preboot clients timed out with link up. The V1 tree specifies RGMII-RXID with a MAC TX delay of 0x42. MDIO address 1 returned 001c:c916. Page 0xd08 registers 0x11 and 0x15 were 0x109 and 0x19. Removing the redundant PHY TX delay brought back outbound DHCP. See [Linux RTL8211F configuration](https://github.com/torvalds/linux/blob/v6.12/drivers/net/phy/realtek.c) and the board rk3588s-nanopi.dtsi.
* e9a0fb23 selects RX-only delay on the M6 GMAC1 PHY. DHCP offers became visible but were missed across SNP transitions. MAC configuration read 0x40203 with the PHY reporting full duplex. A fresh link transition produced 0x42203 and DHCP worked. EQOS reset clears the hardware mode while EqosUpdateLink relies on cached MediaPresent.
* 3d348163 replays link configuration before enabling DMA on each SNP start. Both native PXEv4 and iPXE Auto now discover the TFTP target and launch official Debian ARM64 shim. Option 93 is 11 and iPXE sends the four raw bytes of its user class. The DHCP reply uses siaddr plus option 67. This does not exercise option 66 alone, ProxyDHCP or iVentoy.
* The two RELEASE builds used the pinned iPXE payload. BaseTools, embedded board DT checks, platform and logo host tests passed. Only the FIT prefix from LBA 2048 for 10245 sectors was updated. Direct readback matched both times. Keep the rollback file with the original disk header backup.

Private evidence is in `.local/artifacts/hil/phase4-standard-arm64/`. Keep DHCP captures, network settings and hardware identifiers out of Git.

## Official media tested

All SHA-256 values matched the published checksums. Boot file on the FAT volume is EFI/BOOT/BOOTAA64.EFI. No changes to installation media.

* [debian-13.8.0-arm64-netinst.iso](https://cdimage.debian.org/debian-cd/current/arm64/iso-cd/debian-13.8.0-arm64-netinst.iso) (737456128 bytes) `f4e05f67b5c74e3ff7b24c2a8f889960f9eb31fe0c1ac8513d27d5656958b6b3`
* [debian-testing-arm64-netinst.iso](https://cdimage.debian.org/cdimage/weekly-builds/arm64/iso-cd/debian-testing-arm64-netinst.iso) (982822912 bytes) `af50d2b87f71bc84a6a78980010ed6219af7f6f40925e148f0e76af63f3ea7a1`
* [ubuntu-26.04.1-live-server-arm64.iso](https://cdimage.ubuntu.com/ubuntu/releases/26.04/release/ubuntu-26.04.1-live-server-arm64.iso) (3076861952 bytes) `af78753c94b924c85c4964c670692a853f7c80299a4064e317edad95462e3168`
* [Fedora-Server-netinst-aarch64-45-1.4.iso](https://download.fedoraproject.org/pub/fedora/linux/releases/45/Server/aarch64/iso/Fedora-Server-netinst-aarch64-45-1.4.iso) (1436913664 bytes) `311cb9fb35aa39b7df5768c0ccfef571a515d471e824af0d8cbe96de645ddfe8`
* [ubuntu-26.10-live-server-arm64.iso](https://cdimage.ubuntu.com/ubuntu/releases/26.10/release/ubuntu-26.10-live-server-arm64.iso) (3075813376 bytes) `45fec674fbce001b46447747a6d36964de3d2da2a5fbe2ece111b72dd769b4de`

## Board observations

* Debian 13.8 (Disk, 6.12.117+deb13-arm64) and testing (CD, 7.3.7+deb14-arm64) reached d-i on UART. GRUB was visible over HDMI. No installer video confirmed after handoff. Both detected eight CPUs, about 5.5 GiB usable RAM, USB storage, NVMe and gigabit end0 after loading installer modules. DHCP succeeded. Whole-disk write counters remained zero at inspection.
* A temporary Custom URL fetched the official Debian arm64 netboot kernel and initrd over local HTTP. d-i opened on serial. The initial netboot shell did not yet list NVMe. Do not extrapolate ISO module availability to this stage.
* The interactive iPXE session exercised DHCP, manual addressing using the same lease, gateway, ICMP, DNS, TFTP and HTTP. Linux Recovery fetched its kernel, initrd and SquashFS over the network. RAM overlay, loop root backing, wired SSH and rescue commands verified without mounting production partitions. The temporary URL was cleared and iPXE restored to disabled with Auto as its method.
* Public HTTPS did not complete. Do not disable validation. Check preboot clock and trust chain separately. A successful proxy comparison on the development host does not validate firmware TLS or affect LAN DHCP/TFTP.

* Ubuntu Server 26.04.1 (7.0.0-30-generic) and 26.10 (7.3.0-9-generic) reached Subiquity language selection via HDMI in read-only USB Disk mode. USB HID moved the GRUB selection and operated tty2. A transient GRUB /boot/ lookup warning preceded the working menu. Stock tty0 did not give a serial installer. Both showed the M6 compatible, CPUs 0–7, 5612/5609 MiB RAM, wired end0 with dynamic IPv4, the optical image as a USB disk, separate USB drive and both NVMe partitions. SoC samples 48.1/54.5 °C. The LTS casper script briefly probed ext4 read-only. Both builds showed zero written sectors on NVMe and eMMC when checked. Never assume stock live media avoids probing production drives.
* Fedora Server 45 (Disk, 7.2.11-300.fc45.aarch64) reached Anaconda 45.30-1.fc45 WelcomeLanguageSpoke over HDMI. Serial tmux shell confirmed M6 FDT, eight cores, 6026496 KiB total at boot, two NVMe partitions, USB repo, gigabit end0 and DHCP. Temperature 49–52 °C. No written sectors on NVMe or eMMC at last observation. Selected Install instead of Test Media and Install, then rebooted from the installer shell.
* All five results stop before committing storage changes. Fresh installation, a new disk's fallback boot and subsequent kernel upgrades require a separate target and remain unverified.

## Limits and diagnosis

On the final Auto retry the server observed ACK 741 (1432-byte blocks and a final 32 bytes) for the 1,059,712-byte shim and ACK 1738 (360 final bytes) for the 2,487,744-byte grubaa64.efi. These transfers finished in 0.176 and 0.413 seconds respectively. The last printed fetching message does not prove a slow download. It also does not prove that GRUB reached its menu. No configuration request observed in this trace. Native PXEv4 on two later attempts got a valid ACK from DHCP but reported PXE-E18 with a zero-byte NBP size before a TFTP request was visible at the server. Do not mark end-to-end conventional PXE installation as passed.

The Debian HTTPS error 1c2ee082 maps to ERRFILE_validator in the [pinned iPXE error table](https://github.com/ipxe/ipxe/blob/12798ec29aa8a64d8675c4378b99f5fe28447afb/src/include/ipxe/errfile.h#L390). [validator.c](https://github.com/ipxe/ipxe/blob/12798ec29aa8a64d8675c4378b99f5fe28447afb/src/net/validator.c#L376) can report EINVAL for an empty cross-certificate URL (see phase3a/ipxe/crypto.h) or a missing chain. This narrows the failing component, without identifying the exact branch or proving certificate validity. The trusted and untrusted test CA results from QEMU are separate.

## Final state

RELEASE 3d348163, 6,915,584 bytes, SHA-256 `6513ec3379d948b4608d8fbed5eb213dbd5136a2a29b0a144712da450929568e`. BL33 has 3,545,112 bytes free. Setup binary comparison to HIL.3 differed only in the Git description. F11 started eMMC Recovery (BootCurrent F100) with its RAM overlay and SSH. Both complete Recovery partition digests matched the original deployment. Returned to production Debian via NVMe.

The first unattended power cycle exposed an extra unlisted Shell variable Boot000F with the same path as Boot0002. It was backed up, checked in Shell and deleted by exact name. Boot0002 and BootOrder were retained. Two further unattended power cycles passed without it or BootNext. Boot000E, original BootOrder, 5-second timeout, Mainline FDT, eight CPUs, SSH, Docker, Clash and BuildKit confirmed. The kernel, initramfs, grub.cfg and both Debian and fallback EFI executables matched their earlier hashes. These checks cover boot assets, not all mutable production data. The disconnected RTC backup and expected USB gadget unit failure in Host mode remain.

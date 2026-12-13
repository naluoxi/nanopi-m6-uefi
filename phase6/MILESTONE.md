# Phase 6 board milestone

The source tag covers changes after milestone/phase4a. The results below span several builds. The closing documentation and history cleanup did not trigger a new flash or a full rerun of earlier tests.

## What ran on hardware

- eMMC boot and independent F11 Desktop Recovery with NVMe physically removed. The normal system uses its own NVMe ESP and GRUB. MaskROM communication, RAM loader and reads were exercised. Destructive recovery was outside that test.
- Native PXEv4 and iPXE Auto each passed three independent cold starts in HIL.4.1 after the EQOS station address and iPXE IPv4 device path fixes. The [earlier report](../hil/STANDARD-ARM64.md) describes the original failures. Public HTTPS trust remains open.
- Stock Debian 13.8 and Ubuntu Server 26.04.1 installed to a spare NVMe with [session boot registration](../phase5/README.md). Runtime BootOrder changes disappear at reset. BootNext and firmware setup requests cannot rely on that compatibility mechanism. Use Setup for persistent choices.
- [HDMI handoff](../hil/DISPLAY-HANDOFF.md) defaults to fixed GOP. Native display takeover depends on kernel support. The RTC had no backup battery.
- [Setup and F12](SETUP.md) use the existing firmware settings and boot services. [Mixed priorities](BOOT-PRIORITIES.md) allow a generic disk class behind a pinned loader. Multiple disks and multiple ESPs were exercised on QEMU/HVF. Phase 6.8 focused on compact dialogs, with HVF tests and HDMI/HID review on the M6.

## Board captures

These are direct HDMI captures of the Phase 6.8 build. Device labels reflect the test configuration.

![Main page](images/main.png)

![Selecting an EFI loader or device class](images/boot.png)

![Firmware CPU frequency selector](images/freq.png)

## Source provenance

The tested Phase 6.8 RELEASE image was 6,915,584 bytes. Its SHA-256 was `fda537b754d6e8ad773b8e86cd6ae9508692ea3eebefb1f1f8c5d799eb8dda00`. The original build ID remains visible in the screenshots. Each right-hand commit has exactly the same Git tree as the corresponding pre-publication checkout. Rebuilding with a different Git description can change embedded version strings and the image hash.

| Original checkout | Published commit | Scope |
| --- | --- | --- |
| `84eb2c6a` | [987ccfbc08](https://github.com/naluoxi/nanopi-m6-uefi/commit/987ccfbc081120fd692431a27d420362cfba02db) | HIL.3 |
| `1aa94039` | [d4f2d2d7dc](https://github.com/naluoxi/nanopi-m6-uefi/commit/d4f2d2d7dc914ffcd8204eb9756663814c3e6802) | PXE handoff |
| `bc382d90` | [a008eed47d](https://github.com/naluoxi/nanopi-m6-uefi/commit/a008eed47d3cbf73968f3aef33e903c17ca12370) | Boot compatibility |
| `c93ae19c` | [cc21cb8bfc](https://github.com/naluoxi/nanopi-m6-uefi/commit/cc21cb8bfce2384f05c281b8f85517c8576069de) | HDMI |
| `c1c5c05d` | [a9226a3c72](https://github.com/naluoxi/nanopi-m6-uefi/commit/a9226a3c72b0a69223e9c9915f9fedf8282a591b) | Setup |
| `57c177b7` | [923b29306e](https://github.com/naluoxi/nanopi-m6-uefi/commit/923b29306edc77b6609a41ddf13505cff6f40ca9) | Recovery firmware package |
| `a63b9515` | [a048b963cb](https://github.com/naluoxi/nanopi-m6-uefi/commit/a048b963cbbcdccb4c265bf73ddd68abb224dc79) | Network grouping |
| `b5ad467d` | [50966a4472](https://github.com/naluoxi/nanopi-m6-uefi/commit/50966a44729d7d9aeb1c3020dcb0a1081c19fc3b) | Mixed priorities |
| `57efb986` | [b07de6536f](https://github.com/naluoxi/nanopi-m6-uefi/commit/b07de6536f246aed244641ff784b40af4e996d6b) | Compact dialogs |
| `247e22a4` | [3e6bd49036](https://github.com/naluoxi/nanopi-m6-uefi/commit/3e6bd49036fedd1499c4b62125fbc5c7e9c014ab) | Tests and board notes |

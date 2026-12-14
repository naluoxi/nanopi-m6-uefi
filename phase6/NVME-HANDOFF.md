# Phase 6.11.1 NVMe power handoff

## Scope and diagnosis

On the NanoPi M6 V1, the M-key slot uses PCIe at fe190000, a fixed 3.3 V supply controlled by active-high GPIO3_C6 and a separate reset on GPIO3_D1. The firmware uses the drive before Linux probes the root port. The original Mainline tree omitted regulator-boot-on. During a transition from Setup to Debian the same drive reported one extra power cycle and one extra unsafe shutdown. The earlier [monitor observations](MONITOR.md#storage-follow-up) also show no change while polling SMART in Setup.

- [Linux fixed regulator](https://github.com/gregkh/linux/blob/v7.3.4/drivers/regulator/fixed.c#L295-L298) requests a low enable output by default. The [Rockchip PCIe driver](https://github.com/gregkh/linux/blob/v7.3.4/drivers/pci/controller/dwc/pcie-dw-rockchip.c#L844) then enables the supply. This sequence can interrupt power before the Linux NVMe driver takes ownership.
- The pinned [EDK2 driver](https://github.com/tianocore/edk2/blob/fbe0805b2091393406952e84724188f8c1941837/MdeModulePkg/Bus/Pci/NvmExpressDxe/NvmExpressHci.c#L1070) registers shutdown notification on firmware reset. Normal OS handoff does not invoke that reset hook. Linux has its own [PCI shutdown path](https://github.com/gregkh/linux/blob/v7.3.4/drivers/nvme/host/pci.c#L3891).
- The [board wrapper](../edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/DeviceTree/NanoPiM6Mainline.dts) adds regulator-boot-on only to the M-key supply. Linux requests an initially high output and retains normal power management. There is no always-on constraint. No changes to PERST#, PCIe initialization, NvmExpressDxe or ExitBootServices.

## Verification

The [board test](../phase1a/tools/check-board-dtb.sh) fails on the old embedded DTB and passes on the new one. The decompiled Mainline trees differ by that one property. Vendor DTB bytes match. CT 101 RELEASE c3a6efad produced 6,915,584 bytes with SHA-256 `551900f3ec7bb31031d1b0b0bc0955943fd3454ebda82b8e352d9de94ca715a6`. BaseTools (303 tests), platform FDT, CPU, RTC and logo checks passed.

F11 Recovery on the previous release confirmed the production NVMe was unmounted with zero written and discarded sectors. Only eMMC bytes [1048576, 6294016) were updated. Direct readback matched the new FIT and BL33, the surrounding bytes in the first 18 MiB and the final MiB matched the backup, and the GPT dump, logo and live SquashFS hashes were unchanged.

| Stage | Power cycles | Unsafe shutdowns | Media errors |
| --- | ---: | ---: | ---: |
| Previous Debian | 16503 | 190 | 0 |
| Previous F11 Recovery | 16504 | 191 | 0 |
| After write, before first new boot | 16504 | 191 | 0 |
| New firmware, Recovery to Debian | 16504 | 191 | 0 |
| Warm 1 | 16504 | 191 | 0 |
| Warm 2 | 16504 | 191 | 0 |
| Warm 3 | 16504 | 191 | 0 |
| Cold 1 | 16504 | 191 | 0 |
| Cold 2 | 16504 | 191 | 0 |
| Cold 3 | 16504 | 191 | 0 |

The old firmware added one unsafe shutdown during entry to Recovery, before flashing. With the new firmware, seven distinct Debian boot IDs were recorded on the same production drive. The initial return from Recovery and three systemctl reboots were followed by three systemctl poweroffs with external power cycling. For each cold start, HDMI signal loss and network disappearance preceded outlet switch-off. The outlet reported off twice before switch-on. Later cycles included a 30-second wait. All returned automatically. nvme-cli and smartctl agreed after the final cycle. The EFI loaders and grub.cfg matched baseline hashes across all seven boots. Wired SSH, Docker, Clash and BuildKit returned. The pre-existing USB gadget service failure remains separate.

The unchanged unsafe shutdown count supports the supply handoff fix on this Mainline configuration. The reported power cycle count also remained unchanged even after outlet cycling. The host power sequence was verified, but no electrical measurement of the SSD rail was made. Neither complete loss of the SSD rail nor backfeed can be inferred from those counters alone. No controller shutdown hook was added. Vendor OS handoff and other SSD models were not tested.

Private evidence and rollback material are in `.local/artifacts/hil/phase6/6111/`.

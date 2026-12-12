# Phase 5 board checkpoint

**Decision** Runtime MMC and secure-world resource arbitration are frozen for this release. Keep the ownership evidence and the write-protected FVB. The [current BDS policy and OS limitations](../phase5/README.md) supersede the old discovery experiment below. Runtime reads and supported volatile writes remain available. Linux efibootmgr writes and systemd reboot --firmware-setup cannot depend on durable writes. Future OS-side Secure Boot key enrollment would also need a supported persistent backend.

## Phase 5.4 exception at the variable service

The [session compatibility policy](../phase5/README.md#phase-54--runtime-boot-variable-compatibility)
allows BootOrder and canonical Boot#### updates in the NV cache only.
The underlying media restrictions below still apply. Earlier Linux write
tests describe strict mode. No BootNext, OsIndications or authenticated
key persistence is provided at runtime.

## Ownership boundary

Advanced → Onboard Devices → eMMC Visibility uses bit 4 of M6DevicePolicy. Zero and missing mean Hidden. Setup stages it through Settings.c, including discard, save and the existing F9 defaults. DXE snapshots the decision before Setup. Saving does not change this boot. Both embedded FDTs identify the same RK3588 DWC MSHC node. PublishOsTree applies status to the OS tree only, including the optional replacement publication. The Recovery protocol publishes a separate visible Mainline copy and restores the preceding table on return. This applies to FDT-aware clients. It is not a security boundary or a guarantee about ACPI or an OS supplying its own tree.

RkFvbDxe rejects Runtime disk-backed Write and EraseBlocks before shadow mutation. No new sector format or after-EBS hardware access. Volatile and read paths remain with VariableRuntimeDxe. The previous SPI conversion code assumed a present protocol. Conversion now skips the unused SPI backend. Read-only errors are intentional until a durable backend exists, including Hidden.

## Hardware gate

Real Debian on the test NVMe shows five disabled gates with Hidden, five enabled with Visible. See Linux v6.12 drivers/clk/rockchip/clk-rk3588.c (CLKGATE_CON31 bits 4 through 8) and drivers/clk/clk.c (clk_disable_unused_subtree). The reported block clock rate also differs. The CRU provider still owns the gates. The FDT excludes a storage driver but makes no lifetime guarantee for shared parents or suspend. The OS clock lock cannot be taken by UEFI. Do not access unclocked MMIO, assume that a CRU write stays effective, or disable unused clock cleanup globally.

Before any Runtime I/O, prove exclusive clock, reset, rail and pin ownership across initialization, suspend and shutdown. Investigate hardware-enforced protection via trusted firmware, including shared CRU register access and ownership handoff for Recovery. An SCMI call alone cannot arbitrate direct Linux CRU writes. Alternative hardware needs an independent durable store. Neither design is implemented. No cache flush, reliable write, journal or FTW recovery claim is made.

## Historical experiment at e3b8b4c1

The board BDS hook uses the pinned EDK2 automatic-option marker and matches a PCI path plus NVMe namespace ID. It refreshes one existing active automatic option in place using a GPT system volume with the standard architecture fallback file. BootNext processing stays in BdsDxe. BootOrder is not sorted. Explicit entries, disabled entries and other controllers are left alone. The change assumes an automatic slot exists. It does not recover arbitrary missing slots or resolve multiple competing ESPs. Firmware discovery policy refresh can regenerate automatic options.

A first whole-disk experiment hit a previous installer's FAT residue on a Linux data partition. The revised build selected the real ESP even with this residue present. Without a test OS entry it reached Debian automatically. A new shim entry was then visible. This is a fallback test on the existing disk, not installer persistence.

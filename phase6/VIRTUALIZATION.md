# Phase 6.10 · ARM virtualization on M6 V1

2026-12-14. Board tests used the production Debian ARM64 host, Linux
7.3.4+deb13-arm64, Mainline FDT, eight online cores and a wired SSH session.
The PCIe wireless card was temporarily disconnected for the VFIO probe.
The production storage controller remained bound to nvme throughout Linux operation.

## 6.10.1 · Native KVM

Run [kvm-smoke.sh](tools/kvm-smoke.sh) as root on the ARM64 host with KVM,
a matching Debian kernel and modules, qemu-system-arm, libslirp0, busybox-static,
cpio, kmod, xz-utils and core utilities. During HIL the missing packages were
downloaded and extracted under /run without installing them. The test requires
tmpfs there. It uses the host kernel with a separate BusyBox initramfs, four
vCPUs, 512 MiB, GICv3, KVM only, no TCG fallback, and a disposable 16 MiB
file. It never supplies a physical disk to QEMU. Guest success requires CPUs
0–3, VirtIO DHCP, a TCP echo through restricted user networking and a disk
marker checked inside and outside the guest. No LAN bridge or external listener
is required. This is a Linux guest test, not a full distro or nested guest test.

Initial test harness failures came from missing BusyBox links and overwriting
modules when numbering them inside a subshell. The corrected guest passed three
times before flashing. After flashing the extended TCP test passed once and
then three consecutive times. No host reboot between guest runs.

## 6.10.2 · Advanced → Virtualization

[Setup](../edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/Setup/Virtualization.c)
reads CurrentEL, ID_AA64PFR0_EL1.EL2 and ID_AA64MMFR1_EL1.VH on the executing
CPU. It checks enabled GICv3 and SMMUv3 nodes in the current firmware table
and counts PCI hosts whose iommu-map refers to an enabled SMMUv3. Counts are
per host, independent of attached endpoints. No Linux state or KVM success
is inferred. The read-only page creates no variables. HVF showed EL1 and
no active FDT in the fixture. Board HDMI showed EL2, EL2 and VHE support,
both controllers present and two mapped PCI hosts. Linux independently
reported all CPUs at EL2, VHE initialized and a 40-bit IPA limit.

## 6.10.3 · PCIe IOMMU decision

Keep the Mainline mappings at fe180000 and fe190000 to MMU-600 fc900000.
Removing the maps would stop Linux from attaching endpoints through that
description. It would not guarantee physical stream bypass across reset,
handoff and resume. Even a successful identity mapping would remove DMA
isolation. The production root disk uses this controller. No bypass test on
that disk, global kernel override, synthetic dma-coherent property or Setup
toggle was introduced. A future switch requires an independently recoverable
test disk and validated stream, reset and fault behavior.

## 6.10.4 · CPU virtualization decision

The build uses the pinned open TF-A. Its plat/rockchip/common/bl31_plat_setup.c
parses the BL33 entry information. In lib/psci/psci_common.c the AArch64
secondary entry mode follows SCR_EL3.HCE (MODE_EL2 or MODE_EL1).
Changing only the boot CPU at EL2 would not coordinate secondary CPUs,
resume, EFI runtime calls or the earlier boot path. A Linux KVM boot
parameter would only express an OS preference. No disable switch, EL
transition or BL31 change was made. See the [arm64 boot protocol](https://docs.kernel.org/arch/arm64/booting.html).

## 6.10.5 · PCI assignment limitation

MT7922 and the NVMe controller each shared a group with its own bridge.
Group IDs changed across boots. Identify devices by topology and actual
group members. The MT7922 supports bus reset only on this host. Two
vfio-pci binding attempts failed at probe with EINVAL before guest assignment.
A private function graph instance traced vfio_pci_probe through
__vfio_register_dev to device_iommu_capable and arm_smmu_capable, without
reaching vfio_device_group_register. The installed vfio.ko disassembly
shows capability 0 checked at 0x1488 and -22 on the false path. This matches
the [VFIO cache coherency check](https://github.com/torvalds/linux/blob/master/drivers/vfio/vfio_main.c)
and the [SMMUv3 driver](https://github.com/torvalds/linux/blob/master/drivers/iommu/arm/arm-smmu-v3/arm-smmu-v3.c)
using the coherency feature. The active tree provides no coherent declaration
for this SMMU. This establishes the kernel limitation, not a measurement of
physical cache snooping. No unsafe interrupts or no-IOMMU workaround.
The original driver and wireless connection were restored. Guest-side PCI
operation, interrupt delivery and reset remain unverified.

## 6.10.6 · RELEASE and regression

CT 101 built 5c675d3e in 36.04 seconds. Image size 6,915,584 bytes, SHA-256
`3bec10742528399724550ebbc53b99c81f525c8faa4a334f3dade96e3f1e3980`.
BL33 free space 0x35d2e0. BaseTools, layout, extracted FV, FDT, platform
and logo checks passed. HVF ran test_virtualization.py, test_compact_dialogs.py
and test_gop.py with the extracted apps. The M6 update from F11 Recovery
replaced the FIT header and BL33 only, byte interval [1048576, 6294016).
Independent direct reads of the first 18 MiB and final 1 MiB matched the
expected bytes including the untouched variable area. GPT layout, logo
partition and live SquashFS matched before and after. The board booted Setup
and F11 Recovery again. Recovery saw no NVMe mounts or sectors written.
Debian resumed unattended with the two EFI loaders and GRUB config unchanged,
wired SSH, Docker, Clash and BuildKit up. Warm reboot coverage only.

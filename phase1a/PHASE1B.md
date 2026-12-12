# Phase 1B 实机验收与恢复方案

本方案在取得实机授权、独立恢复路径和隔离试验盘后执行。现阶段默认通过 UART（3.3 V，1.5 Mbaud）操作，PicoKVM 仅观察 HDMI，HID 线保持断开。按 [本轮实机顺序](../NEXT-SESSION.md) 可在验证 MaskROM 或其他可用底层回退后先验收 eMMC。以下涉及两张 TF 的步骤用于备用卡就位后的对照试验；使用 eMMC 时记录实测介质身份并采用已验证的独立回退路径。原工作系统 NVMe 在安装试验前物理移除并贴签。现用 TF 有读取异常，原始归档和校验文件保存在 Mac。

1. 核对两张备用 TF 的序列、容量、整盘设备路径和离线可写性。用 Phase 0 已归档的已知上游发布镜像制作一张对照 TF，以 Phase 1A 实验镜像制作另一张。分别离线读回后，按该镜像的准确字节长度核对 SHA-256，并检查 GPT 起点、IDB 和 FIT。新 TF 使用空白变量区。是否保留其他分区，按 Phase 0 备份布局记录。任何磁盘命令都以序列和大小选定备用介质，先确认现用 TF 与生产 NVMe 均已脱离。
2. 对照 TF 与实验 TF 分开冷启动，保存完整 UART、HDMI、固件版本、Boot Manager 画面及冷启动次数。通过 ESC/现有 Boot Manager 或 F1 Shell 检查 USB 和 NVMe 的 Block I/O，`map -r` 检查 FAT ESP，区分 UEFI 不能枚举和 Linux 接手后不能枚举。至少交叉一个 USB 2.0 和一个 USB 3.0 端口。
3. 在实验固件上检查清空变量时默认 FDT-only + Mainline，再分别选择 Vendor 和 Mainline 验证。用能读取配置表的已审核 Shell 应用查询 `gFdtTableGuid`，检查物理地址、`GetMemoryMap` 类型、model、compatible、`stdout-path`、PCIe/GMAC1/MMC 节点、SCMI 保留区；记录 Loader 入口处与 EFI Stub 后两份 FDT 的差异。不要给安装器额外 DTB。
4. 原样写入经 SHA-256 核对的官方 ARM64 ISO。先使用 Debian Testing 或已证实带关键模块的镜像；首轮只进入安装环境并打开 shell。在表内记录 EFI 加载、内核启动、USB 重新枚举、`lsblk`、`lspci -nn`、`lsusb -t`、`ip -br link`、内核命令行和 Device Tree。核对日志中的 PCIe 供电/复位、host controller、PHY、NVMe 和 Ethernet。
5. 仅在确认收到预期序列号后，用发行版安装器正常自动或手动分区**独立试验 NVMe**，要求 GPT、独立 ESP 和可独立启动的系统。安装器日志记录自己的 EFI loader 和 `efibootmgr -v`。退出安装器前再次确认 ESP 文件，核对默认发行版 boot entry 和标准 fallback 文件是否由安装器创建。
6. 拔 USB，从 NVMe 正常启动，记录根分区路径和 ESP 所属设备。分别测同一开机读取、正常重启及切断供电后的 Boot####、BootOrder、BootNext。对 / EFI 变量只在独立介质测试。再用发行版官方仓库升级内核，保存新旧版本、安装器与系统配置，重启验证。带空槽和带备用 eMMC 分开测试。
7. 失败定位和退回：无 UART SPL 输出首先检验 TF/IDB；有 SPL 无 DXE 看 BL31、BL32、BL33 和 FIT；无 Shell 枚举看板级电源/PHY、USB/NVMe DXE；可选 ISO 但无内核输出检查 Loader 和 FDT 表；有内核但无盘检查 FDT、PCIe、initramfs 的 PHY/控制器/块驱动；能安装但拔盘不能启动核对 EFI 变量持久化和 ESP 文件。每次只改一项可恢复变量。启动失败可断电换回已验的对照 TF，保持试验盘隔离。必要时按私有归档的原版镜像与已校验 ESP 重建备用介质。恢复原工作系统须在对照链确认后，断电换回生产 NVMe；其分区与数据整个试验期间保持隔离。

每个案例记录 TF 编号、固件 SHA-256、ISO SHA-256、端口、盘序列、FDT/ACPI 模式、变量与电源状态、第一次失效事件和原始日志。通用 ARM64 模拟环境可验证 EFI loader 与部分 OS 行为，RK3588S 的 DDR、PHY 和板级验证仍需物理测试。

### 现场命令清单

- 刷入前使用 `lsblk --paths -o NAME,TRAN,SERIAL,SIZE,FSTYPE,MOUNTPOINTS,MODEL`，在离线 Linux 中以 `/dev/disk/by-id/` 确认两张备用 TF 并卸载其分区。对照所选固件的 SHA 清单验证输入。
- 只在现场完成备用介质识别和写入许可后，执行 `sudo dd if="$image" of="$spare" bs=4M conv=fsync status=progress`。回读镜像长度范围，例如 `sudo head -c "$(stat -c %s "$image")" "$spare" | sha256sum`，并检查分区起点。实验镜像是引导前缀，不需要把它当成含 ESP 的整盘备份。
- UEFI Shell 保存 `map -r`、`devices`、`bcfg boot dump`；可从已验证的安装 U 盘 `fsX:\EFI\BOOT\BOOTAA64.EFI` 复测默认 loader 路径。
- 安装器与系统中保存 `dmesg`、`cat /proc/cmdline`、`lsblk -o NAME,MODEL,SERIAL,TYPE,FSTYPE,PARTUUID,MOUNTPOINTS`、`lspci -nnk`、`lsusb -t`、`ip -br link`、`efibootmgr -v` 以及只读导出的 `/sys/firmware/fdt`。将 EFI 变量取样分别标为会话内、软重启后和冷启动后。

# 现有板卡、证据与恢复限制

| 项目 | 实机或交接证据 |
| --- | --- |
| 硬件 | M6 V1，4× Cortex-A55 + 4× Cortex-A76，6 GiB LPDDR5，512 GB NVMe，Wi-Fi MT7922，CNC 被动散热。PCB 丝印、RTC 后备电源待物理确认 |
| 正在运行 | TF 上 EDK2 v1.1 → GRUB standalone → Debian 13 `7.3.4+deb13-arm64` → NVMe ext4 `/dev/nvme0n1p1`。GRUB 显式装入 DTB。TF 上 p1 是原始固件保留区，p2 为 FAT32 M6UEFI。当前 NVMe 无独立 ESP |
| 保留的旧系统 | NVMe 有 BSP Linux 6.1.141 的 Image、DTB、extlinux 和模块。原 Rockchip 引导器的两槽耗尽曾令 PCIe/NVMe 无法探测，修正 slot B 后恢复 |
| 主线实验 | Linux v7.4-rc6 的 V1 DTB 编译完成，内核构建已停止且未安装。原始 Mainline DTB 是 Host，当前启动用的衍生 DTB 配置 OTG |
| 读取异常 | 现用 TF 上的 ESP 内核多次只读哈希不一致，故障来源待交叉测试。旧 TF 前 140 MiB 与尾部 GPT 有备份。完整 TF 和完整 NVMe 镜像均未验证可恢复 |
| 变量状态 | 兼容模式 Vendor，ACPI 与 FDT 同时提供，DT override 关闭。EFI Runtime 与 efivarfs 可见，BootCurrent=0003。历史同一开机 BootNext 写、读、删通过，跨重启持久化和 Linux firmware-setup 请求待验 |
| Phase 0 只读复核 | 2026-12-09 19:16（北京时间）SSH 在线，内核及根分区符合记录，自 12 月 7 日 19:12 起持续运行，SSH、Docker、USB gadget 服务 active。无新启动、媒体写入或 EFI 变量写入。原始输出在 `.local/evidence/phase0-device-readonly.txt` |

恢复路径 A 使用已验证的 v1.1 发布件和重建 ESP。其 `vmlinuz` 来自同版 Debian 包，原 ESP 内核样本只保留为故障证据。路径 B 使用旧 TF 引导区、GPT 尾数据、NVMe BSP 引导文件和已有模块。两条都是备用介质上的未来验收事项。详见 [私有档案索引](ARCHIVE.md)。当前实机仅做只读 SSH，直接磁盘读取、变量修改、触发重启、端口切换等试验延后到恢复条件具备。

# NanoPi M6 V1 UEFI 项目设计

面向 FriendlyElec NanoPi M6 V1（RK3588S，6 GiB LPDDR5、512 GB KIOXIA NVMe、CNC 被动散热、无 SPI NOR）。现已从 32 GB eMMC 启动，NVMe 承载普通系统。

目标是让具备 RK3588S 主线驱动的通用 ARM64 Linux 在板上有标准 PC 的安装与维护体验。固件负责启动前硬件初始化、标准接口及正确的板级描述。操作系统、内核、驱动和用户态由发行版维护。

## 最终验收

用户用官网下载的较新通用 ARM64 ISO 原样写入 U 盘。开机可按 DEL 进入 Setup 或 F12 选择 U 盘，原生安装器将系统安装到标准 GPT、ESP 和 NVMe。拔掉 U 盘后从 NVMe 独立启动，通过发行版官方仓库更新内核后再次启动成功。使用原版介质及原生安装器，全程无需受测板专属镜像、BSP 内核、手工注入 DTB、GRUB 改造或专用安装脚本。

优先矩阵为 Debian 13、Debian Testing、Ubuntu LTS、Ubuntu 非 LTS、Fedora Server。逐个记录 ISO 发布地址、版本与 SHA-256、安装器内核和配置、FW SHA-256、FDT/ACPI 模式、USB 端口、启动菜单、GPT/ESP、NVMe 独立启动、更新前后内核以及 UART/HDMI 证据。支持等级依实际内核源码、发行版配置和实机结果确定。

## 固件边界

- [启动优先级设计决策](../phase6/BOOT-PRIORITIES.md)已确认，待实现。Boot 主页面同时选择具体 EFI 入口和通用设备类别。离线项在普通菜单隐藏，保留原记录和偏好。
- 标准启动保留 `/EFI/BOOT/BOOTAA64.EFI`、GPT/FAT ESP、NVMe/eMMC/TF/USB 和网络路径。分别验收 GRUB、systemd-boot、EFI Stub、UKI、BootOrder、BootNext、efibootmgr、efivarfs、`systemctl reboot --firmware-setup`。加入 EFI 文件浏览、Shell 和 iPXE。
- 设备树以 Linus 板级 DTS 和标准 bindings 为基线，以 FriendlyElec BSP、原理图和运行 FDT 核对硬件事实。覆盖 OPP、时钟、电源域、PMIC、供电、GPIO、Pinmux、PCIe、NVMe、USB、MMC、网口、Wi-Fi、BT、GPU、NPU、VPU、HDMI、音频、RTC 与温控。分别建模固件期设置、传递给 OS 的 DT 参数、发行版驱动策略。
- 蓝天风格的原创建议界面采用标准 UEFI 文本协议。Main 查看硬件、日期与时间，Advanced 配置 CPU、USB、PCIe 和设备树，Security 管理设置密码及 Secure Boot，Boot 管理启动项与超时，Tools 提供 Logo、Shell、更新与诊断，Exit 保存、放弃、恢复默认。所有菜单选项关联有实际效果的设置。DEL Setup、F12 一次性启动、F11 Recovery、ESC 取消 Logo 并查看日志、F9 恢复默认、F10 保存退出。
- CPU 核心簇支持节能、默认、性能与上限设置，区分固件频率、SCMI 与 Linux OPP。USB Host/Device、PCIe 参数、GPU/NPU 开关、温度可见性按真实驱动验证。RTC 支持 GetTime/SetTime，验证备用电源，评估校时与失效回退。
- Logo 在 Setup 中从 U 盘选取、预览、导入、禁用或恢复。持久化使用独立受限资源区。网络控制台与本地、UART 控制台共享同一 TUI、操作和存储，浏览器负责终端显示和输入。依次评估 EDK2 网络 TCP TTY、外部 WebSocket 网关、原生 Web TTY、安全认证和会话管理。
- eMMC 是正式启动介质，承载 Rockchip 引导组件、EDK2、Variable Store、设置、Logo、恢复系统和启动记录。NVMe 承载操作系统和业务数据。TF 正常空置，用于固件实验和独立灾难恢复。救援 TF 可以采用已验证可刷写 eMMC 的 U-Boot，完整 Linux 作为可选项。
- [System Recovery](../recovery/docs/DESIGN.md) 使用独立 Debian ARM64 内核、initramfs 与 SquashFS + tmpfs OverlayFS，从 eMMC、标准 Live ISO 或 iPXE 启动。提供本地和 UART Shell、公钥 SSH、可选 XFCE、SMART、存储及 EFI 修复和备份恢复工具。拔掉 NVMe 仍能启动。正常系统安装继续走独立的原版 ISO 或 iPXE 路径。
- 后续拟使用持久化失败计数、成功标记、硬件 Watchdog、启动超时与 panic 重启。失败超过阈值进入 Recovery，可手动清除。设计时保留成功标记写入失败时的退出路径，避免重现旧 A/B 计数耗尽。
- 当前版本冻结 Runtime MMC。固件阶段保留持久化，默认仅允许 Runtime 在 RAM 中修改 Boot#### 和 BootOrder，重启后丢弃。严格模式拒绝非易失写入。见 [Boot Manager](../phase5/README.md)。Hidden 仅控制设备树枚举，不能保证 Runtime 安全访问时钟和存储。F11 单次覆盖可见性。
- 后续计划由 UEFI Secure Boot 负责 PK/KEK/db/dbx 和 EFI 签名策略，设置密码控制 UI 访问。SoC 的 OTP/eFuse 和硬件 Secure Boot 另属不可逆安全配置。固件更新从 U 盘和 Recovery 开始，验证身份、完整性及配置保留，评估 Golden Firmware、Capsule、FMP 和 fwupd。

## 路线与依赖

| 阶段 | 交付 |
| --- | --- |
| 0 | 归档、固定上游、构建与审计 |
| 1A | V1 DT 审计、固件交付 Mainline FDT、原版 ARM64 安装介质与离线基线构建 |
| 1B | 备用 TF 对照、原版安装器的 USB → 独立 NVMe → 官方内核更新事实验收 |
| 2A | 文本 Setup、DEL/F12、启动项管理、配置提交与默认恢复，使用 Mac QEMU/HVF 离线验收 |
| 2B | 备用 TF 验收 M6 HDMI、UART、物理 USB 键盘、启动快捷键和变量写入 |
| 3A.1 | 固件 CPU 参数、RTC、嵌入式 FDT 的 USB/GPU/NPU 配置及离线验证 |
| 3A.2 | [Logo Manager](../phase3a/LOGO-MANAGER.md) 和独立资源区 |
| 3A.3 | [内嵌 iPXE](../phase3a/IPXE.md)、EDK2 原生栈开关、启动网络策略与隔离环境验收 |
| 4A | [独立 Recovery](../recovery/docs/DESIGN.md)、F11 启动、ARM64 Live ISO 与 iPXE |
| 4A.1 | Mac HVF 一键构建、原生 Debian ARM64、Snapshot 与 Desktop eMMC 离线验收，见 [构建说明](../recovery/docs/BUILD.md) |
| HIL.0 | 现有启动链、UART、HDMI、插座冷启动和 SSH 已通过实机验收，独立恢复介质待验 |
| HIL.1–5A | MaskROM 只读恢复通道、eMMC 冷启动、独立 Desktop Recovery、NVMe 系统迁移、原版安装与网络引导均有板级记录 |
| 5 / 5.4 | eMMC 默认隐藏、F11 可见、启动发现与会话级变量兼容 |
| HIL.5.5 | 固定 GOP 与原生显示交接选项 |
| 6 | [Setup、F12 与混合启动顺序](../phase6/MILESTONE.md) |

## Phase 6.8 之后的开发路线

2026-12-13 确定。当前已验收基线为 `milestone/phase6`。6.9 至 6.12 已验收（2026-12-14），其余为计划，实际完成度以[开发状态](../STATUS.md)为准。先沿用 v1.1 及已锁定依赖，后续单独评估上游同步。

| 阶段 | 目标 | 验收重点 |
| --- | --- | --- |
| 6.9 | Recovery GRUB 多模式菜单 | 默认进入命令行，Desktop 可直接启动 XFCE。验证 HDMI、UART、超时默认项和无 NVMe 独立启动 |
| 6.10 | ARM 虚拟化与 KVM | 核对 EL2、VHE 和 GIC 能力，使用板端 KVM 启动 ARM64 虚拟机，验证多核、网络和存储 |
| 6.11 | [Hardware Monitor](../phase6/MONITOR.md) | 显示可读的温度、频率、电压及传感器来源。区分测量值和配置值，异常读数标为不可用，验证持续刷新与键盘响应 |
| 6.12 | [BIOS Profile Manager](../phase6/PROFILES.md) | 保存、导出、预览与导入配置。校验版本、板型及取值，验证往返一致性和失败时原设置不变。排除密钥及设备身份数据 |
| 7 | 固件与 Recovery 独立更新及回滚 | 分别验证来源、板型、边界、写后读回和失败恢复。保护 GPT、变量区、Logo 及非目标分区，先用模拟介质测试中断 |
| 8 | Watchdog 与自动恢复 | 验证启动成功标记、失败计数、超时阈值、进入 Recovery 及人工清除。成功标记不可写时避免循环复位 |
| 9 | Setup 安全与 Secure Boot | 分开验收管理员密码、密钥管理、签名校验、拒绝未授权镜像及密钥恢复。SoC OTP/eFuse 不在范围内 |
| 后续 | 上游同步与长期维护 | 在独立分支审计依赖和行为变化，复核固件容量、显示、安装、网络、变量及恢复路径 |

### 6.9 先复用现有 GRUB

eMMC 与 ISO 使用[同一个菜单生成器](../recovery/build/grub-menu.sh)，5 秒后默认进入命令行。Desktop 提供 XFCE，Core 省略图形选项。实机已验证 F11、Tools、默认超时、有线 SSH、RAM 桌面、返回 Setup 及继续正常启动。串口在 HVF 测试，本轮保留生产盘在位。详见[菜单与验收边界](../recovery/docs/MENU.md)。

### 6.10 先确认能力，再决定开关

[6.10 实测记录](../phase6/VIRTUALIZATION.md)涵盖板端四核 KVM 来宾、隔离 TCP 回显和内存虚拟盘。Setup 只读展示 EL2、VHE、GICv3、SMMUv3 与 PCIe 映射。PSCI 从核交接和 DMA 旁路没有安全切换依据，保留当前默认行为。MT7922 在 VFIO 注册阶段被一致性检查拒绝，未完成直通。不得伪造 DMA 一致性。

Runtime MMC 继续冻结，后续设计不得依赖跨重启的 OS Runtime 非易失写入。固件及 Recovery Web TTY 暂缓。

## 现场验收前置条件

Mac 管理源码、产物和 HIL 调度。PVE 的专用 Linux 环境交叉编译。实机主交互走 UART 3.3 V、1500000 8N1，进入 Linux 后用 SSH 管理。PicoKVM 通过独立供电 Hub 提供 HDMI 观察与 HID 输入。

真正断电前物理隔离可能回供的 USB 线。拆散热外壳期间避免持续重负载。板子刷写、重启、断电由单一执行者串行管理。

Phase 1 的首个里程碑是确定 V1 板树、必要的驱动/配置和固件 FDT 交付路径。完成离线 DTS 差异及 dt-schema 编译验证后，在低层恢复路径、串口、HDMI/PicoKVM 和独立安装盘就位并获许可时做冷启动。先验证设备枚举和原版安装器到达安装盘选择，再以独立可写 NVMe 完成安装、拔 U 盘、重启和官方仓库更新。原生产 NVMe 数据及现用卡不作为首轮试验介质。记录 RTC 后备电源、PCB 丝印、eMMC 型号和已知良好的恢复介质。第一轮实机结果应能用明确的证据区分固件、安装器和内核失败。

Phase 1 的源码子任务从三方树开始。将固件的 Vendor DTB、原板运行 FDT 和 Linus V1 DTS 的节点属性做逐项对照，记录与原理图及 BSP 一致的事实。将 Mainline DTB 以独立 INF 装入 M6 FV，并审计 `PlatformGetDtbFileGuid`、默认模式和 FdtPlatformDxe 的修订路径。在获准的试验启动介质上优先验证 NVMe/供电、USB Host、安装器控制台、中断/存储和有线网络。用安装器自己的内核及设备枚举证据判断后续要调整的是固件 FDT、发行版配置还是版本范围。

Phase 1A 结果见 [验收记录](../phase1a/RESULTS.md)，下一阶段见 [板上验收方案](../phase1a/PHASE1B.md)。

Phase 2A 和 2A.1 的界面与启动管理见 [架构及复用矩阵](../phase2a/ARCHITECTURE.md) 和 [离线验收](../phase2a/POLISH.md)。Phase 3A 的 CPU/RTC、Logo 和网络启动均通过离线验收。CPU 设置区分固件 SCMI、OS FDT 和 Linux CPUFreq。iPXE 已覆盖 DHCP、BOOTP 和 ProxyDHCP，本地 iVentoy 互操作留待实机。Phase 4A 与 4A.1 的 Recovery 构建和启动已在 QEMU/HVF 通过。实机部署优先用 Desktop，默认进入 Shell。

历史验收计划保留供复核。当前结果见 [开发状态](../STATUS.md) 和 [交接说明](../NEXT-SESSION.md)。

## Phase 7 实施边界

[固件更新与救援](../phase7/README.md)采用固件阶段验签、固定区域更新、外置 TF 回退，以及独立的 Recovery A 基线与 B 更新槽。TF 的低层引导与 F12 救援入口可分离。SPL 双 FIT 自动回退、跨重启 Capsule、板级 FMP、ESRT 和 fwupd 尚未启用。继续保留 Runtime MMC 冻结决定。

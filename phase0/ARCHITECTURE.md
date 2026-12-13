# v1.1 架构审计

以下表格保留 v1.1 源码审计时的判断。当前实现及板级验证见 [复用矩阵](../STATUS.md) 与 [Phase 6](../phase6/MILESTONE.md)。

当前 eMMC 上的固件在 BDS 阶段解析保存的 EFI 入口及自动设备类别。Setup 与 F12 复用发现逻辑，F12 仅作单次选择。固件持久化启动偏好，普通系统默认看不到 eMMC，F11 为本次 Recovery 启动恢复其可见性。Runtime 兼容层仅在内存中接受指定启动变量的非易失修改。

## 启动链与包

1. RK3588S BootROM 从 TF 等介质读取 LBA 64 的 Rockchip IDB。上游 `build.sh` 用 rkbin LPDDR blob 与受版本约束的 SPL v1.12 生成 IDB。SPL 初始化 DDR，读取 LBA 2048 的 FIT，按 `misc/uefi_rk3588.its` 装入 BL31、BL32、BL33 和启动参数。
2. 开源 TF-A BL31 提供 EL3 和 Rockchip 平台接口，BL32 为 rkbin OP-TEE 输入，BL33 是 EDK2 固件卷。启动 FIT DTB `misc/rk3588_spl.dtb` 服务于这个阶段。
3. `FvCompactModules.fdf.inc` 进入 `ArmPlatformPkg/PeilessSec/PeilessSec.inf`。该平台在 SEC/PrePi 建立 HOB、初始化内存并装入 DXE。传统 PEI Core/PEIM 调度无需作为新增平台模块的默认挂载点。
4. `Silicon/Rockchip/RK3588/RK3588.fdf` 定义 8 MiB 中间 FD、外层 BL33 FV 及压缩的 FVMAIN。 `FvMainModules.fdf.inc` 装配 DXE 核心、标准服务和 BDS。BDS 通过 `PlatformBootManagerLib/PlatformBm.c` 连接控制台和设备、注册热键及启动应用。
5. `configs/nanopi-m6.conf` 选中 `edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/NanoPi-M6.dsc`，它包含 `RK3588SPlatform.dsc.inc`，指定板级库、ACPI、Vendor DTB、Logo 与 I2C/PCIe/GMAC/HDMI PCD。DSC 负责构建组合和库实例，FDF 决定实际装卷，INF 描述单模块源码、协议和依赖，`Silicon/Rockchip/RockchipPkg.dec` 声明包级 PCD、GUID 和协议。平台专有功能优先从此包边界接入。

## 功能复用矩阵

下表中缩写 `RC` 指 `edk2-rockchip/Silicon/Rockchip`，`SoC` 指其 `RK3588` 子目录。EDK2 核心模块位于锁定的 `edk2/`。

| 功能 | 源码及现有能力 | 项目差距或验证要求 |
| --- | --- | --- |
| Boot 管理与 EFI 文件 | `RC/Library/PlatformBootManagerLib/PlatformBm.c`、BdsDxe、UiApp、UEFI Shell；`FvMainModules.fdf.inc` 装入 GPT、FAT/ext4 与 DiskIo | 复用 Boot####/BootNext/BootOrder、文件选择和 AArch64 fallback；完善添加、删除、重排、编辑、独立一次性菜单。逐项测试 BOOTAA64、GRUB、systemd-boot、EFI Stub、UKI、OsIndications |
| HII/控制台/Setup | HiiDatabaseDxe、SetupBrowserDxe、DisplayEngineDxe、UiApp、ConSplitterDxe、GraphicsConsoleDxe、TerminalDxe；SoC `RK3588DxeHii.vfr` | 保留 HII/变量及生效逻辑，新增统一文本 TUI 和 DEL/F12/F11/ESC 语义；上游 ESC 进入 Setup、F1 Shell、F4 MaskROM；F9/F10 调整保存与默认值 |
| GOP/Logo | FriendlyElec `Drivers/LogoDxe`、`BootLogoLib`、SoC 显示驱动及 DSC 的 HDMI0 | [Phase 3A.2](../phase3a/LOGO-MANAGER.md) 复用文件浏览和 BootLogo 底层，实现 BMP 导入、预览与可选分区双槽存储。显示与介质耐久性待实机验证 |
| TF/eMMC/USB/NVMe | `RkSdmmcDxe`、`DwMmcHcDxe`、`SdMmcPciHcDxe`、`SdDxe`/`EmmcDxe`、USB Bus / Xhci / Mass Storage、`SoC/Drivers/RK3588Dxe/PciExpress30.c`、NvmExpressDxe | 复用枚举，验证所有物理端口和 PCIe 拓扑；需单独验证 NVMe ESP 独立启动、原版 ISO USB 启动、eMMC 起机；扩展 USB 角色和 PCIe 参数需校验实际硬件 |
| 有线网络/启动 | `NetworkPkg/Network.fdf.inc`、`NetworkStackConfigDxe`、`SoC/Drivers/GmacPlatformDxe`，M6 GMAC1 | 原生 PXE/HTTP 与 [Phase 3A.3 iPXE](../phase3a/IPXE.md) 共用 SNP。已在隔离 virt 网络验证 DHCP、BOOTP、ProxyDHCP 及回退，实机 GMAC1、DHCP 和 iVentoy 待验收 |
| 网络 TTY | `TerminalDxe`、Simple Text Input/Output、Serial I/O、NetworkPkg 是基础 | 原生 TCP/网页终端作为可选增强；Recovery 使用 Debian Shell 和 SSH |
| 时钟/CPU/外设 | `SoC/Drivers/RK3588Dxe/CpuPerformance.c`、HII/VFR 及 PCD 已覆盖三个簇的预设与自定义值 | 验证固件 SCMI 设置和 Linux OPP 的生效边界；GPU/NPU 开关及实际速率/温度需按标准 binding、驱动和实机验证 |
| RTC | `NanoPi-M6.dsc` 开启 `RK_RTC8563_ENABLE`，I2C6 地址 `0x51`、runtime 支持，`Rtc8563PlatformDxe`、RealTimeClockRuntimeDxe | 验证实物及备用电，测试 GetTime/SetTime、断电保时、失效回退；网络校时新增 |
| OS 设备树 | `SoC/Drivers/FdtPlatformDxe/FdtPlatformDxe.c` 用 gFdtTableGuid 安装 FDT，处理 base/overlay 与 fixup；M6 的 `PlatformGetDtbFileGuid` 在 v1.1 仅返回 Vendor GUID | **Phase 1 首要差距**。集成原生 V1 Mainline DTB 并安全应用板级配置，区别 SPL DTB 与 OS FDT。实际主线验证版本从 Linux V1 提交和 ISO 驱动反推 |
| ACPI | M6 `AcpiTables/AcpiTables.inf`、`SoC/Drivers/AcpiPlatformDxe` | 锁定 v1.1 中 GMAC0/1 源码不一致；还需核对 OS 选表规则和其余板级表。优先 FDT 做 Linux 验收 |
| Variable Store | `RC/Drivers/RkFvbDxe`、VariableRuntimeDxe、FTW，使用 Rockchip boot-device tag 匹配介质。有 NOR 后端与 MMC/磁盘镜像路径 | MMC 用 DiskIo/BlockIo 识别/写回并依赖启动期的 ReadyToBoot、镜像通知和 Reset Notification。Runtime API/RAM 读写成功无法推出跨重启持久化。落实运行期控制器所有权、时钟、电源、DMA、VA 和掉电一致性，需要底层研究 |
| Secure Boot | `SecureBootConfigDxe`、`SecureBootDefaultKeysDxe`、`SecurityStubDxe` 及上游 CI 的密钥参数 | 集成默认/自定义信任库、设置密码及恢复策略，分开测试签名与持久化。SoC OTP/eFuse 不在此范围 |
| Shell、更新与恢复 | ShellPkg 自带 Shell、bcfg、文件和网络工具；README 有保留变量区的原始镜像更新指导。 `CapsuleRuntimeDxe` 打包但 DSC 选 `DxeCapsuleLibNull` | Shell 路径可复用，Capsule 入口的存在不足以支持 FMP/fwupd。[Phase 4A](../recovery/docs/DESIGN.md) 复用 BDS 和 FDT，实现独立 Debian Recovery。更新权限、断电恢复及 Golden Firmware 留待后续 |
| 自动恢复与存储隔离 | EDK2 Watchdog 接口及标准 BDS 可作为基础；未定位完整运作的 M6 恢复状态机 | 独立 eMMC Recovery 已在 virt 通过。成功标记、失败计数、看门狗和自动回退待后续开发。先完成实机 Recovery 和更新验收，再研究 Production 隐藏 MMC 和 Runtime 所有权 |

M6 v1.1 的默认兼容模式 PCD 为 Mainline，但板级 FDT 查找函数只处理 Vendor。即使 `devicetree/mainline/upstream` 含某代 SoC 支持，仍需实际有本板树并被 FV 收录和返回。现机 GRUB 显式提供 Debian 使用的 v7.4 来源 V1 DTB，加了 OTG 设置。这个启动事实无法覆盖未改 ISO 依赖的固件 FDT 路径。

Phase 1A 在保留 v1.1 基线的开发分支中追加 M6 V1 Mainline FFS、默认 FDT 和规范内存发布。新版复用状态见 [设备树审计](../phase1a/DEVICETREE.md) 与 [启动路径](../phase1a/BOOT.md)。本页保留 Phase 0 验收时的上游能力快照。

Phase 2A 的 HII、BDS 和文本控制台接入及当前复用状态见 [Setup 架构](../phase2a/ARCHITECTURE.md)。

[Phase 3A.3](../phase3a/IPXE.md) 使用 GMAC1 的 SNP 和 NetworkPkg 原生栈控制。iPXE 作为固件卷里的 EFI 子应用，拥有独立客户端协议栈。后续固件网络控制台复用 SNP、MNP 和原生服务绑定。

[Phase 4A.1](../recovery/docs/ACCEPTANCE-4A1.md) 复用 Debian ARM64 与 GRUB EFI，生成独立的 ISO 和 eMMC 分区交付件。Mac HVF 和原生 Debian ARM64 走同一媒体构建流程。Desktop eMMC 的 Shell、手动 XFCE 和启动回退已通过模拟验证，NanoPi 硬件启动待验收。

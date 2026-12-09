# 标准 ARM64 UEFI 启动路径

## 固件端

| 环节 | 源码入口及行为 | Phase 1A 界限 |
| --- | --- | --- |
| EFI 介质 | `edk2-rockchip/Silicon/Rockchip/FvMainModules.fdf.inc` 含 XhciDxe、UsbBusDxe、UsbMassStorageDxe、DiskIoDxe、PartitionDxe 和 EnhancedFatDxe；`RK3588/RK3588.fdf` 含 NvmExpressDxe | 提供块设备、GPT/FAT 与 NVMe 枚举基础，USB 初始化时序和具体端口需实机 |
| Boot Manager | Rockchip `Library/PlatformBootManagerLib/PlatformBm.c` 连接设备、刷新自动项。EDK2 `MdeModulePkg/Library/UefiBootManagerLib/BmBoot.c` 扩展媒体短路径，架构默认文件为 `\EFI\BOOT\BOOTAA64.EFI`。BDS 处理 BootOrder、BootNext 和过滤失效项 | 标准可移动路径复用。Phase 1B 使用现有 UiApp / ESC / F1，DEL 和 F12 行为留在后续 UI 开发 |
| 模式选择 | M6 `PlatformGetDtbFileGuid` 返回 Mainline 或 Vendor 的 FFS GUID。M6 DSC 默认仅 FDT，共用 PCD 的兼容模式默认 Mainline。 `ConfigTable.c` 使用当前有效 NVRAM 设置，已有 Vendor 或 ACPI 变量继续生效 | 验收先使用新变量区，再验证人工选择两种模式。旧变量不会被实验镜像自动迁移 |
| FDT 发布 | `FdtPlatformDxe.inf` 依赖 `gRockchipPlatformConfigAppliedProtocolGuid`。DXE 在 OS loader 启动前通过 `GetSectionFromAnyFv` 读取 RAW DTB，验证头部、尺寸并复制，应用 combo-PHY、PCIe 和可选 GOP 修订。用 `InstallConfigurationTable(&gFdtTableGuid, ...)` 发布 EfiACPIReclaimMemory 缓冲区 | 默认不启用介质 override，无 ESP/NVMe/TF 文件依赖。可选 override 的替换路径也使用正确内存类型。退出 Boot Services 事件仅检查已发布 FDT。SPL 自用 FIT DTB、SoC 初始化和 Vendor 入口另行保留 |
| GOP 与 Memory Map | DisplayLib、GOP、GraphicsConsoleDxe 负责固件画面。Linux EFI Stub 可读取 GOP/EFI screen info，并用可用 simpledrm/efifb 延续输出。Linux 本机 VOP2/HDMI 驱动随后接管；其版本与固件 GOP 支持是两项检查 | 目前没有硬件截图。核对 EFI Memory Map 中 FB、BL31、BL32 和 SCMI carveout；核对 EBS map key 和接管后 UART/GOP，强制 GOP DT 修订默认为关 |
| Runtime 变量 | RkFvbDxe 用 RAM FVB 与识别到的 MMC BlockIo/DiskIo 同步，`FvbDiskDumpNvData`、ReadyToBoot、Reset Notification 依赖启动服务。VariableRuntimeDxe 暴露变量接口 | 安装器可在本次会话看到 Boot#### 写入成功，之后掉电再读仍可能缺项，无法把接口可用等同 TF/eMMC 运行时持久化 |
| 手动恢复启动 | 固件在可发现的 FAT ESP 上支持架构 fallback，用户还可以从 Shell 或 Boot Manager 手工运行标准 EFI 文件 | 测试记录发行版默认是否写 fallback 文件、ESP 是否可枚举及 BootOrder 行为。没有本项目专属安装脚本 |

[UEFI 2.11 System Table](https://uefi.org/specs/UEFI/2.11/04_EFI_System_Table.html) 指定 FDT GUID 与内存类型。Phase 1A 固件更改针对表入口，EFI Runtime MMC、存储隐藏、ACPI 修补、UI 新快捷键均保留在原阶段规划。

安装器使用 efibootmgr 的写入返回值、会话内读取、软重启后读取、冷启动后读取分别记录。若冷启动丢失启动项，先在 Shell 验证 ESP 能否经标准 fallback 加载。后续考虑在保留生产存储可见性的前提下验证启动期写入，Runtime MMC 的控制器所有权与可靠持久化留待独立阶段。

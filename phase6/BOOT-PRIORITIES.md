# 启动优先级设计决策

2026-12-13 已确认交互方案，待开发和验收。本文记录 Phase 6.6 之后的目标。当前实机 RELEASE `a63b9515` 仍使用类别优先级和类别内排序。本文中的菜单均为设计示例。

## 一个页面，混合两种选择

在 Setup → Boot → Boot Option Priorities 直接排列具体 EFI 入口和通用设备类别。用户无需先选类别、再选物理盘、最后选引导程序。保留现有蓝灰点阵界面、原地选择弹窗和右侧帮助。

出厂默认顺序如下。即使没有连接任何硬盘，也保留第一项。

```text
Boot Option #1    [UEFI Hard Disk]
Boot Option #2    [UEFI USB Device]
Boot Option #3    [UEFI Network]
Boot Option #4    [Disabled]
```

每个槽位按 Enter 打开同一份可选列表，焦点定位当前值。示例中的多个系统可来自同一块盘。

```text
Debian (KIOXIA 512GB)
Windows Boot Manager (KIOXIA 512GB)
Ubuntu (SK hynix 128GB)
UEFI Hard Disk
UEFI USB Device
UEFI Network
Disabled
```

- 选择具体入口只尝试该引导程序。选择类别则在每次开机时枚举并尝试该类中剩余的有效候选。Disabled 跳过该槽位。
- 类别可显示当前解析出的首选目标，例如 `UEFI Hard Disk: Debian`。右侧帮助应说明换盘后会自动匹配新盘。直接选择 `Debian (KIOXIA 512GB)` 则固定该入口。两者必须能从显示和编辑行为上区分。
- F5/F6 或 +/- 调序。选择已占用的具体入口或类别时交换位置，允许多个 Disabled。F1 显示分区、完整路径以及已有的 Boot 编号。保存、放弃、F9 和 F10 延续现有语义。F9 只恢复默认偏好，保留用户入口、密钥和 Logo。
- F12 和 Boot Override 直接展示在线系统，选择系统立即启动。网络继续按适配器折叠，保留 Auto 和协议选择。F11 Recovery 独立。单次选择不得改写持久顺序。

## 拔盘后隐藏，重新插入后恢复

固件要分别维护已保存的 EFI 记录、当前可启动候选和用户排序。界面上的编号只是本次可见列表的位置。

| 动作 | Boot 页面从上到下 | 持久化结果 |
| --- | --- | --- |
| 用户固定首选 Debian，保留硬盘类别兜底 | Debian、Hard Disk、USB、Network | 保存固定入口和三个类别 |
| 拔掉 Debian 所在盘 | Hard Disk、USB、Network | 跳过离线入口，保留原记录和位置 |
| 插入另一块有可用 EFI 入口的新盘 | Hard Disk 可显示新目标、USB、Network | 默认先尝试新盘，再尝试网络 |
| 原盘及原入口恢复，期间未改顺序 | Debian、Hard Disk、USB、Network | 恢复原首选，无需重建启动项 |

普通 Boot 页面及 F12 隐藏离线入口。Boot Manager 的 F3 可查看历史记录。仍在 BootOrder 中的有效格式条目应能由 UEFI Shell 的 `bcfg boot dump` 查看，单独的 Boot#### 变量也可用 `dmpstore` 核对。磁盘缺席、Rescan、保存其他设置均不得顺带删除历史。用户明确删除或禁用的入口不得自动复活。

## 自动启动与兼容边界

1. 保留标准 BootNext 一次性优先及消费清理。之后按保存顺序处理各槽位。默认先本地后网络，显式将网络放首位时尊重用户选择。
2. 按有效设备路径和分区身份匹配。相同入口通过具体选择和通用类别命中时，一轮只尝试一次。失效或 EFI 加载失败后继续尝试。不得通过额外扫描绕过用户禁用的启动路径。
3. 内部盘自动扫描限于 GPT ESP。支持不同 ESP、同一 ESP 多目录、ARM64 fallback 及已保存入口。保留 ARM64 EFI Application 检查。同目录自动识别优先 shim，避免重复展示配套 GRUB。保留手动 EFI 文件浏览。不得无差别启动辅助程序或驱动。
4. 同名项先用磁盘型号和容量区分，必要时加分区号及目录。磁盘重装改变 ESP GUID 时重新发现，不能只凭显示名称继承旧固定项。
5. 当前自动扫描尚未覆盖 `\EFI\Microsoft\Boot\bootmgfw.efi`。后续补充该嵌套路径及架构检查。发现 Windows Boot Manager 不代表 Windows 在本板可用。
6. 保留 Boot####、BootOrder、BootCurrent、Device Path、Shell bcfg 与 [Phase 5.4 会话写入策略](../phase5/README.md)。固件阶段的持久偏好不能依赖 Linux Runtime 写入。保留已有网络方法顺序和设备类别信息供内部排序使用。

## 实施前需明确的细节

四行仅为默认示例。实现需支持多系统和长列表，不能因可见槽位限制丢弃已有偏好。尚需确定混合顺序与标准 BootOrder 的同步、旧 M6BootPolicy 迁移和回退、离线期间主动调序后的归位规则，以及类别位于某个固定入口之前时如何保护该入口的指定位置。上述细节尚未作为实现结论。

验收重点为同盘双 GRUB、双 ESP、GRUB 与 ARM64 Windows 引导入口共存、拔盘后 Shell 可见但普通菜单隐藏、换盘优先本地、重新插回恢复偏好、显式网络优先、禁用、BootNext、F12、重复扫描及断电保持。模拟结果和实机结果分别记录。

# M6 V1 设备树审计

## 证据和版本

- 固件编译的主线输入为 Linus `v7.4-rc6`，提交 `292ac9b693fa0ccb541abb54c60a8507507ce364` 的 `arch/arm64/boot/dts/rockchip/rk3588s-nanopi-m6v1.dts`。板级初始合入提交是 `2640aea473b463e260ba2f52833e7c1fc2074246`。21 个依赖文件的字节哈希为 [固定清单](../edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/DeviceTree/Mainline/SHA256SUMS)。`rk3588s-nanopi-m6.dtsi` 是共享板定义，V1 的入口仍由 `...m6v1.dts` 决定。
- BSP 参考为 FriendlyElec `kernel-rockchip` 6.1 分支快照 `30d3e1c2470a7282f37b96fdd4354314dda69aa3` 的 `rk3588-nanopi6-rev0a.dts` 及其 includes。旧卡资源区实提 DTB、已归档的旧 NVMe 内核 DTB、edk2-rk3588 v1.1 仓库的 `devicetree/vendor/rk3588-nanopi-m6.dtb` 分列比较，BSP 参考源码与各二进制之间没有逐字节源码归属证明。
- 运行 FDT 通过只读 `/sys/firmware/fdt` 采样，为当前 7.3.4 内核由 GRUB 加载并经过 EFI Stub 修改后的树。各树的反编译文本、原始 FDT、DTC 日志位于 `.local/artifacts/phase1a/dt/`。
- 板级证据是 FriendlyElec `NanoPi_M6_2405_SCH.PDF`（归档 `.local/reference/friendlyelec/`）。第 1 页标识 RK3588S、GMAC1、Key E、Key M、USB-A、HDMI、RTC 和三类存储；电源、复位及 GPIO 由相应页签和 BSP 复核。V1 的音频图为 RT5616；不将 M6 V2 codec 或 compatible 纳入此固件。实物 PCB 丝印仍需确认。[FriendlyElec M6 资料](https://wiki.friendlyelec.com/wiki/index.php/NanoPi_M6/zh)

自 [6.11.1](../phase6/NVME-HANDOFF.md) 起，EDK2 编译板级入口 `NanoPiM6Mainline.dts`，包含原版 V1 DTS，再为 M-key 供电增加 `regulator-boot-on`。上游文件及哈希保持不变。

## 硬件和交接矩阵

| 项目 | BSP / v1.1 Vendor | Linux V1 及现行运行 FDT | 归类、依据与验收 |
| --- | --- | --- | --- |
| SoC 与 CPU | 根 compatible `friendlyelec,nanopi-m6 rockchip,rk3588`，旧 Rockchip 树含厂商 DVFS 关联 | `friendlyarm,nanopi-m6 rockchip,rk3588s`。 `rk3588-base.dtsi` 4× A55 + 4× A76 拓扑，`rk3588-opp.dtsi` 提供 OPP，板级 dtsi 给三簇接对应电源 | 主线已有正确拓扑；固件初始频率、SCMI 与 Linux OPP 最终值分别验收，核对 `opp/opp-v2-base.yaml` |
| PMIC / 供电 | RK806 SPI 和外部核心稳压器，电源表见原理图 | `rk3588s-nanopi.dtsi` 中 RK806 与 CPU rail、外部 PCIe 和 USB VBUS regulator，V1 接 M-key 3.3 V 与 Key E EXT_EN | 主线已有标准 binding，核对 `mfd/rockchip,rk806.yaml` 类与 `regulator/`。先验证 NVMe 3.3 V 与两个核心电源，再做压力试验 |
| 时钟、复位、电源域 | 厂商 CRU/PMU 定义及私有时钟和 PHY 属性 | CRU `rockchip,rk3588-cru`、power-domain、reset、PMU、PHY 链由 7.4 源码与固定 headers 给出 | 已描述；特定 consumer/binding 是否被旧内核识别取决于驱动版本，尤其显示与视频 |
| GPIO / pinmux / LED | BSP 板级 GRF/pinctrl，SYS LED 与用户 LED | V1 board dtsi 使用 GPIO1 PA4/PA6、标准 gpio-leds；保留 PCIe、USB 与 headphone pinctrl | 已描述。回读运行值不能代替电平和连接实测 |
| GIC / Timer / PSCI | GICv3、ARM timer、SMC/PSCI | `rk3588-base.dtsi` 的 redistributor、arch timer、`arm,psci-1.0`；运行树已能起机 | 已描述且已有旧链启动证据；由新固件交付表及 ARM EFI Stub 路径待验 |
| PCIe / NVMe | GMAC 与 PCIe 板级配置；`fe180000` / `fe190000` 均启用；原理图的 Key M 支持 combo 通道 | Key E 对应 `fe180000`，Key M 对应 `fe190000`。主线有 reset、供电引用、PHY、clkreq；NVMe 为 PCIe 枚举设备 | 已描述，FDT 的 PCIe 角色与板级 PHY0/2 固定 PCIe、PHY1 未接匹配。需发行内核包含 DWC Rockchip + Naneng PHY + NVMe；先验证 UEFI 和 Linux 分别枚举 |
| USB 2 / 3 | Vendor 使用 `usbdrd3_0` 包装，BSP 有旧角色/PHY 表达；原理图为 USB3 Type-A 与 Host1 hub | 源树 `usb@fc000000` Host，EHCI/OHCI、USB2 PHY 和 VBUS 启用。当前运行树为维护用途切到 OTG | 标准安装用途保留 Mainline Host，旧 OTG 配置属于现机。要分别验证 USB 2/3、USB-A 不同端口、UEFI→Linux 重新枚举 |
| TF / eMMC | 两个控制器启用，历史卡读错与变更独立 | `fe2c0000` microSD 4-bit，`fe2e0000` eMMC 8-bit/HS200 描述。物理 eMMC socket 未验 | 无存储隐藏。驱动为 DW-MMC Rockchip、DesignWare SDHCI，保留站点恢复；eMMC 时序和 TF 读取健康属于实机 |
| Ethernet / PHY | BSP `ethernet0=&gmac1`；Vendor DTB `fe1c0000` enabled；v1.1 ACPI 的 `Dsdt.asl` 却引入 GMAC0 | `fe1c0000` GMAC1，RGMII RXID、厂商 TX delay、PHY/reset、MDIO 与供电齐全 | 走标准 stmmac/Rockchip + PHY；ACPI GMAC0/1 差异保留记录。本阶段的新默认 FDT 路径不使用 ACPI DSDT |
| Wi-Fi / BT | 原理图 Key E 有 PCIe 及 USB2；厂商软件可加板级私有描述 | 主线提供 Key E 的 PCIe 和 Host1 hub；现机曾发现 MT7922。模块按 PCIe/USB 枚举与固件加载 | 区分总线与发行版 MT7921e / btusb / linux-firmware；初次安装走有线，Wi-Fi/BT 是后续实机检查 |
| GPU / NPU / VPU / IOMMU | BSP 有 rknpu/rkvdec 等厂商路径，不能移植成主线私有节点 | 主线 Mali Valhall GPU 与电源域、Rockchip IOMMU，视频编解码节点按上游定义，NPU core 存在性及供电按实际节点状态判断 | 已描述部分需要版本足够新的 Panthor、Rocket、V4L2/media 与 IOMMU。逐设备可用性未验，安装路径无需依赖 GPU/NPU |
| HDMI / 声音 | BSP 使用旧 HDMI/VOP、RT5616 simple-audio-card 与私有 codec compatible | 主线 HDMI0/VOP2/HDPTX、I2S 及 audio graph，V1 使用 `realtek,rt5616` at `i2c7@1b`，GPIO jack detect | HDMI kernel driver 版本和 GOP handoff 可能决定输出；音频与 V2 codec 分开。实机同时采 UART 作为 UI 缺失时的定位手段 |
| RTC / Thermal | BSP RTC 在 I2C6 0x51，TSADC 与热区 | 上游 `haoyu,hym8563`、thermal zones、CPU cooling/OPP 关系；现机运行树同源 | RTC/OFS 与固件 GetTime 为独立路径；电池、温控和显示需实机 |
| 保留内存 / GOP / CMA | BSP Vendor framebuffer、CMA 和私有保留段数量与主线不同 | 主线含 `/reserved-memory/shmem@10f000`（SCMI no-map），不固定 Linux RAM、CMA 或 framebuffer 地址，运行 FDT 有 EFI Stub 就地补充的 `/chosen` EFI 参数 | UEFI FDT 内存类型已修正。Phase 1B 要核对 EFI Memory Map 对 SCMI/BL31/OP-TEE 与显存区间的表示，内核 GOP/simpledrm 休眠/显示交接仍待验 |
| aliases / chosen | BSP 有较多固定 alias、串口与厂商启动参数 | V1 仅固定板级别名和 `serial2:1500000n8`；编译树无固定 bootargs、root= 或 initrd 地址。现用 FDT 的 `bootargs` 来自 GRUB/EFI Stub | ISO 的命令行由 ISO 和安装器设置，固件主线树不引入发行版专属参数 |

主线树保留上游原样。PCIe、USB、供电、布线与绑定的对照支持直接集成现有板树，当前没有证据需要另造 BSP 节点。配置协同时现有 FdtPlatformDxe 的 combo-PHY 修订将已知控制器状态与平台设置对齐，GOP 强制修订默认关闭。Linux EFI Stub 的 `drivers/firmware/efi/libstub/fdt.c` 是 OS 接管的独立阶段。

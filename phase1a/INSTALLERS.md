# 官方 ARM64 安装介质离线分析

调查时间为 2026-12-09（北京时间）。完整 ISO、发布者校验文件、PE 入口、GRUB 配置、精确内核配置及 initramfs 文件列表存于 `.local/artifacts/phase1a/iso/`。四份完整 ISO 的整件 SHA-256 与发布明文清单一致。Ubuntu 26.10 用 HTTP Range 从原版 ISO 读取 EFI、GRUB、内核和 initrd，同时保留官方 netboot 包作为对照；记录发布者的 ISO 哈希和样本文件哈希，整件 ISO 哈希未作本地复算。原始介质均未编辑。Ubuntu-ports、Debian pool 与 Fedora 官方 RPM 的配置归档记录实测 SHA-256。

| 原版介质 | 启动入口与内核 | PCIe / USB / NVMe / MMC | Ethernet / 显示 |
| --- | --- | --- | --- |
| [Debian 13.8 Stable arm64 netinst](https://www.debian.org/releases/stable/debian-installer/index) | AArch64 shim → GRUB → `6.12.117+deb13-arm64`，相同版本 ISO 内 `linux-image` 的配置 | Rockchip DWC PCIe built-in；文字与图形初始 initrd 都有 Naneng、NVMe、DWC3、xHCI、USB Mass Storage、DW-MMC Rockchip、SDHCI | dwmac-rk/Realtek 在 ISO 的匹配版本 NIC udebs，可在安装器加载介质模块后取得，早期 initrd 无这两个驱动；`FB_EFI=y`，Rockchip DRM 为模块 |
| [Debian Testing Forky arm64 netinst](https://cdimage.debian.org/cdimage/weekly-builds/arm64/iso-cd/) 20261207-0646 | AArch64 shim → GRUB → **安装器 7.3.7+deb14-arm64**；镜像普通软件包池内目标内核为 7.3.6-1。安装器配置取自 Debian 官方同版本 7.3.7 `linux-base` 包 | PCIe built-in；从对应 7.3.7 initrd 查到同一组模块，DWC3 Generic Platform 也在其中 | 7.3.7 NIC udebs 含 dwmac-rk/Realtek，早期 initrd 尚未装入；`FB_EFI=y`，Rockchip DRM 为模块 |
| [Ubuntu Server 26.04.1 LTS arm64](https://cdimage.ubuntu.com/ubuntu/releases/26.04/release/) | AArch64 shim → GRUB → Casper `7.0.0-30-generic`。initrd 模块目录、官方 manifest 和 Ubuntu-ports `linux-modules` 配置一致 | PCIe、xHCI 核心 built-in；initrd 有 DWC3 Generic Platform、xHCI platform、USB storage、两个 Rockchip PHY、NVMe、MMC | 初始 initrd 有 dwmac-rk/Realtek；simpledrm built-in，Rockchip DRM 为模块 |
| [Ubuntu Server 26.10 arm64](https://cdimage.ubuntu.com/ubuntu/releases/26.10/release/) | 实际 ISO 区间读取的 AArch64 shim → GRUB → Casper `7.3.0-9-generic`。独立官方 netboot 包另外归档 | 对原版 ISO 区间读出的 initrd 检查，同 LTS 的关键模块已存在；PCIe / xHCI 核心 built-in | 初始 initrd 有 dwmac-rk/Realtek，simpledrm built-in，Rockchip DRM 为模块 |
| [Fedora Server 45-1.4 aarch64 netinst](https://fedoraproject.org/server/download/) | AArch64 shim → GRUB → Anaconda，`7.2.11-300.fc45.aarch64`。配置来自同版 Fedora `kernel-core` RPM，initrd 模块目录一致；GRUB 所用 stage2 label 与 ISO 卷标一致 | PCIe、xHCI 核心 built-in；实际 initrd 有 Naneng、DWC3 Generic Platform、xHCI platform、USB storage、NVMe、DW-MMC、SDHCI | 初始 initrd 有 dwmac-rk/Realtek；simpledrm、FB_EFI built-in，Rockchip DRM 为模块 |

五份检查过的 ISO 都有 `/EFI/BOOT/BOOTAA64.EFI`（ISO 目录大小写可能不同，实文件为 ARM64 PE），默认安装菜单从发行版自己的路径加载内核和 initrd。菜单文件里没有 M6 专用 `devicetree` 加载指令。Linux ARM64 EFI stub 的 `drivers/firmware/efi/libstub/fdt.c` 从 `DEVICE_TREE_GUID` 查找前一阶段给定的树，然后建立供内核使用的副本与 `/chosen` 参数。已检查内核配置都启用 `EFI_STUB`。GRUB 仍可能复制或改写 FDT，物理验收需核对 loader 入口 FDT 与内核实际运行 FDT。没有从离线菜单推导本板已能启动。

## 安装后的引导项

- Debian 两份 ISO 的 `grub-installer` udeb（1.212/1.216）源码归档和脚本检查证实它有更新 NVRAM 和额外 EFI fallback 的独立选项。常规 UEFI 安装准备目标 ESP，并按安装器选择更新引导项；ARM EBBR 情形已有通用的 `--no-nvram`、`--force-extra-removable` 处理。Phase 1B 首轮保留原版默认交互，记录实际选项、ESP 内容和冷启动表现。
- Ubuntu Subiquity/Curtin 在安装目标 ESP 设置 GRUB，Curtin 默认允许 NVRAM 更新和 BootOrder 重排。介质上的 BOOTAA64 文件只验证安装介质入口，安装后的默认项和目标 ESP fallback 文件必须分别回读。[Curtin 配置](https://curtin.readthedocs.io/en/stable/topics/config.html)
- Fedora Server 用 Anaconda 安装 UEFI 引导器，标准路径掌管 ESP 内容及启动顺序。Phase 1B 记录其安装日志、实际入口和 BootOrder，以及冷启动是否保留。[Anaconda GRUB2 模块](https://github.com/rhinstaller/anaconda/blob/main/pyanaconda/modules/storage/bootloader/grub2.py)

## 优先级与缺口

早期驱动已合入、启用、放入 initrd、由 FDT 描述、由固件正确初始化交接是五个独立判据。上表验证了介质、内核配置和模块的前三层，板树证据在 [设备树审计](DEVICETREE.md)。Phase 1B 优先用 Ubuntu LTS/Fedora 验证早期有线，以及 Debian Testing 验证较新内核和 d-i 模块加载。Debian Stable 用于确定较老内核边界。即便块设备模块齐全，6.12 对新主线显示/PHY 等 binding 的支持仍需以探测日志确认；先用 UART 或 GOP 作诊断对照。Debian Testing 安装后的内核可能与安装器不同，也要单独验证。运行时变量跨重启仍是共同风险，参见 [Boot 路径](BOOT.md)。

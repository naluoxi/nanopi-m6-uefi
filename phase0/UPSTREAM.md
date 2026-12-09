# 上游与依赖决策

选择 [edk2-porting/edk2-rk3588 v1.1](https://github.com/edk2-porting/edk2-rk3588/releases/tag/v1.1)，`6a682c0ef3ed74feb8b0d98f1c2aa771ddfbae18`。该标签是调查时最新正式发行版，包含直接可构建的 `nanopi-m6` 和本板先前运行过的发布件。它包含 v1.0.1 之后的 ext4、改进 DT override 和 PCIe 修复。Fork 为 [naluoxi/nanopi-m6-uefi](https://github.com/naluoxi/nanopi-m6-uefi)，保留公共 Fork 关系和上游历史，`origin` 指向 Fork，`upstream` 指向原仓库，`phase0/baseline` 从 v1.1 派生。Fork 名强调独立维护的 M6 目标，阶段分支让文档与本地工具有自己的提交序列。

调查时 [master](https://github.com/edk2-porting/edk2-rk3588/compare/v1.1...2f3f8265590f77901ac6a1af5c963f957a844158) 在 v1.1 之后 27 个提交（`2f3f8265590f77901ac6a1af5c963f957a844158`）。后续更新涉及 EDK2、TF-A、rkbin、v7.2 DT 方案、默认 PXE/HTTP 策略，以及 DP、SPI、PCIe。它值得作为 Phase 1 参考，但本板在该开发快照上的启动与安装暂无证据。友善电子 U-Boot/BSP 有板级初始化和原厂起机证据，适合作硬件事实和恢复对照。TianoCore 通用 EDK2 提供核心服务，仍需另做 Rockchip BootROM/SPL、板级初始化和打包集成。此基线保持已有真正的目标板变体和发行件，后续把本板工作留在平台包，并单独审查同步上游的差异。

| Gitlink | 固定提交 |
| --- | --- |
| edk2 | `fbe0805b2091393406952e84724188f8c1941837`，与 `edk2-stable202502` 同提交 |
| edk2-platforms | `b1be341ee6f9ffde833779cf129660e510b8eb61` |
| edk2-non-osi | `ea2040c2d4e2200557e87b9f9fbd4f8fb7a2b6e8` |
| arm-trusted-firmware | `d5c68fd928586f4152a3402dfdd9a6ae6e39e392`，WoR 的 RK3588 分支，目标 `rk3588_reference_pmic` |
| devicetree/mainline/upstream | `0449e8973a84b92f615badc9ebcce97ca0a6bd30`，v6.15-rc1-dts |
| misc/rkbin | `7c35e21a8529b3758d1f051d1a5dc62aae934b2b` |

完整递归 gitlink 见 [锁定清单](submodules.lock)。上游 `.gitmodules` 指定直接依赖来源，各级 Git 元数据随离线输入存档。构建默认从源码编译 TF-A BL31。DDR 由 `RK3588MINIALL.ini` 选取 LPDDR4 2112 MHz / LPDDR5 2400 MHz v1.18，BL32 从 `RK3588TRUST.ini` 选取 v1.17。该 INI 还列出 rkbin BL31 v1.47，默认源码构建路径使用自行构建的 BL31。使用仓库 SPL v1.12 是上游因 v1.13 的 SD 问题作出的选择。Rockchip 版 `mkimage` 与 SPL DTB 随上游源码。启动用 FIT DTB 与 OS 用 FDT 分属不同阶段。

EDK2 主体为 BSD-2-Clause-Patent，移植文件中的 GPL-2.0 和各第三方目录的原始许可证继续适用。rkbin 的 `LICENSE` 按二进制来源适用，其中开源来源组件及二进制 EDK2 第三方驱动需各按自身许可核查。DDR 与 BL32 是固定输入，Phase 0 不声称可从源码重建。独立公开发行前应按组件核对 Rockchip、Realtek 及平台 Logo 的再分发条件和应附通知。当前产物仅本地归档。

上游 [#296](https://github.com/edk2-porting/edk2-rk3588/issues/296) 指出 M6 ACPI DSDT 引入 GMAC0。v1.1 的 `Dsdt.asl` 也存在该引用，而 `NanoPi-M6.dsc` 和 `RockchipPlatformLib.c` 配置的是 GMAC1。这是明确的源码差异，ACPI 模式有线网络的实际影响待硬件验收。

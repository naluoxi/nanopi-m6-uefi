# Phase 0 验收记录

## 交接与工程基线

历史和补充归档通过存放位置复核，共 16,554 项，含 16,538 个普通文件和 16 个归档树内部链接，账面 1,206,279,781 B。原始 TSV 96/96 项、证据 SHA256SUMS 16/16 项一致。原文件未被迁移。索引在 [ARCHIVE.md](ARCHIVE.md)，含原路径映射、补充来源和排除项。

旧 TF 前缀、原位置及物理尾部 GPT、原厂 U-Boot/IDB 与资源分区、EDK2 发布件、Debian 内核包、重建 ESP、BSP 引导文件、DTS 和构建历史均已归档。缺口为完整 TF/NVMe 镜像及已启动过的改版 BSP U-Boot 精确源码。旧卡完整读取中断残件和远端 map 已留存。更多限制见 [DEVICE.md](DEVICE.md)。

Fork、发布版选择、依赖与许可证在 [UPSTREAM.md](UPSTREAM.md)。工作目录的固件源码、平台配置和 Gitlinks 均保持 v1.1 基线。项目新增文档、验证工具及忽略规则。本地提交留在 `phase0/baseline`。

## PVE 环境修复

CT 直连 GitHub 遇到 TLS 超时，改为 Mac 按固定 gitlinks 获取后导入经校验的源码归档。用户提供的代理通过 GitHub Git HTTP 入口探测。初次解包补装 zstd，通过修正容器工作树所有权避免触发 Git 的 dubious ownership。首次 BaseTools 自检报缺少 `python` 命令，补装 `python-is-python3` 后从干净源码重跑。另一轮在全局 `MAKEFLAGS=-j2` 下遇到 TlsAuthConfigDxe 的 `.offset` 依赖在 `DEBUG/*.efi` 就绪前被调度，移除此环境设置重跑。上述均属构建环境调整，依赖 Gitlinks 和固件文件无需修补。PVE 已有 VM 与 LXC 的运行/停止状态与检查前一致。

## 文档

- [项目设计与路线](PROJECT.md)
- [上游选型与固定依赖](UPSTREAM.md)
- [板卡状态与恢复条件](DEVICE.md)
- [固件架构与复用矩阵](ARCHITECTURE.md)
- [固件镜像布局](LAYOUT.md)
- [离线构建与复现](BUILD.md)
- [私有档案索引](ARCHIVE.md)

## 固件构建和归档位置

原版目标为 `NanoPi-M6.dsc`、`RELEASE_GCC`、AARCH64。构建 A 全流程退出码 0，耗时 5 分 52.53 秒，EDK2 自带 BaseTools 303 项测试通过。镜像、FIT、BL33 FV、BL31 ELF、IDB 及 FD 均保存在 `.local/artifacts/phase0/build-a/`，同级 `SHA256SUMS` 可复核。A 实测与上游 v1.1 发布件的 GPT、IDB、FIT 边界和各子镜像长度一致。发布件使用自身的工具链与默认密钥构建参数。

| 产物 | 字节 | SHA-256 |
| --- | ---: | --- |
| `.local/artifacts/phase0/build-a/nanopi-m6_UEFI_Release_v1.1.img` | 6,915,584 | `9658d34ed955b25ce6c84ea3b237337fb73e149c1529e941aa34010c9f0230e7` |
| `.local/artifacts/phase0/build-b/nanopi-m6_UEFI_Release_v1.1.img` | 6,915,584 | `df8d77d9fa8ea9cbde4b0943f7828378b065f0058df62e4457932ffcb23b33d7` |

构建 B 从同一份校验过的源码包独立解包，清单和 Debian 包版本与 A 一致。全流程退出码 0，耗时 6 分 08.72 秒，同样通过 BaseTools 303 项测试。两份镜像均通过 Mac 端 SHA-256、GPT CRC、FIT 节点和各子件散列、BL33 FV 校验、变量区边界检查。回读镜像的 IDB、FIT、BL33 分别与本地归档的独立构建输出逐字节一致。PVE 上用各自的 BaseTools VolInfo 解析外层 BL33 和内部 FVMAIN，模块解析输出已存档。

## 可复现性结论

**同一环境的两次干净构建均成功，最终镜像未达到字节级一致。** A/B 的 GPT、IDB、OP-TEE、SPL DTB、BL31 的 PMU 段及变量区几何一致。可观测差异在 FIT 时间戳、BL31 主段和压缩 EDK2 固件卷。BL31 主段仅 4 个字节不同，内存中以相同字符串替代两个时间后完全一致。RealTimeClock EFI 模块还含各自 checkout 的绝对 CodeView 路径。其 `Pcf8563RealTimeClockLib.inf` 默认用当前 epoch，`PeilessSec.c` 也使用编译器日期/时间宏。除已定位的输入外，压缩 FV 差异未逐模块穷举。进一步追求字节级复现，可以固定 `SOURCE_DATE_EPOCH` 和构建路径，再验证 RTC 回退时间与最终 SHA-256；这两个默认参数构建未改变时间输入。

证据见 `.local/artifacts/phase0/comparison.txt`、`non-determinism.txt`、`build-a/`、`build-b/` 以及 `v1.1-source.tar.zst` 与 `source-archive.sha256`。本地源码归档 SHA-256 为 `df09121ad967b96e9e0ed36616d368c6758bde33ef48c1d69c423fe46870f329`。

Phase 0 最终只读检查时间为北京时间 2026-12-09 19:45。内核、NVMe 根分区、BootCurrent、BootOrder 和 SSH/Docker/USB gadget 与开始检查一致，启动时间仍为 12 月 7 日 19:12。新固件留在离线产物目录，实机启动链无变更。Phase 1 待验收后另行开启。

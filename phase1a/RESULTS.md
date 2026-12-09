# Phase 1A 离线验收

## 固件与构建

- Phase 0 基线为 `28727ce7`，本地分支 `phase1a/mainline-fdt`。实际构建的固件提交为 `0bac60d431efae863d4b29d3b371669e39898ac9`。测试与文档在其后的提交中。上游 v1.1 与 42 项递归 gitlink 保持固定。
- 独立构建容器使用 Phase 0 归档的 v1.1 源码及本阶段增量 Git bundle。首次构建因 Mainline INF 缺少 MdePkg 使 DTCPP 预包含的 `AutoGen.h` 找不到 `Base.h`，采用上游的包声明后清理 workspace 并完成 RELEASE。Phase 1A 安装的测试工具触发 Debian 同系列 Python 安全包更新，GCC、Binutils、固件依赖 gitlinks 保持锁定；CT 包清单随产物归档。
- 精确构建命令为 `export LC_ALL=C TZ=UTC; unset MAKEFLAGS MFLAGS; /usr/bin/time -v ./build.sh --device nanopi-m6 --release RELEASE`。构建实耗 **5:44.56**，退出 0，EDK2 BaseTools **303 项通过**。
- 固件 `.local/artifacts/phase1a/firmware/nanopi-m6-v1-phase1a-release.img` 为 **6,915,584 B**，SHA-256 `38935be4436599e69dd1c4f9a0785fb9ed3a103829110aeabcffd0e97b2738a6`。
- Mainline DTB `.local/artifacts/phase1a/firmware/mainline-embedded.dtb` 为 **170,953 B**，SHA-256 `ad46039a55a63f50bd0cf6da264856fb6c6b6bc924848bfa83ed7375baccf592`。从 FVMAIN 按实际 GUID 提取，等同 EDK2 输出和独立编译结果；Vendor RAW 与 v1.1 二进制逐字节相同。

## 验证结果

| 检查 | 结论 |
| --- | --- |
| DTS 独立编译和反编译 | CPP＋DTC `-@` 通过，Mainline 日志为空，与 EDK2 产物逐字节匹配 |
| DT Schema | 构建容器使用 dtschema 2026.9，对固定 Linux v7.4-rc6 的 `Documentation/devicetree/bindings/` 执行 `dt-validate -s`，退出 0、无诊断。Pip 依赖锁保存为 `dtschema-requirements.txt` |
| V1 关键节点 | 精确 compatible，UART，默认无硬编码 bootargs，两个启用的 PCIe 对应不同板级 reg，USB Host、MMC 总线宽、GMAC1 和 V1 RT5616 均通过 |
| FDT 选择、边界及发布 | 编译实际 C 函数，使用真实 DTB 和 libfdt，在宿主 mock 服务验证区分两种 GUID、关闭 FDT、拒绝截断 DTB、分配和安装失败、ACPI reclaim 内存及 gFdtTableGuid 安装 |
| 装卷与镜像检查 | EDK2 VolInfo 从最终 BL33 解压列出两份 DTB FFS、FdtPlatformDxe、XhciDxe、UsbMassStorageDxe、NvmExpressDxe、PartitionDxe 与 BDS；静态解析两份 RAW、核实最终镜像的 BL33 与独立输出一致 |
| Phase 0 结构差异 | GPT、IDB、SPL DTB、BL32、BL31 PMU 段字节保持一致。BL33 变化为本次构建，BL31 主段重编并内含新时间。FIT 子件起点和长度不变。变量区仍声明为 `0x7c0000–0x7effff` 且没有写入镜像 |
| 实机状态 | 仅采集运行 FDT 和状态。北京时间 20:10 核对 Debian 7.3.4、原 NVMe 根分区、BootCurrent=0003 和原启动时间。实机启动链、ESP、EFI 变量和网络未变更。无 QEMU 或 M6 新固件启动证据 |

完整构建日志、包依赖、镜像结构比较、源 bundle、双 RAW 和反编译结果保存在 `.local/artifacts/phase1a/firmware/`。系统层验证由 [官方安装介质矩阵](INSTALLERS.md) 和 [Phase 1B 验收](PHASE1B.md) 接续。进入下一阶段前先在备用 TF 和隔离 NVMe 上做固件 FDT 交付及未改 ISO 的验收，再决定是否需要上游驱动兼容修复或启动变量阶段的进一步工作。

## 从锁定基线重新构建

将 Phase 0 的 `v1.1-source.tar.zst`、`source-archive.sha256` 与 Phase 1A 的 `final-source.bundle` 放在 the build container 的同一目录。以下从一份新工作树构建（使用新目录名避免覆盖已归档结果）。

```sh
sha256sum -c source-archive.sha256
mkdir phase1a-rebuild
tar --no-same-owner --warning=no-unknown-keyword --zstd -xf v1.1-source.tar.zst -C phase1a-rebuild
cd phase1a-rebuild
git fetch ../final-source.bundle HEAD
git switch --detach FETCH_HEAD
test "$(git rev-parse HEAD)" = 0bac60d431efae863d4b29d3b371669e39898ac9
export LC_ALL=C TZ=UTC
unset MAKEFLAGS MFLAGS
/usr/bin/time -v ./build.sh --device nanopi-m6 --release RELEASE
```

最终打包文件为新工作树内的 `RK3588_NOR_FLASH.img`。Phase 0 已测得上游默认构建时间及绝对路径会影响 SHA-256；重建验收采用镜像结构、目标和 DTB 比较。

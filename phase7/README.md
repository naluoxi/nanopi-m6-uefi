# Phase 7 · M6 V1 更新和恢复

## 7.0 TF 救援

卡有两种状态。日常用 park，SD 的 GPT 和文件系统完整，eMMC 提供 EDK2，按 F12 选 SD / TF。arm 时卡本身也有 IDB、SPL 和已知可用 FIT。实测本板在 eMMC 有效时仍优先执行了这张卡的旧版 EDK2。用完请关机取卡或恢复 park。不能由版本号反推出 BootROM 先读哪个介质，也没有模拟 eMMC 电气故障。

在隔离 Debian arm64 构建机上使用 Recovery Desktop 输出、匹配的基准 RELEASE 和签名包、Phase 7 NanoPiRecoveryBoot.efi、个人授权公钥。需要 util-linux、fdisk、mtools、grub-efi-arm64-bin、grub-common、openssh-client、squashfs-tools、Python 3、OpenSSL。参数二是目标 SD 实际 512 字节扇区总数。

```sh
sudo bash phase7/make-tf.sh tf.raw "$sectors" "$live" "$reference" "$dispatcher" "$golden" "$pubkey"
```

输出新稀疏文件，默认 arm。GPT p1 从 2048 开始，占 16384 扇区，p2 ESP 从 65536 开始，占 2097152 扇区。主备 GPT 分处磁盘两端。写卡前独立确认 SD 类型、CID、容量、无挂载/映射及原数据备份。已验证只传前 1056 MiB 和最后 33 扇区，再直接读回两段并验证 GPT。禁止向 eMMC 写整卡镜像。TF 的 BOOTAA64.EFI 按自身设备与专用分区 GUID 启动 Rescue.efi，使用 Recovery FDT 协议和本卡 live-media。不能当作通用 PC 救援卡。

从另一介质运行 Linux，先将脚本和基准镜像复制到 RAM，再卸载 TF。用独立保管的哈希验证原始镜像。仅同款救援 SD、相同 CID、未挂载和匹配的初始状态可以转换。

```sh
bash phase7/tf-mode park "$sd_cid" "$reference" "$trusted_sha"
bash phase7/tf-mode arm "$sd_cid" "$reference" "$trusted_sha"
```

每次只执行所需方向。范围为 [32768, 6915584)，不包含 GPT、变量区或 ESP。若板子已无法开机，需在外部读卡器重新启用。普通 USB 读卡器不一定暴露 SD CID，不能直接运行依赖 mmcblk 的工具。建议单独保存已启用的救援卡或原始卡镜像。禁止在运行中的 TF 根介质上切换。

## 7.1 签名包

M6FW v1 包含 256 字节签名输入、256 字节 RSA-2048 PKCS#1 v1.5 SHA-256 签名以及 5245440 字节载荷。头部采用小端布局，包含板型、版本、目标偏移、长度、Git 版本、载荷和两个不可变区域的哈希。只接受锁定的 FIT 布局，除时间戳和 BL33 哈希外头部固定，复算 BL33 摘要。签名私钥须保存在构建树外或受保护的本地忽略目录，不随卡、固件和源码交付。update.pem 是验签公钥。自有构建更换公钥后用 key-header.py 重新生成 Setup/UpdateKey.h，重建固件并通过独立可信方式部署新信任根。签名前另行复核发布来源和镜像校验值。

```sh
python3 phase7/m6fw.py "$release" update.m6fw --sign "$private" --revision "$revision"
python3 phase7/m6fw.py "$reference" update.m6fw
python3 -B phase7/test_update.py "$reference" update.m6fw
```

允许人工降级以便救援。此签名保护更新入口，未启用整机 Secure Boot，不保证抵抗能改写裸盘或救援介质的攻击者。

## 7.2 Setup 更新

Tools → Firmware Update Utility，选择可写 USB 或 TF 上的 .m6fw。只允许唯一的固件启动设备为 eMMC 且符合已验收 32GB 布局。先校验签名、容量、主 GPT 校验和、四个分区边界、IDB 与 FIT 后部，再提示确认。相同版本按内容跳过。更新前回读核对源卷上 M6-*.fit 备份。备份是原始片段，不能绕过签名当更新包。只写 [1051136,6294016) 后写 [1048576,1051136)，逐段 flush、回读。错误时尝试恢复内存中的旧片段。重启后另用 Recovery 直接读取核实。

## 7.3 灾难回退

build.sh 选择 rk3588_spl_v1.12.bin。二进制有 slot 和 FIT 搜索字符串，但本项目只打包一个 FIT，且变量区位于同一 uboot 分区内。没有可证明的原子切换或自动双 FIT 回滚。在写入期间切断电源仍可能无法开机。

1. 优先从已 arm 的 TF 启动已知可用版本，再从 F12 选卡的 ESP。确认 /run/live/medium 在卡上、eMMC 空闲、CID 和 GPT 正确、生产 NVMe 未挂载。
2. 在可信 TF 救援环境运行以下命令。备份输出应在独立的可写介质，不能使用待恢复盘。工具会独占打开目标，仅修复 FIT 头和 BL33。完成后绕过缓存独立读回，与已验签包从字节 512 开始的部分比较。

   ```sh
   python3 /run/live/medium/phase7/m6fw.py - /run/live/medium/golden.m6fw \
     --restore-cid "$emmc_cid" --backup "$external/old.fit"
   ```

3. 正常关机，移除或 park TF，再冷启动核对版本。原始基准 7cffaaa2 没有 Setup 更新工具，升级需再次通过 TF 救援。
4. 若无有效 SPL、IDB 或不可变区已损坏，停止普通更新。按 HIL.1 记录使用 MASK、蓝色下载口和匹配的官方 RAM Loader，先枚举和比对容量、GPT 与存储抽样。未经重新确认不得进行原始写入。未验证破坏引导后的 MaskROM 写回。

## 7.4 Recovery

保留 A 的 Recovery.efi 和 /live。独立构建 B，使用相同分区上的 RecoveryB.efi 和 /live-b。可将签名步骤移至另一台可信主机。

```sh
bash phase7/make-slot.sh build "$bundle" "$live" desktop
bash phase7/make-slot.sh sign "$bundle" "$private"
```

在 TF 救援下从受信任的脚本目录运行。bundle 含 RecoveryB.efi、filesystem.squashfs 和 slot.sig，签名覆盖两个文件摘要及固定的 B 槽标识。仅继承本地授权层，不修改 A。

```sh
bash recovery-slot status "$emmc_cid"
bash recovery-slot stage "$emmc_cid" "$bundle"
bash recovery-slot activate "$emmc_cid" "$bundle"
# 如需返回原版
bash recovery-slot rollback "$emmc_cid"
```

分两次执行以便重新挂载验证。激活标记最后写入。F11 在标记缺失、格式错误或 B 加载器摘要不符时使用 A。根镜像在部署时验证，Linux 启动后失败需要人工回退。A 为固定基线，升级 B 前先回到 A。两个槽共享 ESP 和 ext4，无法隔离整个分区损坏。

## 7.5 Capsule、FMP、ESRT 与 fwupd

现有 FV 包含 CapsuleRuntimeDxe，平台库绑定 DxeCapsuleLibNull，未发布板级 FMP 更新目标，实机未看到 ESRT。不能以存在运行时入口代表 fwupd 能更新。跨重启投递还需要可信暂存、持久更新指示和结果、版本策略及断电恢复。当前 Runtime Boot 兼容机制不持久保存 OsIndications。后续若实现，应先定义板级 FMP、状态记录和受信任的本地更新路径，再发布 ESRT 和验证 fwupd。当前不声明支持，也不改动 BL31。

## 2026-12-15 实机记录

- TF 启动链对照为 7cffaaa2，eMMC 从基准通过 TF 恢复工具写至 8f44ff59，再从 Setup 选择 TF 上的 5d5838b1。独立读回确认。最终 RELEASE 6915584 字节，SHA-256 为 `e7fc1e945472c000b1f4f8c9eafda7d52d95626df91f2cfcca3d914a16413912`。
- 最终 Setup 通过 PicoKVM 只读 USB 虚拟盘验证签名失败、相同版本跳过、回退确认及取消。没有验证实体可写 USB 的完整写入流程。
- F11 实测 B 和回退 A 的 loop 来源。两槽使用同一已验收 Desktop 根镜像，验证的是路径隔离与切换。
- 未破坏 eMMC 或做写入中断电试验。未证明无 eMMC 时从 BootROM 到救援系统的全链路。
- 日常 park 模式在插座关开后自动启动 eMMC 新版与生产 Debian。BootCurrent、BootOrder 和启动文件检查通过。SMART Unsafe Shutdowns 保持 191。插座状态、HDMI、网络和启动 ID 均已复核，未测量每一条电源轨。
- 收尾时已重新启用 TF 引导区并直接读回验证，随后正常关机并关闭插座。此卡按独立救援介质保管。下次正常上电前请确认已取出。

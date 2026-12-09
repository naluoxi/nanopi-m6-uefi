# NanoPi M6 v1.1 镜像布局

核对依据为 `misc/rk3588_spi_nor_gpt.img`、`misc/uefi_rk3588.its`、`build.sh`、`edk2-rockchip/Silicon/Rockchip/RK3588/RK3588.fdf` 和 [离线解析器](tools/inspect-image.py)。

| 磁盘偏移 | 内容 |
| --- | --- |
| `0x000000–0x0043ff` | 保护 MBR、主 GPT 头和分区数组。GPT 保留区从 LBA 2048 到 18431 |
| `0x008000`（LBA 64） | Rockchip IDB，起始 `RKNS`，由 DDR 和 SPL 组成 |
| `0x100000`（LBA 2048） | FIT 头及扇区对齐的外部数据。子镜像为 BL33 EDK2 FV、BL31 段、BL32 OP-TEE、SPL DTB |
| `0x7c0000–0x7effff` | FIT 声明的三块 64 KiB 区。变量存储、FTW working 及 spare 依次排列 |
| TF LBA 524288–1048575 | 历史实机独立 FAT32 ESP，位于现场磁盘布局中 |

`RK3588.fdf` 声明 8 MiB 的 FD 布局，本次 BaseTools 实际生成到最后一个区的末尾 `0x7f0000`，文件为 `NOR_FLASH_IMAGE.fd`。打包时原版脚本的第一个 `dd` 截断到 GPT 输入长度，之后把 IDB 和 FIT 写到指定偏移。最终发布形态是引导前缀，比中间 FD 小，变量区故意留空以保留已有设置，也不包含实机 ESP、用户系统、磁盘物理末尾的备份 GPT。FIT 的 EDK2 RAM load 地址 `0x00200000` 和 5 MiB FV 长度与 FIT 中实际的磁盘 payload 偏移分别核对。FIT 另有声明的签名节点，解析器校验子件散列和边界，实际镜像信任与启动验证须单独验收。

解析方式如下。

```sh
python3 phase0/tools/inspect-image.py .local/artifacts/phase0/build-a/nanopi-m6_UEFI_Release_v1.1.img
```

校验主 GPT CRC、IDB marker、FIT 目标和 payload 几何及 SHA-256、BL33 固件卷签名和变量区边界。上游 v1.1 发布件也按同样规则验证，解析在 `.local/manifests/upstream-release-layout.json`。

# Phase 0 构建与复现

基线是上游 `v1.1`，提交 `6a682c0ef3ed74feb8b0d98f1c2aa771ddfbae18`，目标 `nanopi-m6`，AArch64 GCC Release。从未改动的基线运行原版 `build.sh`。默认 open TF-A=1，无附加 EDK2 功能参数。上游发布工作流另传 Secure Boot 默认密钥参数且生成一次性公钥。本地 baseline profile 使用默认参数、不下载或生成发布工作流的信任库，所以发布件对比以结构和组件来源为准。

## PVE 环境

基线在独立的 Debian 13 amd64 非特权构建容器中生成。以下命令从自选的构建工作目录运行。

CT 内的包安装命令如下。实测 GCC 14.2.0，交叉 Binutils 2.44，Python 3.13.5，Make 4.4.1，DTC 1.7.2，iASL 20250404，OpenSSL 3.5.10。Debian 包的完整版本和编译工具输出保留在 `packages.tsv` 及 `tools.txt`。

```sh
apt-get update
apt-get install -y --no-install-recommends \
  acpica-tools binutils-aarch64-linux-gnu build-essential ca-certificates \
  device-tree-compiler gettext git gcc-aarch64-linux-gnu libc6-dev-arm64-cross \
  python3 python-is-python3 python3-pyelftools uuid-dev libssl-dev openssl u-boot-tools curl file time zstd
```

## 准备固定源码

可直接使用 `.local/artifacts/phase0/v1.1-source.tar.zst` 和同级 `source-archive.sha256`。它包含完整递归 checkout、选定提交对象和 Git 元数据。GNU tar 解包时使用 `--no-same-owner`，避免保留 Mac UID；忽略当前存档中 GNU tar 不识别的 Apple provenance 扩展头。第一次尝试 CT 直连 GitHub 在 TLS 阶段中断。实际构建输入由 Mac 按 42 项递归 gitlink 获取，经 SHA-256 传入 PVE。此准备方式把 GitHub 网络变化与编译分开。

作为联网重取的入口，可以从上游直接检出：

```sh
git clone --branch v1.1 https://github.com/edk2-porting/edk2-rk3588.git v1.1
git -C v1.1 submodule update --init --recursive --depth 1 --jobs 3
git -C v1.1 submodule status --recursive
```

按构建环境规定配置联网方式。比较递归 Git 状态与 [提交清单](submodules.lock)，使用 detached 的准确提交。历史归档的依赖状态与完整构建输入分开保存。

## 离线构建

将源码归档、SHA 文件和 [build-baseline.sh](tools/build-baseline.sh) 放在同一个构建工作目录。运行环境需要 GNU tar 和 zstd。

```sh
sha256sum -c source-archive.sha256
mkdir -p builds evidence
mkdir builds/build-a builds/build-b
tar --no-same-owner --warning=no-unknown-keyword --zstd -xf v1.1-source.tar.zst -C builds/build-a
tar --no-same-owner --warning=no-unknown-keyword --zstd -xf v1.1-source.tar.zst -C builds/build-b
bash build-baseline.sh builds/build-a evidence/build-a
bash build-baseline.sh builds/build-b evidence/build-b
```

脚本在每份全新 checkout 执行 `LC_ALL=C TZ=UTC ./build.sh --device nanopi-m6 --release RELEASE`。脚本清除继承的 `MAKEFLAGS` 和 `MFLAGS`，保留 EDK2 `build -n 0` 自己的模块级并行。x86_64 下上游会设置 `CROSS_COMPILE=aarch64-linux-gnu-` 和 `GCC_AARCH64_PREFIX`，源树内编译 TF-A、主机 BaseTools，调用 EDK2 AARCH64/GCC/NanoPi-M6.dsc 生成 FV，最后用原版 Rockchip mkimage 和上游固定布局生成镜像。产物同时保留原始 FD、BL33 FV、BL31 ELF、FIT、IDB、构建日志和指纹。

使用 [镜像布局与验证](LAYOUT.md) 检查双方的最终镜像。一次成功建包验证编译和静态布局；独立重复建包可验证可重复操作，SHA 完全一致才确认字节复现。普通 QEMU virt 无 M6 BootROM、DDR、PHY、SPL 或真实 MMC 生命周期，Phase 0 的证据限定为离线构建和镜像验证。实机结果仍来自之前的上游发布件及本次只读状态检查。

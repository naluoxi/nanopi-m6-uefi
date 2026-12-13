# Build NanoPi System Recovery

Use a Git checkout containing Phase 4A.1 and reserve local storage for the build cache and output. Start with roughly 25 GiB of free host space for one profile and allow more when retaining several runs. The Mac virtual disk has a 40 GiB logical capacity and grows as used. This build is independent of the EDK2 firmware and requires access to official Debian package archives.

## Apple Silicon Mac

Install Homebrew and QEMU. The builder uses macOS `hdiutil`, `curl`, `shasum`, OpenSSH and the firmware files distributed with Homebrew QEMU.

```sh
brew install qemu
bash recovery/build.sh --profile desktop --output .local/recovery-build --clean
```

The entry point downloads the official Debian 13 ARM64 GenericCloud image and its SHA-512 list over HTTPS. It checks the image before creating the dynamically allocated QCOW2 overlay. It generates a private per-run SSH key and a NoCloud seed, starts an isolated ARM64 HVF guest, waits for Cloud-init, copies the committed `recovery/` tree, and installs the Debian build dependencies. After building it returns and verifies the checksummed media on the host. The process shuts down the guest and removes the per-run key and seed. SSH is forwarded only on loopback. Mac builds default to four vCPUs and 4 GiB RAM. `RECOVERY_BUILDER_CPUS`, `RECOVERY_BUILDER_MB` and `RECOVERY_BUILDER_PORT` can override the defaults. [Official Debian Cloud Images](https://cloudfront.debian.net/cdimage/cloud/) · [NoCloud seed format](https://docs.cloud-init.io/en/latest/reference/datasources/nocloud.html)

## Native Debian ARM64 Linux

Use Debian 13 on a native ARM64 host or VM where root can bind-mount `/dev`, `/proc` and `/sys` into the build root. This path needs neither the Cloud Image nor Cloud-init.

```sh
sudo bash recovery/build/install-deps.sh
bash recovery/build.sh --profile core --output .local/recovery-build --clean
```

The entry point runs the native packaging steps as root, using `sudo` from a normal account. As root, invoke the dependency installer directly with `bash`. The native steps use mmdebstrap, Debian APT, initramfs-tools, SquashFS tools, GRUB ARM64 EFI, xorriso, mtools, GPT and ext4 tools, and zstd. The actual versions used are written to each run's `build-deps.tsv`.

## Profiles, caches and archives

| Parameter | Behavior |
| --- | --- |
| `--profile desktop` | Default. Builds the Desktop ISO and eMMC media with XFCE, GParted and a terminal. The installed Recovery still starts in the Linux console. |
| `--profile core` | Builds the Core ISO and eMMC media from the basic rescue packages. |
| Omit `--clean` | Reuse the verified Mac cloud image and QCOW2 under the selected output directory's `cache/`, or the Linux RootFS cache. RootFS caches are separate for each profile and archive selection. |
| `--clean` | Use a private cache in the new run directory. The regular cache and previous results remain available. The Mac path downloads a separate Cloud Image and creates a fresh guest. |
| Omit `--snapshot` | Resolve Recovery packages from the rolling official Debian 13, updates, security and Backports repositories. |
| `--snapshot YYYYMMDDTHHMMSSZ` | Resolve Recovery packages from Debian Snapshot using one timestamp for the Debian and Debian Security archives. The historical `Valid-Until` exception applies only to these sources. APT signature verification stays enabled. |

For example, the following selects the Debian archive state at or immediately before the given UTC timestamp. On Mac, the build appliance and its toolchain still use the official rolling Debian sources. [Debian Snapshot](https://snapshot.debian.org/)

```sh
bash recovery/build.sh --profile core --snapshot 20261210T133000Z \
  --output .local/recovery-snapshot --clean
```

The [accepted Phase 4A package versions](../packages/phase4a/README.md) record what was actually installed. A timestamp fixes the package source state. It does not force the versions from the previous rolling builds. Compare each run's `packages.tsv` for the resolved versions. Filesystem timestamps, IDs and build tools can still affect binary output.

Each invocation prints its `runs/<profile>.*` directory. The directory contains the kernel, initramfs, SquashFS, ISO, compressed ESP and live partitions, the QEMU GPT fixture, an iPXE script, package manifests, `SHA256SUMS`, build timings and logs. The GPT fixture is for emulation. Use the matching ESP and live partition artifacts for the separately authorized [eMMC deployment](DEPLOY.md).

macOS transfers the files from the clean Git commit. The entry point requires committed Recovery inputs so the recorded commit and the selected build inputs agree. Keep output under an ignored directory or outside the checkout.

## MediaTek wireless firmware

Both profiles include Debian's firmware-mediatek from trixie non-free-firmware. Check package redistribution terms before distributing images. Existing rolling caches gain this component during the next root build. The builder checks the Bluetooth RAM code, Wi-Fi patch and WM firmware for MT7922. Snapshot dates must also provide these files. The Phase 4A manifests remain historical.

The 6.6 Desktop run used the ARM64 HVF builder and the previously verified Desktop cache. The package diff was firmware-mediatek 20250410-2 alone. The kernel was byte-identical. Only the live SquashFS file was replaced on the board after direct readback, preserving the old inode outside the live image search directory and retaining the local SSH layer. Keep live boot files and kernel modules paired for any future kernel change.

Hardware checks after F11 and Tools launches showed Bluetooth setup completion and a managed Wi-Fi interface without repeated USB resets. The wired SSH path remained operational. No wireless pairing or association was tested. A separate Bluetooth capability warning and missing Mali firmware are outside this change.

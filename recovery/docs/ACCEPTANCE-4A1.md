# Phase 4A.1 build acceptance

The Mac Desktop run started from committed source `cee449ae521b1826589d180fe06678ee0f4b59d0` in a new output directory. It downloaded and verified a fresh official Debian ARM64 cloud image, created a new QCOW2 and NoCloud seed, and rebuilt Recovery with `cache_reused=0`. Previous Phase 4A caches and media remained in their original directory.

```sh
bash recovery/build.sh --profile desktop --clean \
  --output .local/artifacts/phase4a.1/recovery/desktop-cold-verified
```

The end-to-end run took **493 seconds**, including the download, temporary VM setup, dependencies, root build, media creation, transfer, digest checks and VM shutdown. The native root stage took **151 seconds** and media packaging took **10 seconds**. The desktop run used the official rolling Debian sources, kernel `7.3.4+deb13-arm64`, and the same 553 package versions as [the accepted Desktop manifest](../packages/phase4a/desktop.tsv).

| Desktop artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| Live ISO | 576,622,592 | `fedd26782db9d6b0855efb12087fd5330364d727673cc0bb0b2b144cf2176b2d` |
| eMMC ESP, zstd | 61,974,171 | `01b8247f59cf7abc5eecef32fd8c7e62b2b65e52e4a908d93ff55eb3e31bd22e` |
| eMMC live partition, zstd | 453,782,193 | `6cb0b55749dd88bfa9b1f38b43636a3483ef9eba34fbf2446ce4b70edfd153bf` |
| QEMU GPT fixture, zstd | 515,908,516 | `ef02990c8766c9f9b254daa284468eed0fb4a565ad5aee8216122c2e6d92c31f` |

The QEMU/HVF ISO boot reached the local and serial consoles, launched XFCE and GParted on a disposable disk, and returned to the console. The eMMC test used the candidate GPT media and the existing RELEASE EFI launcher. The Tools, F12 and fixture F11 paths all reached the shell without NVMe and preserved BootOrder. The Tools run checked that the default systemd target is `multi-user.target`, then started XFCE with the local virtual keyboard. Missing media returned to the firmware fixture. These are generic virt tests. Physical NanoPi eMMC, native BDS timing and board display remain in the board deployment plan.

Find the image files and complete `SHA256SUMS` under `.local/artifacts/phase4a.1/recovery/desktop-cold-verified/runs/desktop.8XWiEseK/`. ISO and eMMC serial logs, screenshots and test results are under `hvf-desktop-iso/` and `hvf-desktop-emmc/` in that phase's archive.

## Debian Snapshot Core

The Core build reused the verified cloud image and builder but started a separate RootFS cache for `--snapshot 20261210T133000Z`. Recovery APT sources used that timestamp for Debian and Debian Security and retained signature verification. It built ISO and eMMC media in **413 seconds** and reported the same 359 versions as [the accepted Core manifest](../packages/phase4a/core.tsv). The Core ISO SHA-256 was `bb96710207047fb56b46fd9b7c98e0812711c2d5c2c604bd81823dfce7cec130`. HVF boot reached the Linux shell and confirmed the SquashFS, writable RAM OverlayFS and multi-user target.

See the same archive's `core-snapshot-run.log`, `hvf-core-snapshot/` and the nested `runs/core.27LGtY3y/` for the actual APT sources, digests and ISO.

## Cache reuse

A second rolling Desktop run reused the same verified cloud download, the stopped QCOW2 and the Desktop RootFS. It reported `cache_reused=1`, took **93 seconds**, and passed the host-side digest checks. Cold, Snapshot and cached test guests were stopped after their respective runs. The warm evidence is in `desktop-warm-run.log` and the nested `runs/desktop.szKNWBrq/`.

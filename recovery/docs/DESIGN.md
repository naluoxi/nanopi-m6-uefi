# NanoPi System Recovery

Debian 13 ARM64 and the trixie-backports kernel provide an independent Linux environment. SystemRescue informed the package selection. The Core package manifest is [core.txt](../packages/core.txt). It covers GPT and FAT, GNU ddrescue, TestDisk/PhotoRec, partclone, fsarchiver, common file-system utilities, mdadm, LVM2, LUKS, SMART/NVMe/MMC diagnostics, networking, SSH and EFI/chroot repair. Optional XFCE, Xorg, Mesa and GParted packages are in [desktop.txt](../packages/desktop.txt). Debian supplies package licenses and notices in the image under `/usr/share/doc/*/copyright`. The image omits SystemRescue-specific utilities and automatic repair workflows. Debian packages and the project-specific startup configuration are built from source-controlled manifests and scripts. [SystemRescue package list](https://www.system-rescue.org/Detailed-packages-list/) · [Debian ARM64 Backports kernel](https://packages.debian.org/en/trixie-backports/linux-image-arm64)

## Startup paths

| Entry | Path |
| --- | --- |
| F11 | EDK2 BDS Key#### invokes a hidden EFI application Boot#### outside BootOrder. |
| Tools | System Recovery invokes the firmware-volume application after confirming the Recovery loader is present. |
| F12 | The one-time picker probes for the expected GPT ESP identifier and adds a labelled entry while the loader is available. |
| ARM64 Live ISO | Standard AArch64 El Torito/SCSI optical boot and hybrid GPT/FAT paths run `EFI/BOOT/BOOTAA64.EFI`, built with Debian's GRUB EFI modules. |
| iPXE | `recovery.ipxe` loads the matching kernel and initramfs, and Debian live-boot fetches the SquashFS into RAM over HTTP. |

The embedded Recovery launcher identifies the candidate ESP by its GPT partition GUID and refuses ambiguous matches. It then scopes the board's UEFI FDT table to its embedded Mainline device tree for the child GRUB and Linux EFI loader, including when Setup selects Vendor or ACPI. In the recovery scope the normal external FDT override and per-user device masks are skipped. The previous table is restored if the EFI application returns. The eMMC GRUB packages the kernel and initramfs inside its standalone EFI application's memdisk. Linux uses a separate, stable live partition PARTUUID for the SquashFS. The embedded memdisk eliminates a second firmware disk discovery from GRUB after EFI chainload. The standalone ISO instead uses the ISO label. Debian live-boot's disk search is restricted to the explicitly configured local medium. After GRUB hands control to Linux, errors are reported by the kernel or initramfs. If GRUB cannot load the kernel or initramfs, it reports the failure and returns to the [Recovery menu](MENU.md). [live-boot manual](https://manpages.debian.org/trixie/live-boot-doc/live-boot.7.en.html)

The local medium is mounted read-only. Debian live-boot combines SquashFS with RAM-backed writes using OverlayFS. There is no persistence token, resume, GPT auto-activation, md/LVM discovery, idle ext4 scrub or NVMe-oF auto-connect. Recovery starts in multi-user mode. Local shell access is root for the physically controlled console and UART. The welcome command `recovery-help` reports storage, addresses and common rescue operations. The physical console is therefore privileged.

The Ethernet profile uses DHCP and IPv6 router advertisements. The local login does not wait for network readiness. For a temporary static IPv4 setup, place a local `.network` override under `/run/systemd/network/` and use `networkctl reload` followed by `networkctl reconfigure INTERFACE`. SSH accepts only public-key authentication. Provision from the local console or use `RECOVERY_AUTHORIZED_KEYS` to produce a separate private deployment image. The generic image has no authorized keys. Host private keys are generated per boot in RAM, so verify the new fingerprint on the trusted local console before connecting. The generic image does not ship a shared host identity.

The optional HTTP network path uses Debian initramfs DHCP plus a literal IPv4 origin, consistent with live-boot's BusyBox fetch limitations. Serve `recovery.ipxe`, `vmlinuz`, `initrd.img` and `filesystem.squashfs` together on an isolated, trusted recovery network. They stay available until the SquashFS transfer is complete. The current network profile holds the squash image in RAM and requires sufficient memory. HTTP here does not authenticate the live root. Use the staged eMMC or local ISO for trusted rescue outside such a network. [iPXE cwduri](https://ipxe.org/cfg/cwduri) · [Debian live media fetch](https://manpages.debian.org/trixie/live-boot-doc/live-boot.7.en.html)

## Build

[Build instructions](BUILD.md) cover the one-command Apple Silicon workflow, the independent native Debian ARM64 entry point, cache boundaries and snapshot mode. Core and Desktop share the same ISO and eMMC media layout. The Desktop profile is the preferred eMMC deployment profile and defaults to the console.

# Phase 6.9 · Recovery GRUB

F11, Tools and the Recovery picker use the same standalone eMMC EFI application. The ARM64 ISO shares the [menu generator](../build/grub-menu.sh). The firmware boot timer is separate. Leave GRUB untouched for **5 seconds** to boot the command line with wired DHCP and public-key SSH. Use the arrow keys and Enter to override this boot only.

| Choice | Behavior |
| --- | --- |
| Graphical Desktop | Starts XFCE once on tty1. Logout or X startup failure returns to the shell. SSH and serial logins do not start X. |
| Safe Mode | Console with nomodeset and selected GPU, Bluetooth and MediaTek Wi-Fi modules blacklisted. Wired networking stays available. |
| Copy to RAM | Requests live-boot toram. Confirm /run/live/medium is tmpfs or ramfs and check other mounts before removing external media. Keep the source connected if the copy fails. |
| Advanced Options | RAM desktop, serial console, verbose kernel output, disable networking, software-rendered XFCE or initramfs debug shell. Type exit to resume from the debug shell. |
| UEFI Firmware Settings | Shown when GRUB reports support. Requests Setup before Linux starts. |
| Return to Boot Manager | Exits to the caller. From F11 the board continued to the normal Debian GRUB menu. Use F12 for an explicit picker. |
| Reboot / Power Off | GRUB reboot and halt. |

Core omits all three XFCE choices. Serial output targets ttyS2 at 1500000 on M6 and ttyAMA0 at 115200 on virt. Disable Networking masks networkd, resolved and SSH services and related sockets for this boot. It prevents automatic service startup but does not isolate hardware. Use a local console for this mode.

## Disk handling

Only the selected live source is needed. Local eMMC boot uses the dedicated live partition by PARTUUID. ISO boot uses the ISO label. Other partitions, including other eMMC partitions, NVMe, TF and USB storage, are not automatically mounted. Device enumeration and metadata reads are expected. Root writes use a RAM overlay. Operators can still mount or overwrite devices explicitly. Keep rollback images outside the live directory in a hidden directory to avoid copying them with toram.

## Verification on 2026-12-14

- Mac ARM64 builder reused the Desktop root cache, updated the login profile and repacked the images with Linux 7.3.4+deb13-arm64. Core received configuration checks only.
- Run `python3 -B recovery/tests/test_grub_menu.py` and `python3 -B recovery/tests/qemu-menu.py ISO NEW_DIRECTORY` from the repository root on a configured HVF host. All ten Desktop Linux modes passed with an unmounted sentinel NVMe. Separate QMP checks observed guest-reset and guest-shutdown. The emulated eMMC fixture booted via F11.
- M6 with production NVMe present tested F11, Tools, timeout, wired SSH, RAM console, RAM XFCE and logout, Setup and return to the normal boot chain. Recovery showed zero NVMe sectors written and no active swap. EFI binaries and production GRUB configuration matched before and after. No physical serial, TF or NVMe removal test in this round.
- Only the Recovery EFI and live files were deployed. The previous versions were retained. No EDK2 update was required. The firmware partition includes mutable variable storage. Its full hash changed during testing. IDB and FIT matched the release and non-variable bytes matched the archived Phase 6.8 readback. GPT layout and logo resource hashes matched pre-test values.

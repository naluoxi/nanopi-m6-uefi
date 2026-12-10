#!/bin/bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# This harness uses an isolated synthetic QEMU disk and accepts no disk argument.
set -euxo pipefail
test "$(cat /sys/class/dmi/id/product_name)" = QEMU || grep -q QEMU /sys/class/dmi/id/sys_vendor
disk=$(readlink -f /dev/disk/by-id/virtio-M6SCRATCH)
test -b "$disk" && test "$(lsblk -dn -o SERIAL "$disk")" = M6SCRATCH
test "$(lsblk -dn -b -o SIZE "$disk")" -eq 3221225472
sgdisk -o -n 1:0:+96M -t 1:ef00 -n 2:0:+128M -n 3:0:+256M -n 4:0:+512M "$disk"
partprobe "$disk"
udevadm settle
mkfs.vfat -F 32 "${disk}1"
mkfs.ext4 -F -q "${disk}2"
mkfs.btrfs -q -f "${disk}3"
mkdir -p /mnt/esp /mnt/ext /mnt/btrfs /mnt/chroot
mount "${disk}1" /mnt/esp
mount "${disk}2" /mnt/ext
mount "${disk}3" /mnt/btrfs
printf 'recovery fixture\n' >/mnt/ext/hello
cp /mnt/ext/hello /mnt/btrfs/
cmp /mnt/ext/hello /mnt/btrfs/hello
mount --bind / /mnt/chroot
chroot /mnt/chroot /usr/bin/id -u | grep -x 0
umount /mnt/chroot
mkdir -p /mnt/esp/EFI/BOOT
printf 'echo Scratch EFI loader\n' >/tmp/recovery-grub.cfg
grub-mkstandalone -O arm64-efi --locales='' --fonts='' --themes='' \
    -o /mnt/esp/EFI/BOOT/BOOTAA64.EFI 'boot/grub/grub.cfg=/tmp/recovery-grub.cfg'
file /mnt/esp/EFI/BOOT/BOOTAA64.EFI
python3 - /mnt/esp/EFI/BOOT/BOOTAA64.EFI <<'PY'
import struct
import sys
from pathlib import Path

image = Path(sys.argv[1]).read_bytes()
offset, = struct.unpack_from("<I", image, 0x3c)
assert image[:2] == b"MZ" and image[offset:offset + 6] == b"PE\0\0\x64\xaa"
PY
efibootmgr -v
umount /mnt/esp /mnt/btrfs /mnt/ext
fsck.fat -n "${disk}1"
tune2fs -C 10 -c 1 "${disk}2"
e2fsck -f -y "${disk}2"
btrfs check --readonly "${disk}3"
ddrescue -q "${disk}2" /tmp/ext-copy.img /tmp/ddrescue.map
mkfs.ext4 -F -q "${disk}2"
ddrescue -q -f /tmp/ext-copy.img "${disk}2" /tmp/ddrescue-restore.map
cmp /tmp/ext-copy.img "${disk}2"
printf fixture-pass | cryptsetup luksFormat --batch-mode --pbkdf pbkdf2 "${disk}4" -
printf fixture-pass | cryptsetup open "${disk}4" m6-recovery-test --key-file -
pvcreate -y /dev/mapper/m6-recovery-test
vgcreate m6_recovery_fixture /dev/mapper/m6-recovery-test
lvcreate -L 64M -n fixture m6_recovery_fixture
mkfs.ext4 -F -q /dev/m6_recovery_fixture/fixture
vgchange -an m6_recovery_fixture
cryptsetup close m6-recovery-test
echo 'RECOVERY_TOOL_FIXTURE_OK'

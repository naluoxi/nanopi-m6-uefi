#!/usr/bin/env bash
# Build a regular, sparse disk file on Debian arm64. Never open a physical disk.
set -euo pipefail
out=${1:?new sparse file}
sectors=${2:?SD sector count}
live=${3:?Recovery output}
release=${4:?release image}
dispatcher=${5:?NanoPiRecoveryBoot.efi}
golden=${6:?signed rollback package}
key=${7:?authorized public key}
base=$(dirname "$(realpath "$0")")
[[ ! -e $out && ! -L $out && $sectors =~ ^[0-9]+$ && $sectors -gt 2200000 ]]
[[ $(id -u) == 0 ]]
python3 "$base/m6fw.py" "$release" "$golden"
cmp <(tail -c +513 "$golden") <(dd if="$release" bs=512 skip=2048 count=10245 status=none)
ssh-keygen -lf "$key" >/dev/null
! grep -q 'PRIVATE KEY' "$key" || exit 2
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
truncate -s "$((sectors*512))" "$out"
sfdisk "$out" <<EOF
label: gpt
start=2048, size=16384, name=uboot, type=linux
start=65536, size=2097152, name=M6-TF, type=uefi, uuid=57ba6f76-d548-480c-a58e-58af9227dd63
EOF
dd if="$release" of="$out" bs=512 skip=64 seek=64 conv=notrunc status=none
install -Dm600 "$key" "$d/overlay/root/.ssh/authorized_keys"
chmod 700 "$d/overlay/root"{,/.ssh}
install -Dm755 "$base/m6fw.py" "$d/overlay/usr/local/sbin/m6fw"
install -m644 "$base/update.pem" "$d/overlay/usr/local/sbin/"
mksquashfs "$d/overlay" "$d/z-local.squashfs" -noappend -quiet
bash "$base/../recovery/build/grub-menu.sh" tf desktop >"$d/tf.cfg"
grub-script-check "$d/tf.cfg"
grub-mkstandalone --format=arm64-efi --locales='' --fonts='' --themes='' \
  --output="$d/Rescue.efi" "boot/grub/grub.cfg=$d/tf.cfg" \
  "recovery/vmlinuz=$live/vmlinuz" "recovery/initrd.img=$live/initrd.img"
vol=$out@@33554432
mformat -i "$vol" -F -T 2097152 -H 65536 -v M6RESCUE ::
mmd -i "$vol" ::EFI ::EFI/BOOT ::EFI/NanoPi ::live
mcopy -i "$vol" "$dispatcher" ::EFI/BOOT/BOOTAA64.EFI
mcopy -i "$vol" "$d/Rescue.efi" ::EFI/NanoPi/
mcopy -i "$vol" "$live/filesystem.squashfs" "$d/z-local.squashfs" ::live/
mcopy -i "$vol" "$golden" ::golden.m6fw
mmd -i "$vol" ::phase7
mcopy -i "$vol" "$base"/{tf-mode,recovery-slot,update.pem,m6fw.py} ::phase7/
mcopy -i "$vol" "$release" ::phase7/ref.img
sfdisk --verify "$out"

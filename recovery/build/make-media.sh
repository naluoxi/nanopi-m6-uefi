#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -euo pipefail
export LC_ALL=C TZ=UTC
base=$(cd "$(dirname "$0")/.." && pwd)
source "$base/config/esp.env"
out=$(realpath "${1:?Pass the RootFS output directory}")
mode=${2:-all}
test "$mode" = all || test "$mode" = --iso-only
media="$out/media"
mkdir "$media"
boot_flags='boot=live nopersistence noresume fsck.mode=skip systemd.gpt_auto=no rd.systemd.gpt_auto=no console=tty0 console=ttyS2,1500000 console=ttyAMA0,115200'
mkefi() {
    grub-script-check "$2"
    local image=$1 config=$2
    shift 2
    grub-mkstandalone --format=arm64-efi --locales='' --fonts='' --themes='' \
        --output="$image" "boot/grub/grub.cfg=$config" "$@"
}
iso="$media/iso"
mkdir -p "$iso/live" "$iso/EFI/BOOT"
for name in vmlinuz initrd.img filesystem.squashfs; do cp --reflink=auto "$out/$name" "$iso/live/$name"; done
cat > "$media/iso.cfg" <<CFG
set timeout=0
menuentry 'NanoPi System Recovery (Live)' {
  search --no-floppy --label $RECOVERY_ISO_LABEL --set=root
  linux /live/vmlinuz $boot_flags live-media=/dev/disk/by-label/$RECOVERY_ISO_LABEL
  initrd /live/initrd.img
}
CFG
mkefi "$iso/EFI/BOOT/BOOTAA64.EFI" "$media/iso.cfg"
# El Torito stores the load size in a UINT16 counted in 512-byte sectors.
truncate -s 16M "$media/efi.img"
mformat -i "$media/efi.img" -v M6ISOEFI ::
mmd -i "$media/efi.img" ::/EFI ::/EFI/BOOT
mcopy -i "$media/efi.img" "$iso/EFI/BOOT/BOOTAA64.EFI" ::/EFI/BOOT/
xorriso -as mkisofs -r -J -V "$RECOVERY_ISO_LABEL" \
    -append_partition 2 0xef "$media/efi.img" -appended_part_as_gpt \
    -e --interval:appended_partition_2:all:: -no-emul-boot \
    -o "$out/nanopi-recovery-arm64.iso" "$iso"
if [[ "$mode" == --iso-only ]]; then
    cd "$out"
    sha256sum vmlinuz initrd.img filesystem.squashfs nanopi-recovery-arm64.iso packages.tsv > SHA256SUMS
    exit 0
fi
cat > "$media/emmc.cfg" <<CFG
if linux (memdisk)/recovery/vmlinuz $boot_flags acpi=off live-media=/dev/disk/by-partuuid/$RECOVERY_LIVE_GUID; then
  if initrd (memdisk)/recovery/initrd.img; then
    boot
  fi
fi
echo 'NanoPi System Recovery could not load its kernel or initramfs.'
sleep 3
exit
CFG
mkefi "$media/Recovery.efi" "$media/emmc.cfg" \
    "recovery/vmlinuz=$out/vmlinuz" "recovery/initrd.img=$out/initrd.img"
truncate -s 512M "$out/recovery-esp.fat"
mformat -F -i "$out/recovery-esp.fat" -N 0x4D365245 -v M6RECUEFI ::
mmd -i "$out/recovery-esp.fat" ::/EFI ::/EFI/NanoPi
mcopy -i "$out/recovery-esp.fat" "$media/Recovery.efi" ::/EFI/NanoPi/
mkdir -p "$media/emmc-root/live"
cp --reflink=auto "$out/filesystem.squashfs" "$media/emmc-root/live/"
truncate -s 3G "$out/recovery-live.ext4"
mke2fs -q -t ext4 -L M6RECLIVE -m 0 -d "$media/emmc-root" "$out/recovery-live.ext4"
disk="$media/recovery-gpt-test.raw"
truncate -s 8G "$disk"
sgdisk --new=1:2048:18431 --change-name=1:uboot \
    --new=2:32768:+2M --typecode=2:"$RECOVERY_LOGO_GUID" --change-name=2:M6-resources \
    --new=3:65536:+512M --typecode=3:ef00 --partition-guid=3:"$RECOVERY_ESP_GUID" --change-name=3:M6-recovery-esp \
    --new=4:1114112:+3G --typecode=4:8300 --partition-guid=4:"$RECOVERY_LIVE_GUID" --change-name=4:M6-recovery-live \
    --new=5:0:+3G --typecode=5:8300 --change-name=5:M6-recovery-reserved "$disk"
dd if="$out/recovery-esp.fat" of="$disk" bs=1M seek=32 conv=notrunc,sparse status=none
dd if="$out/recovery-live.ext4" of="$disk" bs=1M seek=544 conv=notrunc,sparse status=none
sgdisk --verify "$disk" | tee "$out/gpt-verify.txt"
sgdisk --print "$disk" > "$out/gpt-layout.txt"
zstd -q -T2 -8 -o "$out/recovery-gpt-test.raw.zst" "$disk"
for name in recovery-esp.fat recovery-live.ext4; do
    zstd -q -T2 -8 -o "$out/$name.zst" "$out/$name"
done
(
    cd "$out"
    sha256sum vmlinuz initrd.img filesystem.squashfs nanopi-recovery-arm64.iso \
        recovery-esp.fat.zst recovery-live.ext4.zst recovery-gpt-test.raw.zst packages.tsv > SHA256SUMS
)

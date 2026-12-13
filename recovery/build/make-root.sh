#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -euo pipefail
export LC_ALL=C TZ=UTC
base=$(cd "$(dirname "$0")/.." && pwd)
out=$(realpath -m "${1:?Output directory}")
profile=${RECOVERY_PROFILE:-core}
mirror=${DEBIAN_MIRROR:-https://deb.debian.org/debian}
security=https://security.debian.org/debian-security
source_type=deb
snapshot=${RECOVERY_SNAPSHOT:-}
if [[ -n "$snapshot" ]]; then
    [[ "$snapshot" =~ ^[0-9]{8}T[0-9]{6}Z$ ]]
    mirror="https://snapshot.debian.org/archive/debian/$snapshot/"
    security="https://snapshot.debian.org/archive/debian-security/$snapshot/"
    source_type='deb [check-valid-until=no]'
fi
authorized=${RECOVERY_AUTHORIZED_KEYS:-}
if [[ -n "$authorized" ]]; then
    authorized=$(realpath "$authorized")
    test -s "$authorized"
    ! grep -q 'PRIVATE KEY-----' "$authorized"
    ssh-keygen -l -f "$authorized" >/dev/null
fi
test "$(id -u)" -eq 0
test "$(dpkg --print-architecture)" = arm64
test "$profile" = core || test "$profile" = desktop
mkdir -p "$out"
root=${RECOVERY_ROOT_PATH:-"$out/root"}
apt_cache=${RECOVERY_APT_CACHE:-"$out/apt-cache"}
package_list=("$base/packages/core.txt")
if [[ "$profile" == desktop ]]; then package_list+=("$base/packages/desktop.txt"); fi
mapfile -t packages < <(cat "${package_list[@]}")
include=$(printf '%s\n' "${packages[@]}" | paste -sd ,)
if [[ ${RECOVERY_REUSE_ROOT:-0} != 1 ]]; then
    mkdir "$root"
    mmdebstrap --architectures=arm64 --mode=root --variant=minbase \
        --aptopt='APT::Install-Recommends "false"' --include="$include" trixie "$root" \
        "$source_type $mirror trixie main non-free-firmware" "$source_type $mirror trixie-backports main" \
        "$source_type $security trixie-security main" \
        "$source_type $mirror trixie-updates main"
else
    chroot "$root" dpkg-query -W live-boot >/dev/null
    # Migrate pre-6.6 caches without changing the mirror or snapshot.
    sed -i -E '/^deb .* trixie main$/s/$/ non-free-firmware/' "$root/etc/apt/sources.list"
fi
export DEBIAN_FRONTEND=noninteractive
cp --remove-destination -L /etc/resolv.conf "$root/etc/resolv.conf"
cleanup() {
    for fs in sys proc dev; do
        if mountpoint -q "$root/$fs"; then umount -R "$root/$fs"; fi
    done
}
trap cleanup EXIT
for fs in dev proc sys; do
    mount --rbind "/$fs" "$root/$fs"
    mount --make-rslave "$root/$fs"
done
printf '#!/bin/sh\nexit 101\n' > "$root/usr/sbin/policy-rc.d"
chmod 755 "$root/usr/sbin/policy-rc.d"
mkdir -p "$apt_cache"
shopt -s nullglob
cached_debs=("$apt_cache"/*.deb)
if (( ${#cached_debs[@]} )); then
    cp -p "${cached_debs[@]}" "$root/var/cache/apt/archives/"
fi
chroot "$root" apt-get update
if [[ ${RECOVERY_REUSE_ROOT:-0} == 1 ]]; then
    if [[ -z "$snapshot" ]]; then
        chroot "$root" apt-get -y --no-install-recommends dist-upgrade
    fi
    chroot "$root" apt-get -y --no-install-recommends install "${packages[@]}"
fi
chroot "$root" apt-get -y -t trixie-backports --no-install-recommends install linux-image-arm64
for name in BT_RAM_CODE_MT7922_1_1_hdr WIFI_MT7922_patch_mcu_1_1_hdr WIFI_RAM_CODE_MT7922_1; do
    file="$root/usr/lib/firmware/mediatek/$name.bin"
    if [[ ! -s "$file" && ! -s "$file.zst" && ! -s "$file.xz" ]]; then
        echo "Missing MediaTek firmware: $name" >&2
        exit 1
    fi
done
kernel=$(find "$root/lib/modules" -mindepth 1 -maxdepth 1 -type d -printf '%f\n' | sort -V | tail -1)
test -n "$kernel"
printf '%s\n' "$kernel" > "$out/kernel-release.txt"
printf '%s\n' nanopi-recovery > "$root/etc/hostname"
printf '%s\n' '127.0.0.1 localhost' '127.0.1.1 nanopi-recovery' > "$root/etc/hosts"
truncate -s 0 "$root/etc/machine-id"
rm -f "$root/etc/ssh/"ssh_host_*
rm -f "$root/root/.ssh/authorized_keys"
install -Dm644 "$base/config/10-uplink.network" "$root/etc/systemd/network/10-uplink.network"
install -Dm644 "$base/config/20-recovery-sshd.conf" "$root/etc/ssh/sshd_config.d/20-recovery.conf"
install -Dm644 "$base/config/10-console.conf" "$root/etc/systemd/system/getty@tty1.service.d/10-recovery.conf"
install -Dm644 "$base/config/10-serial.conf" "$root/etc/systemd/system/serial-getty@.service.d/10-recovery.conf"
install -Dm644 "$base/config/sshd-ephemeral-keys.service" "$root/etc/systemd/system/sshd-ephemeral-keys.service"
install -Dm755 "$base/config/recovery-help" "$root/usr/local/bin/recovery-help"
printf '%s\n' 'case "$-" in *i*) recovery-help;; esac' > "$root/etc/profile.d/recovery.sh"
if [[ -n "$authorized" ]]; then
    install -d -m700 "$root/root/.ssh"
    install -m600 "$authorized" "$root/root/.ssh/authorized_keys"
fi
install -d "$root/etc/systemd/system/ssh.service.d"
printf '%s\n' '[Unit]' 'Requires=sshd-ephemeral-keys.service' 'After=sshd-ephemeral-keys.service' \
    > "$root/etc/systemd/system/ssh.service.d/10-recovery.conf"
ln -sf /run/systemd/resolve/stub-resolv.conf "$root/etc/resolv.conf"
systemctl --root="$root" set-default multi-user.target
systemctl --root="$root" enable systemd-networkd.service systemd-resolved.service ssh.service sshd-ephemeral-keys.service
systemctl --root="$root" mask systemd-networkd-wait-online.service udisks2.service \
    lvm2-pvscan@.service lvm2-monitor.service mdadm-raid.service mdmonitor.service \
    e2scrub_all.timer e2scrub_reap.service nvmf-autoconnect.service nvmf-connect-nbft.service
mkdir -p "$root/etc/udev/rules.d"
for rule in "$root"/usr/lib/udev/rules.d/*md-raid* "$root"/usr/lib/udev/rules.d/69-lvm.rules; do
    if [[ -f "$rule" ]]; then ln -sf /dev/null "$root/etc/udev/rules.d/${rule##*/}"; fi
done
mkdir -p "$root/etc/mdadm" "$root/etc/lvm" "$root/etc/initramfs-tools/conf.d"
printf '%s\n' 'AUTO -all' > "$root/etc/mdadm/mdadm.conf"
printf '%s\n' 'global { event_activation = 0 }' > "$root/etc/lvm/lvmlocal.conf"
printf '%s\n' 'RESUME=none' > "$root/etc/initramfs-tools/conf.d/resume"
printf '%s\n' 'COMPRESS=zstd' > "$root/etc/initramfs-tools/conf.d/recovery-compression"
python3 "$base/config/restrict-live-media.py" "$root"
chroot "$root" update-initramfs -u -k "$kernel"
cp "$root/boot/vmlinuz-$kernel" "$out/vmlinuz"
cp "$root/boot/initrd.img-$kernel" "$out/initrd.img"
cp "$root/boot/config-$kernel" "$out/kernel.config"
chroot "$root" dpkg-query -W -f='${binary:Package}\t${Version}\n' | sort > "$out/packages.tsv"
cp -r "$root/etc/apt/sources.list.d" "$out/"
cp "$root/etc/apt/sources.list" "$out/" 2>/dev/null || true
downloaded_debs=("$root"/var/cache/apt/archives/*.deb)
if (( ${#downloaded_debs[@]} )); then
    cp -p "${downloaded_debs[@]}" "$apt_cache/"
fi
shopt -u nullglob
chroot "$root" apt-get clean
rm -rf "$root/var/lib/apt/lists/"*
rm -f "$root/usr/sbin/policy-rc.d"
cleanup
trap - EXIT
mksquashfs "$root" "$out/filesystem.squashfs" -noappend -comp zstd -Xcompression-level 12 \
    -processors "${RECOVERY_JOBS:-2}" -mem 512M -wildcards -e 'boot/*' 'var/log/*' 'tmp/*'

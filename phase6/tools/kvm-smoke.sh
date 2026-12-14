#!/bin/bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Run on an ARM64 Debian KVM host with static busybox, cpio and qemu-system-arm.
set -euo pipefail
test "$(uname -m)" = aarch64
test "$(findmnt -no FSTYPE /run)" = tmpfs
dir=$(mktemp -d /run/m6-guest.XXXXXX)
trap 'rm -r -- "$dir"' EXIT
cd "$dir"
mkdir -p root/{bin,dev,proc,sys}
cp "$(command -v busybox)" root/bin/
for driver in virtio_net virtio_blk; do
    modprobe --show-depends "$driver" | awk '$1=="insmod"{print $2}' >>modules
done
i=0
while read -r module; do
    ((++i))
    case "$module" in
        *.xz) xzcat "$module" ;;
        *.zst) zstdcat "$module" ;;
        *.ko) cat "$module" ;;
        *) exit 1 ;;
    esac >"root/mod$(printf "%03d" "$i").ko"
done < <(awk '!seen[$0]++' modules)
cat >root/dhcp <<'DHCP'
#!/bin/sh
[ "$1" = bound ] && ip addr add "$ip/24" dev "$interface"
exit 0
DHCP
cat >root/init <<'INIT'
#!/bin/busybox sh
export PATH=/bin
busybox mount -t proc proc /proc
busybox --install -s /bin
mount -t devtmpfs devtmpfs /dev
mount -t sysfs sysfs /sys
set -e
uname -a
test "$(cat /sys/devices/system/cpu/online)" = 0-3
echo SMP_OK
for mod in /mod*.ko; do insmod "$mod"; done
for attempt in 1 2 3 4 5; do
    if test -e /sys/class/net/eth0 && test -b /dev/vda; then break; fi
    sleep 1
done
ip link set eth0 up
udhcpc -n -q -t 3 -i eth0 -s /dhcp
ip -4 addr show eth0 | grep 'inet '
echo DHCP_OK
test "$(echo M6_ROUNDTRIP | nc -w 3 10.0.2.100 9010 | head -n 1)" = M6_ROUNDTRIP
echo NETWORK_OK
test "$(cat /sys/block/vda/size)" = 32768
echo M6_GUEST_WRITE >/dev/vda
sync
test "$(head -c 14 /dev/vda)" = M6_GUEST_WRITE
for dev in /sys/bus/pci/devices/*; do echo "$dev $(cat "$dev/vendor") $(cat "$dev/device")"; done
echo GUEST_OK
poweroff -f
INIT
chmod +x root/init root/dhcp
(cd root && find . | cpio -o -H newc) >initrd
truncate -s 16M scratch
timeout 60 qemu-system-aarch64 -machine virt,accel=kvm,gic-version=3 -cpu host \
    -smp 4 -m 512 -nodefaults -display none -serial stdio -no-reboot \
    -kernel "/boot/vmlinuz-$(uname -r)" -initrd initrd -append 'console=ttyAMA0 panic=1' \
    -netdev user,id=lan,restrict=on,guestfwd=tcp:10.0.2.100:9010-cmd:/bin/cat -device virtio-net-pci,netdev=lan,romfile= \
    -drive file=scratch,format=raw,if=virtio </dev/null | tee serial
grep -q GUEST_OK serial
test "$(head -c 14 scratch)" = M6_GUEST_WRITE
echo KVM_SMOKE_PASS

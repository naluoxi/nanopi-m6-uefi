#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
run=${1:?Build run directory}
cache=${2:?Mac cache directory}
profile=${3:?Profile}
snapshot=${4:-}
commit=${5:?Source commit}
qemu=${RECOVERY_QEMU_ROOT:-$(brew --prefix qemu)}
export RECOVERY_QEMU_ROOT="$qemu"
test -x "$qemu/bin/qemu-system-aarch64" && test -x "$qemu/bin/qemu-img"
port=${RECOVERY_BUILDER_PORT:-22404}
cloud=https://cdimage.debian.org/cdimage/cloud/trixie/latest
name=debian-13-genericcloud-arm64.qcow2
download="$cache/cloud"
mkdir -p "$download"
if [[ ! -f "$download/$name" || ! -f "$download/image.sha512" ]]; then
    curl --fail --show-error --silent --location --proto '=https' --retry 3 "$cloud/SHA512SUMS" -o "$run/cloud.SHA512SUMS"
    awk -v name="$name" '$2 == name && length($1) == 128 {print $1 "  " name; found++} END {exit found != 1}' \
        "$run/cloud.SHA512SUMS" >"$run/cloud-image.sha512"
    curl --fail --show-error --silent --location --proto '=https' --retry 3 "$cloud/$name" -o "$download/$name.part"
    expected=$(awk '{print $1}' "$run/cloud-image.sha512")
    actual=$(shasum -a 512 "$download/$name.part" | awk '{print $1}')
    test "$actual" = "$expected"
    mv "$download/$name.part" "$download/$name"
    cp "$run/cloud-image.sha512" "$download/image.sha512"
fi
(cd "$download" && shasum -a 512 -c image.sha512)
cp "$download/image.sha512" "$run/cloud-image.sha512"
printf '%s\n' "$cloud/$name" >"$run/cloud-image.url"
vm="$cache/vm"
mkdir -p "$vm"
seed=$(mktemp -d "$run/seed.XXXXXXXX")
options=(-o BatchMode=yes -o ConnectTimeout=5 -o IdentitiesOnly=yes
         -o StrictHostKeyChecking=accept-new -o UserKnownHostsFile="$seed/known_hosts" -i "$seed/id" -p "$port")
guest() { ssh "${options[@]}" m6builder@127.0.0.1 "$@"; }
pid=
stop_builder() {
    if [[ -n "$pid" ]] && kill -0 "$pid" 2>/dev/null; then
        guest 'sudo systemctl poweroff' </dev/null >/dev/null 2>&1 || true
        for ((i=0; i<20; i++)); do
            if ! kill -0 "$pid" 2>/dev/null; then break; fi
            sleep 1
        done
        if kill -0 "$pid" 2>/dev/null; then
            echo 'Builder did not power off cleanly. Stopping this run’s QEMU process.' >&2
            kill -TERM "$pid"
            for ((i=0; i<10; i++)); do
                if ! kill -0 "$pid" 2>/dev/null; then break; fi
                sleep 1
            done
        fi
        if kill -0 "$pid" 2>/dev/null; then
            echo "Builder process is still running: $pid" >&2
            return 1
        fi
        pid=
    fi
    if [[ -f "$vm/builder-serial.log" ]]; then cp "$vm/builder-serial.log" "$run/builder-serial.log"; fi
}
cleanup() {
    status=$?
    trap - EXIT
    stop_builder || status=1
    rm -f "$seed"/{id,id.pub,known_hosts,seed.iso} "$seed/config/"{meta-data,user-data}
    if [[ -d "$seed/config" ]]; then rmdir "$seed/config"; fi
    rmdir "$seed"
    exit "$status"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
ssh-keygen -q -t ed25519 -N '' -C recovery-builder -f "$seed/id"
mkdir "$seed/config"
cat >"$seed/config/meta-data" <<META
instance-id: recovery-${run##*/}
local-hostname: m6-recovery-builder
META
cat >"$seed/config/user-data" <<USER
#cloud-config
users:
  - name: m6builder
    shell: /bin/bash
    lock_passwd: true
    sudo: ALL=(ALL) NOPASSWD:ALL
    ssh_authorized_keys:
      - $(cat "$seed/id.pub")
USER
hdiutil makehybrid -iso -joliet -default-volume-name CIDATA -o "$seed/seed.iso" "$seed/config" >/dev/null
export RECOVERY_BUILDER_DISK=${RECOVERY_BUILDER_DISK:-40G}
bash "$root/recovery/build/start-hvf-builder.sh" "$vm" "$download/$name" "$seed/seed.iso"
pid=$(cat "$vm/builder.pid")
ready=0
for ((i=0; i<60; i++)); do
    if guest true </dev/null 2>/dev/null; then ready=1; break; fi
    kill -0 "$pid"
    sleep 2
done
if [[ "$ready" != 1 ]]; then echo 'Cloud-init builder SSH did not become ready.' >&2; exit 1; fi
guest 'cloud-init status --wait'
guest_run=$(guest 'mktemp -d /var/tmp/m6-recovery.XXXXXXXX')
[[ "$guest_run" =~ ^/var/tmp/m6-recovery\.[a-zA-Z0-9]+$ ]]
git -C "$root" archive "$commit" recovery | guest "tar -xf - -C '$guest_run'"
guest "sudo bash '$guest_run/recovery/build/install-deps.sh'"
guest "sudo bash '$guest_run/recovery/build/build-linux.sh' '$guest_run/output' '/srv/m6-recovery/$profile-${snapshot:-rolling}' '$profile' '$snapshot' '$commit'"
guest "cd '$guest_run/output' && tar -cf - \
  nanopi-recovery-arm64.iso recovery-esp.fat.zst recovery-live.ext4.zst recovery-gpt-test.raw.zst \
  vmlinuz initrd.img filesystem.squashfs recovery.ipxe packages.tsv SHA256SUMS \
  kernel.config kernel-release.txt sources.list sources.list.d gpt-layout.txt gpt-verify.txt build-info.txt build-deps.tsv" |
    tar -xf - -C "$run"
(cd "$run" && shasum -a 256 -c SHA256SUMS)
guest "sudo rm -rf -- '$guest_run'"

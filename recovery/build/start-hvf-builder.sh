#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Boot a dedicated Debian cloud builder. The caller supplies a private NoCloud seed ISO.
set -euo pipefail
test "$(uname -s)" = Darwin
test "$(uname -m)" = arm64
directory=$(cd "${1:?Builder cache directory}" && pwd)
base=$(realpath "${2:?Verified Debian ARM64 cloud QCOW2}")
seed=$(realpath "${3:?Private NoCloud seed ISO}")
port=${RECOVERY_BUILDER_PORT:-22404}
qemu=${RECOVERY_QEMU_ROOT:-$(brew --prefix qemu)}
cd "$directory"
if [[ -s builder.pid ]] && kill -0 "$(cat builder.pid)" 2>/dev/null; then
    echo 'Builder is already running' >&2
    exit 1
fi
if [[ ! -f root.qcow2 ]]; then
    "$qemu/bin/qemu-img" create -f qcow2 -F qcow2 -b "$base" root.qcow2 "${RECOVERY_BUILDER_DISK:-22G}"
fi
if [[ ! -f vars.fd ]]; then cp "$qemu/share/qemu/edk2-arm-vars.fd" vars.fd; fi
exec "$qemu/bin/qemu-system-aarch64" \
    -machine virt,accel=hvf,gic-version=3 -cpu host \
    -smp "${RECOVERY_BUILDER_CPUS:-4}" -m "${RECOVERY_BUILDER_MB:-4096}" \
    -display none -monitor none -serial file:builder-serial.log \
    -drive "if=pflash,unit=0,format=raw,readonly=on,file=$qemu/share/qemu/edk2-aarch64-code.fd" \
    -drive if=pflash,unit=1,format=raw,file=vars.fd \
    -drive if=virtio,format=qcow2,file=root.qcow2 \
    -drive "if=virtio,format=raw,file=$seed,readonly=on" \
    -nic "user,model=virtio-net-pci,hostfwd=tcp:127.0.0.1:$port-:22" \
    -daemonize -pidfile builder.pid

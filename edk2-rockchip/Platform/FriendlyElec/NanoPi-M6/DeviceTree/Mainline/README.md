# Linux NanoPi M6 V1 device tree

DTS, DTSI and header closure from Linux [v7.4-rc6](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/tag/?h=v7.4-rc6), commit `292ac9b693fa0ccb541abb54c60a8507507ce364`. The source is `arch/arm64/boot/dts/rockchip/rk3588s-nanopi-m6v1.dts`. All include files are from that same revision. The existing firmware gitlinks are retained.

The source bytes are unchanged. The kernel's `include/dt-bindings/input/linux-event-codes.h` symlink is materialized using `include/uapi/linux/input-event-codes.h`. See the per-file SPDX terms and `LICENSES/`. EDK2 compiles the DTS from source.

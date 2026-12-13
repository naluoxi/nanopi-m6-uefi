# HIL.5.5 • Linux HDMI handoff

NanoPi M6 V1, Mainline FDT, HDMI0. The UEFI driver selects VP2 in
`LcdGraphicsOutputDxe.c`. GOP describes memory and geometry. The EFI
framebuffer alone cannot tell Linux which Rockchip resources are still
scanning out those pixels. The previous tree also selected serial2 for stdout.
Debian arm64 netinst 13.8 (6.12.117) includes FB_EFI and FB_SIMPLE. Its
installer lacks a complete native HDMI-QP/HDPTX path. Forcing tty0 alone,
or tty0 plus either unused-clock or unused-domain bypass alone, still lost
sync. Both bypasses together worked as a control. None are shipped.

## Contract

FdtPlatformDxe's M6ReadyDisplay handles the platform table at ReadyToBoot.
M6Display.c validates the pinned topology and current BGR GOP mode, builds
on a scratch copy, and publishes a simple-framebuffer under /chosen. Its
reg uses live framebuffer base and scanout size, its stride uses GOP pitch.
stdout-path selects this console. No bootargs are added. External trees,
Vendor, the separate Recovery table and force-GOP policy are outside this fix.

The display phandle points to the VOP. The consumer requests VO1 with VOP as its power dependency
and named clocks from the following Mainline nodes.

| Device | Clocks |
| --- | --- |
| vop@fdd90000 | aclk, hclk, pclk_vop, dclk_vp2 |
| hdmi@fde80000 | pclk, ref, hdp, hclk_vo1 |
| phy@fed60000 | ref, apb |

Only the active path is described. Clock providers manage parents. Do not
infer that every individual gate was shown necessary or that an orphan
pixel clock's reported zero rate measures the actual signal. VO0 was off
during successful scanout. No permanent reservations of unrelated domains.

Linux v6.12 drivers/of/platform.c:577 selects the chosen framebuffer and
suppresses duplicate sysfb registration. drivers/video/fbdev/simplefb.c
attaches multiple genpds and enables clocks. See the binding in
Documentation/devicetree/bindings/display/simple-framebuffer.yaml.
VOP, HDMI and PHY nodes remain available. In v7.3 the native
drivers/gpu/drm/rockchip/dw_hdmi_qp-rockchip.c matches this controller
and rockchip_drm_drv.c removes conflicting apertures at bind. Driver
availability depends on the distribution and initramfs. An installer
menu alone does not demonstrate native KMS.

Reproduce the host checks with cc and libfdt using
`python3 phase5/test-display.py mainline-embedded.dtb vendor-embedded.dtb`
against the extracted firmware trees. Capture /proc/cmdline, /proc/fb,
dmesg and debugfs clk/clk_summary and pm_genpd/pm_genpd_summary in d-i tty2.
Private evidence is in `.local/artifacts/hil/phase5.5-display-handoff/`.

## First candidate (superseded)

Candidate 999a0a9a was flashed and read back. Default physical USB Install
reached the HDMI language menu on cycles 1, 3, 4 and 5. Cycle 2 and the
virtual CD lost HDMI sync. The failed physical run still accepted tty2
input. Both good and failed samples had simplefb and the same steady
clock and domain states. The receiver reported CSI frame size errors
near gadget re-enumeration. This does not establish which end lost sync.
The follow-up below correlates UART and receiver timing.

## UART diagnosis and second candidate

In Linux v6.12 `drivers/pmdomain/core.c:3064`,
`genpd_dev_pm_attach_by_id` queues power-off work on the virtual device.
Only after that call returns does `simplefb_attach_genpds` in
`drivers/video/fbdev/simplefb.c:498` create the RPM_ACTIVE link. Work can
run in between. `drivers/pmdomain/rockchip/pm-domains.c:579-606` bulk
enables and then disables the transition clocks when changing domain state.

On a failed boot, ftrace saw two VO1 transition groups at 0.421052 and
0.421076 seconds (worker, then probe), before the simplefb announcement at
0.421092. The receiver lost lock before late cleanup. The HDPTX lock bit
was still set later. This explains why the steady-state power summaries
matched. Power cycling VO1 can lose the existing HDMI programming even
if the domain is immediately back on. The trace is indirect evidence of
the transitions, not a direct measurement of power rails.

Commit `0a8978b6` uses the Rockchip power-controller subdomain binding
and its `rockchip_pm_add_subdomain` implementation. In the M6 GOP handoff
tree only, the HDMI0 path depends on its VOP producer. Move the original
VO1 leaf below VOP preserving all properties and IDs. Simplefb now has
one domain attached by the driver core. Its dependent VOP is held without
a separate virtual attach. VO0 remains an independent sibling. This is
conservative board policy, not a claim that all RK3588 VO1 uses require
VOP. It can keep VOP powered during other VO1 use. Revisit if the board
routing or other VO1 consumers change. A changed tree that fails validation
keeps the original FDT. Neither domain is marked always-on.

Matched trace on the new firmware had no early VO1 pair. Unused-clock
cleanup still ran at 0.553760. Three separate stock virtual optical boots
reached Debian 13.8 Install with live 1080p60 and USB keyboard navigation.
The instrumented comparison is separate from the default command-line runs.
Testing 7.3.7 also reached the installer with simplefb. See private
`uart/mechanism.md`, `cold.uart`, `four.log`, `b.uart` and `a1`–`a3` logs.

## Physical media

Three power cycles with the virtual CD empty reached the Debian 13.8
language selector from the raw hybrid USB stick. GRUB used the stock
Install entry. All three reported `BOOT_IMAGE=/install.a64/vmlinuz --- quiet`,
simplefb and live 1080p60. The installer listed a 122880000-sector USB
device and the blank NVMe without partitions. VOP2 probe was deferred
in d-i. These are framebuffer tests, not native KMS acceptance.
USB Down changed selection each time. The third run showed a repeat,
then two individual Up events worked. The input source remains unisolated.
See private `uart/usb{1,2,3}` logs, UART extracts and before/after captures.

Ubuntu Server 26.04.1 on physical USB reached the interactive Subiquity
language selector on one cold boot. The early GRUB warning about
`/boot/` did not prevent execution. Linux 7.0.0-30-generic reported
`rockchipdrmfb`. The media's own GRUB entry supplied `console=tty0`.
The blank interval with a cursor during Live startup retained HDMI sync.
We switched VTs during diagnosis. No kernel parameters were edited.
This check stopped before installation. Screenshots in the same private
directory include `ubuntu-uk.jpg`, `ubuntu-tty2.jpg` and `ubuntu-stock.jpg`.

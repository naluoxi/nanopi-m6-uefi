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

The display phandle points to the VOP. The consumer requests VOP and VO1
domains and named clocks from the following Mainline nodes.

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

## Incomplete board validation

Candidate 999a0a9a was flashed and read back. Default physical USB Install
reached the HDMI language menu on cycles 1, 3, 4 and 5. Cycle 2 and the
virtual CD lost HDMI sync. The failed physical run still accepted tty2
input. Both good and failed samples had simplefb and the same steady
clock and domain states. The receiver reported CSI frame size errors
near gadget re-enumeration. This does not establish which end lost sync.
Correlate UART and receiver timing on the next run before changing resources.

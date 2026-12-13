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

## Late display loss during hardware detection

The cold boots above stopped at language selection. They did not exercise
driver reprobes during installation. With 0a8978b6 and the physical Debian
13.8 ARM64 stick, Graphical install reached a working Xorg (VT5) while
HDMI remained locked at 1080p60 but black. The sampled BGRX framebuffer
showed the hostname prompt. VT2 changed the framebuffer checksum but
did not recover video. At 53.364684 s VOP2 deferred clock 7 again. At
53.365805 and 53.365811 s the two VOP MMUs logged stall timeouts. Status
0x30b has paging and a read page fault active. Only the VOP belonged to
that translated group and its reserved region list was empty. No faulting
address was captured. The timings and failed translation implicate a
device reprobe while GOP is still using physical scanout addresses.

Linux 6.12 source references:

- drivers/iommu/rockchip-iommu.c, RK_MMU_STATUS_* and rk_iommu_enable_stall,
  rk_iommu_suspend and rk_iommu_ops. There is no get_resv_regions callback
  to supply a direct framebuffer mapping through iommu_get_resv_regions.
- Documentation/devicetree/bindings/display/rockchip/rockchip-vop2.yaml
  permits a VOP without the optional iommus link. Rockchip DRM supports
  direct DMA in rockchip_drm_drv.c and rockchip_drm_gem.c.

Experimental 01b24c02 (superseded) leaves the running M6 VOP in direct DMA mode on the GOP handoff
tree. Validate the exact master, zero-cell provider and single phandle
before removing only this consumer link. Preserve other masters, the
provider, native DRM nodes, Vendor and the independent recovery table.
The compromise is loss of translated DMA isolation for this display engine
and reliance on physically contiguous scanout allocations under native
DRM. Evaluate high resolution and fragmented memory separately. Revisit
when drivers support keeping the firmware mapping through takeover.

## Installed system with partial KMS support

A physical Debian 13.8 Graphical install completed including SSH, XFCE
and GRUB. The new disk booted automatically with the USB stick attached.
The installed kernel (6.12.121) had a different failure from the installer.
At 0.282034 s simplefb registered. At 0.773460 s the console went back to
dummy. Only the VOP bound at 0.773863 s. At 0.774082 s DRM reported
"Cannot find any crtc or sizes". No connector in sysfs, no /proc/fb entry,
VO1 and VOP off, no receiver lock, Xorg failed with no screens. The kernel
had HDPTX but the rockchipdrm module had no RK3588 HDMI-QP match.
See Linux 6.12 drivers/gpu/drm/rockchip/rockchip_drm_drv.c,
rockchip_drm_match_add and rockchip_drm_bind. Aperture eviction precedes
component binding, so clock retention alone cannot keep this console.

On the experimental 53a2969e build select Advanced → Onboard Devices → HDMI Handoff → Fixed GOP,
save and **restart** before booting such a system. F10 continues with the
current boot's policy. Exit → Save Changes followed by Reset System applies
it on the next boot. This sets bit 5 of the existing device policy. On a
validated Mainline GOP copy only, disable the Rockchip display-subsystem
master. Native (then default) permits KMS takeover. No kernel version or OS
detection. No change to F11's tree. Fixed GOP trades native modesetting,
hotplug and resolution switching for the firmware mode. A framebuffer
driver and a compatible userspace are still required. Debian XFCE using
Xorg fbdev worked at 1920x1080 on simplefb with the original kernel and
command line. Switch back to Native for kernels supporting HDMI-QP.

## Split the ownership modes

Ubuntu Server 26.04.1 optical media on the direct DMA build exposed a
regression. HDMI timing stayed locked. Linux 7.0.0-30-generic registered
rockchipdrmfb. The VC text contained the language selector but the actual
receiver showed stripes. A successful DRM bind alone does not pass HIL.

In dd64ac43 and c93ae19c both modes retain all original IOMMU links.
Advanced → Onboard Devices → HDMI Handoff (embedded Mainline only):

- Fixed GOP (default, bit 5 clear) marks /display-subsystem and
  /vop@fdd90000 disabled in the private handoff copy. The active
  simple-framebuffer supplies the pixels, clocks and domain dependency.
  Firmware programmed the mode before handoff. Linux writes framebuffer
  memory without a VOP client remapping DMA or displacing the console.
- Native (bit 5 set) retains the VOP master and all native display
  components including the IOMMU. Use for modesetting on a kernel with
  complete HDMI-QP, PHY and VOP support. Older kernels may lose video.
  There is no automatic inference of kernel capabilities from GRUB.

Changes apply after reset. F9 clears the override. F11 remains separate.

### Hardware comparison

Final RELEASE c93ae19c, SHA-256
`dbd0204bea7b23f81b684f05982ebb38f95a11d598d4128aaa69b0a4594bed5e`.
CT101, 6,915,584 bytes, BL33 3,538,392 bytes free. After guarded FIT
replacement, the direct readback matched including unchanged surrounds.

| Test | Observed scope |
| --- | --- |
| Physical Debian 13.8 | Complete default graphical installer on 01b24c02 on the scratch SSD, including XFCE, SSH and normal GRUB install. The first disk boot exposed the separate partial KMS failure described above. |
| Installed Debian 6.12.121 | On final firmware default Fixed GOP, automatic NVMe boot with USB attached, no visible eMMC, original GRUB command line, LightDM and XFCE on Xorg fbdev. Session Boot#### creation and deletion retained BootOrder. |
| Ubuntu Server 26.04.1 virtual CD | 7.0.0-30-generic Subiquity interactive language picker and single USB Down in both modes. Fixed used simpledrm. Native used rockchipdrmfb with VOP IOMMU group 7 and active HDMI-A-1 at 1080p60. No stripe pattern in either retest. |
| Testing virtual CD | 7.3.7+deb14-arm64 Graphical install with simplefb through keyboard, module loading, network and hostname. |
| F11 | Recovery 7.3.4 CLI and XFCE with rockchipdrmfb, eMMC visible. |
| Firmware | DEL, F12, Shell ver/map, native PXEv4 and iPXE Auto to the ARM64 network GRUB menu. |

Neither Ubuntu nor Testing was reinstalled here. These tests cover the
PicoKVM 1080p60 sink. They do not establish universal display support.
See the private UART archive under `uart/graphical/RUN.md` for the
sequence, including failed intermediate builds and serial diagnostics.

Final physical regression with the scratch NVMe cleared and optical LUN
empty: three independent cold starts detected the stock 13.8 USB stick.
Selected Graphical install on each without editing the command line.
All reached the hostname field after American English keyboard, component
loading and DHCP. The last two ran through that point before any VT switch.
USB text entry was verified on the third. Each reported a read-only USB
ISO, simplefb, no eMMC and no NVMe partitions. The third took longer
detecting media but progressed without intervention. A second full
installation on the final firmware was deliberately omitted.

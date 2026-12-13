/** @file
  Describe the live M6 HDMI0 scanout for OS framebuffer consumers.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Uefi.h>
#include <Protocol/GraphicsOutput.h>
#include <Library/PrintLib.h>
#include <libfdt.h>

// The pinned M6 tree uses single-cell CRU specifiers before the optional
// HDPTX PLL. Copy only named CRU clocks, never unused VP or audio outputs.
STATIC
int
DisplayClock (
  IN VOID         *Tree,
  IN int          Node,
  IN UINT32       Cru,
  IN CONST CHAR8  *Name,
  OUT UINT32      *Pair
  )
{
  int           Index;
  int           Length;
  CONST UINT32  *Data;

  Index = fdt_stringlist_search (Tree, Node, "clock-names", Name);
  Data  = fdt_getprop (Tree, Node, "clocks", &Length);
  if ((Index < 0) || (Data == NULL) || (Index >= Length / 8) ||
      (Data[Index * 2] != cpu_to_fdt32 (Cru))) {
    return -FDT_ERR_BADVALUE;
  }

  Pair[0] = Data[Index * 2];
  Pair[1] = Data[Index * 2 + 1];
  return 0;
}

// On the M6 HDMI0 scanout path VO1 needs the VOP producer. Represent this
// board dependency with the Rockchip subdomain binding. A single reference
// then holds both domains without a window between virtual-device attach
// and runtime PM activation. Neither domain is permanently pinned.
//
// Source is the immutable published tree. Offsets in Tree change on edits.
STATIC
int
LinkScanoutDomains (
  IN CONST VOID    *Source,
  IN VOID          *Tree,
  IN CONST UINT32  *Domains
  )
{
  int           Pmu;
  int           Vop;
  int           Vo1;
  int           Child;
  int           Prop;
  int           Length;
  CONST UINT32  *Id;
  CONST CHAR8   *Name;
  CONST VOID    *Value;

  Pmu = fdt_node_offset_by_phandle (Source, fdt32_to_cpu (Domains[0]));
  if ((Pmu < 0) || (Domains[0] != Domains[2]) ||
      fdt_node_check_compatible (Source, Pmu, "rockchip,rk3588-power-controller")) {
    return -FDT_ERR_BADVALUE;
  }

  Vop = fdt_subnode_offset (Source, Pmu, "power-domain@24");
  Vo1 = fdt_subnode_offset (Source, Pmu, "power-domain@26");
  if ((Vop < 0) || (Vo1 <= Vop) || (fdt_first_subnode (Source, Vo1) != -FDT_ERR_NOTFOUND)) {
    return -FDT_ERR_BADSTRUCTURE;
  }

  Id = fdt_getprop (Source, Vop, "reg", &Length);
  if ((Id == NULL) || (Length != 4) || (*Id != Domains[1]) || (fdt32_to_cpu (*Id) != 24)) {
    return -FDT_ERR_BADVALUE;
  }

  Id = fdt_getprop (Source, Vo1, "reg", &Length);
  if ((Id == NULL) || (Length != 4) || (*Id != Domains[3]) || (fdt32_to_cpu (*Id) != 26)) {
    return -FDT_ERR_BADVALUE;
  }

  if (fdt_del_node (Tree, Vo1) != 0) {
    return -FDT_ERR_BADSTRUCTURE;
  }

  Child = fdt_add_subnode (Tree, Vop, "power-domain@26");
  if (Child < 0) {
    return Child;
  }

  for (Prop = fdt_first_property_offset (Source, Vo1);
       Prop >= 0;
       Prop = fdt_next_property_offset (Source, Prop)) {
    Value = fdt_getprop_by_offset (Source, Prop, &Name, &Length);
    if ((Value == NULL) || fdt_setprop (Tree, Child, Name, Value, Length)) {
      return -FDT_ERR_BADVALUE;
    }
  }

  return (Prop == -FDT_ERR_NOTFOUND) ? 0 : Prop;
}

// Always invoked on a scratch copy. Discard it on any missing dependency.
int
M6DescribeDisplay (
  IN CONST VOID                         *Source,
  IN VOID                               *Tree,
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE  *Mode,
  IN BOOLEAN                            FixedFb
  )
{
  enum { Vop, Hdmi, Phy };
  STATIC CONST struct {
    UINTN          Device;
    CONST CHAR8    *Name;
  } Gates[] = {
    { Vop, "aclk" }, { Vop, "hclk" }, { Vop, "pclk_vop" },
    { Vop, "dclk_vp2" }, // LcdGraphicsOutputDxe selects CRTC 2
    { Hdmi, "pclk" }, { Hdmi, "ref" }, { Hdmi, "hdp" },
    { Hdmi, "hclk_vo1" }, { Phy, "ref" }, { Phy, "apb" }
  };
  EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  *Info;
  int                                   Nodes[3];
  int                                   Mmu;
  int                                   Chosen;
  int                                   Fb;
  int                                   Length;
  int                                   Result;
  UINTN                                 Index;
  UINT32                                Cru;
  UINT32                                Display;
  UINT32                                Clocks[ARRAY_SIZE (Gates) * 2];
  UINT32                                Domains[4];
  CONST UINT32                          *Data;
  UINT64                                Reg[2];
  UINT64                                Bytes;
  CHAR8                                 Path[64];

  if ((Mode == NULL) || (Mode->Info == NULL) || (Mode->FrameBufferBase == 0)) {
    return -FDT_ERR_BADVALUE;
  }

  Info = Mode->Info;
  if ((Info->PixelFormat != PixelBlueGreenRedReserved8BitPerColor) ||
      (Info->HorizontalResolution == 0) || (Info->VerticalResolution == 0) ||
      (Info->PixelsPerScanLine < Info->HorizontalResolution) ||
      (Info->PixelsPerScanLine > MAX_UINT32 / 4)) {
    return -FDT_ERR_BADVALUE;
  }

  Bytes = (UINT64)Info->PixelsPerScanLine * 4 * Info->VerticalResolution;
  if ((Bytes > Mode->FrameBufferSize) || (Mode->FrameBufferBase > MAX_UINT64 - Bytes)) {
    return -FDT_ERR_BADVALUE;
  }

  Chosen      = fdt_path_offset (Tree, "/chosen");
  Nodes[Vop]  = fdt_path_offset (Tree, "/vop@fdd90000");
  Nodes[Hdmi] = fdt_path_offset (Tree, "/hdmi@fde80000");
  Nodes[Phy]  = fdt_path_offset (Tree, "/phy@fed60000");
  Cru         = fdt_get_phandle (Tree, fdt_path_offset (Tree, "/clock-controller@fd7c0000"));
  Display     = fdt_get_phandle (Tree, Nodes[Vop]);
  if ((Chosen < 0) || !Cru || !Display ||
      fdt_node_check_compatible (Tree, 0, "friendlyarm,nanopi-m6") ||
      fdt_node_check_compatible (Tree, Nodes[Hdmi], "rockchip,rk3588-dw-hdmi-qp") ||
      (fdt_node_offset_by_compatible (Tree, -1, "simple-framebuffer") >= 0)) {
    return -FDT_ERR_BADVALUE;
  }

  for (Index = 0; Index < ARRAY_SIZE (Gates); Index++) {
    Result = DisplayClock (Tree, Nodes[Gates[Index].Device], Cru,
                           Gates[Index].Name, &Clocks[2 * Index]);
    if (Result != 0) {
      return Result;
    }
  }

  for (Index = Vop; Index <= Hdmi; Index++) {
    Data = fdt_getprop (Tree, Nodes[Index], "power-domains", &Length);
    if ((Data == NULL) || (Length != 8)) {
      return -FDT_ERR_BADVALUE;
    }

    Domains[2 * Index]     = Data[0];
    Domains[2 * Index + 1] = Data[1];
  }

  // VOP2 is already fetching physical addresses. A deferred DRM probe
  // can enable translation before a replacement scanout has been mapped.
  // Keep only this VOP on the direct DMA path supported by Rockchip DRM.
  // Validate the dedicated zero-cell provider before touching the link.
  Mmu = fdt_path_offset (Tree, "/iommu@fdd97e00");
  if ((Mmu < 0) ||
      fdt_node_check_compatible (Tree, Nodes[Vop], "rockchip,rk3588-vop") ||
      fdt_node_check_compatible (Tree, Mmu, "rockchip,rk3588-iommu")) {
    return -FDT_ERR_BADVALUE;
  }

  Data = fdt_getprop (Tree, Mmu, "#iommu-cells", &Length);
  if ((Data == NULL) || (Length != sizeof (*Data)) || (*Data != 0)) {
    return -FDT_ERR_BADVALUE;
  }

  Data = fdt_getprop (Tree, Nodes[Vop], "iommus", &Length);
  if ((Data == NULL) || (Length != sizeof (*Data)) ||
      (fdt_node_offset_by_phandle (Tree, fdt32_to_cpu (*Data)) != Mmu)) {
    return -FDT_ERR_BADVALUE;
  }

  Result = fdt_nop_property (Tree, Nodes[Vop], "iommus");
  if (Result != 0) {
    return Result;
  }

  Result = LinkScanoutDomains (Source, Tree, Domains);
  if (Result != 0) {
    return Result;
  }

  // A kernel with VOP2 but no HDMI-QP can evict simplefb before
  // discovering it has no connectors. Keep the display master unbound
  // only on explicit request and only on this validated GOP copy.
  if (FixedFb) {
    int Master = fdt_path_offset (Tree, "/display-subsystem");

    if ((Master < 0) ||
        fdt_node_check_compatible (Tree, Master, "rockchip,display-subsystem")) {
      return -FDT_ERR_BADVALUE;
    }

    Result = fdt_setprop_string (Tree, Master, "status", "disabled");
    if (Result != 0) {
      return Result;
    }
  }

  Chosen = fdt_path_offset (Tree, "/chosen");
  AsciiSPrint (Path, sizeof (Path), "/chosen/framebuffer@%Lx", Mode->FrameBufferBase);
  Reg[0] = cpu_to_fdt64 (Mode->FrameBufferBase);
  Reg[1] = cpu_to_fdt64 (Bytes);
  Fb     = fdt_add_subnode (Tree, Chosen, Path + sizeof ("/chosen/") - 1);
  if (Fb < 0) {
    return Fb;
  }

  if (fdt_setprop_string (Tree, Fb, "compatible", "simple-framebuffer") ||
      fdt_setprop (Tree, Fb, "reg", Reg, sizeof (Reg)) ||
      fdt_setprop_u32 (Tree, Fb, "width", Info->HorizontalResolution) ||
      fdt_setprop_u32 (Tree, Fb, "height", Info->VerticalResolution) ||
      fdt_setprop_u32 (Tree, Fb, "stride", Info->PixelsPerScanLine * 4) ||
      fdt_setprop_string (Tree, Fb, "format", "x8r8g8b8") ||
      fdt_setprop_u32 (Tree, Fb, "display", Display) ||
      fdt_setprop (Tree, Fb, "clocks", Clocks, sizeof (Clocks)) ||
      fdt_setprop (Tree, Fb, "power-domains", &Domains[2], 2 * sizeof (UINT32)) ||
      fdt_setprop_u32 (Tree, Chosen, "#address-cells", 2) ||
      fdt_setprop_u32 (Tree, Chosen, "#size-cells", 2) ||
      fdt_setprop_empty (Tree, Chosen, "ranges") ||
      fdt_setprop_string (Tree, Chosen, "stdout-path", Path)) {
    return -FDT_ERR_NOSPACE;
  }

  return 0;
}

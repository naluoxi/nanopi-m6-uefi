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

// Always invoked on a scratch copy. Discard it on any missing dependency.
int
M6DescribeDisplay (
  IN VOID                               *Tree,
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE  *Mode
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
      fdt_setprop (Tree, Fb, "power-domains", Domains, sizeof (Domains)) ||
      fdt_setprop_u32 (Tree, Chosen, "#address-cells", 2) ||
      fdt_setprop_u32 (Tree, Chosen, "#size-cells", 2) ||
      fdt_setprop_empty (Tree, Chosen, "ranges") ||
      fdt_setprop_string (Tree, Chosen, "stdout-path", Path)) {
    return -FDT_ERR_NOSPACE;
  }

  return 0;
}

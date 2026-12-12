/** @file
  Board-scoped changes to a private copy of the NanoPi M6 V1 OS FDT.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Uefi.h>
#include <libfdt.h>
#include <M6Settings.h>

STATIC
int
SetNodeString (
  IN VOID *Fdt,
  IN CONST CHAR8 *Path,
  IN CONST CHAR8 *Compatible,
  IN CONST CHAR8 *Property,
  IN CONST CHAR8 *Value
  )
{
  int Node = fdt_path_offset (Fdt, Path);
  if (Node < 0) {
    return Node;
  }
  if (fdt_node_check_compatible (Fdt, Node, Compatible) != 0) {
    return -FDT_ERR_BADVALUE;
  }
  return fdt_setprop_string (Fdt, Node, Property, Value);
}

int
M6SetEmmcVisibility (
  IN VOID *Fdt,
  IN BOOLEAN Visible
  )
{
  return SetNodeString (Fdt, "/mmc@fe2e0000", "rockchip,rk3588-dwcmshc",
                        "status", Visible ? "okay" : "disabled");
}

int
M6PatchDeviceFdt (
  IN VOID *Fdt,
  IN UINT32 Policy
  )
{
  STATIC CONST CHAR8 *CONST Npu[] = { "/npu@fdab0000", "/npu@fdac0000", "/npu@fdad0000" };
  BOOLEAN Mainline;
  int Status;

  if ((Policy & ~M6_DEVICE_MASK) != 0 ||
      (Policy & (M6_USB_HOST | M6_USB_OTG)) == (M6_USB_HOST | M6_USB_OTG)) {
    return -FDT_ERR_BADVALUE;
  }

  Mainline = fdt_node_check_compatible (Fdt, 0, "friendlyarm,nanopi-m6") == 0;
  if (!Mainline && fdt_node_check_compatible (Fdt, 0, "friendlyelec,nanopi-m6") != 0) {
    return -FDT_ERR_BADVALUE;
  }

  if ((Policy & (M6_USB_HOST | M6_USB_OTG)) != 0) {
    Status = SetNodeString (Fdt, Mainline ? "/usb@fc000000" : "/usbdrd3_0/usb@fc000000",
                             "snps,dwc3", "dr_mode", (Policy & M6_USB_HOST) != 0 ? "host" : "otg");
    if (Status != 0) {
      return Status;
    }
  }

  if ((Policy & M6_GPU_DISABLED) != 0) {
    Status = SetNodeString (Fdt, "/gpu@fb000000",
                            Mainline ? "rockchip,rk3588-mali" : "arm,mali-bifrost",
                            "status", "disabled");
    if (Status != 0) {
      return Status;
    }
  }

  if ((Policy & M6_NPU_DISABLED) != 0) {
    for (UINTN Index = 0; Index < (Mainline ? sizeof (Npu) / sizeof (Npu[0]) : 1); Index++) {
      Status = SetNodeString (Fdt, Npu[Index],
                              Mainline ? "rockchip,rk3588-rknn-core" : "rockchip,rk3588-rknpu",
                              "status", "disabled");
      if (Status != 0) {
        return Status;
      }
    }
  }
  return 0;
}

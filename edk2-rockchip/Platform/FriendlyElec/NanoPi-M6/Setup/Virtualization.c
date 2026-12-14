/** @file
  Read-only CPU and current FDT capabilities. No inference about a future OS.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Setup.h"
#include <Guid/Fdt.h>
#include <libfdt.h>

STATIC
BOOLEAN
EnabledNode (
  IN CONST VOID *Tree,
  IN INT32      Node
  )
{
  CONST CHAR8 *Status;
  INT32       Size;

  while (Node >= 0) {
    Status = fdt_getprop (Tree, Node, "status", &Size);
    if ((Status != NULL) &&
        !((Size == 5 && CompareMem (Status, "okay", 5) == 0) ||
          (Size == 3 && CompareMem (Status, "ok", 3) == 0))) {
      return FALSE;
    }

    if (Node == 0) {
      return TRUE;
    }

    Node = fdt_parent_offset (Tree, Node);
  }

  return FALSE;
}

STATIC
BOOLEAN
HasNode (
  IN CONST VOID  *Tree,
  IN CONST CHAR8 *Compatible
  )
{
  INT32 Node;

  Node = -1;
  while ((Node = fdt_node_offset_by_compatible (Tree, Node, Compatible)) >= 0) {
    if (EnabledNode (Tree, Node)) {
      return TRUE;
    }
  }

  return FALSE;
}

STATIC
UINTN
MappedPcieHosts (
  IN CONST VOID *Tree
  )
{
  INT32         Host;
  INT32         Size;
  INT32         Target;
  CONST fdt32_t *Map;
  UINTN         Count;

  Count = 0;
  Host  = -1;
  while ((Host = fdt_node_offset_by_prop_value (Tree, Host, "device_type", "pci", 4)) >= 0) {
    Map = fdt_getprop (Tree, Host, "iommu-map", &Size);
    // M6 PCIe maps contain four cells per entry, including one StreamID.
    if ((Map == NULL) || (Size % 16 != 0) || !EnabledNode (Tree, Host)) {
      continue;
    }

    for (; Size >= 16; Size -= 16, Map += 4) {
      Target = fdt_node_offset_by_phandle (Tree, fdt32_to_cpu (Map[1]));
      if ((Target >= 0) && (fdt32_to_cpu (Map[3]) != 0) &&
          (fdt_node_check_compatible (Tree, Target, "arm,smmu-v3") == 0) &&
          EnabledNode (Tree, Target)) {
        Count++;
        break;
      }
    }
  }

  return Count;
}

VOID
VirtualizationValue (
  IN UINTN Field,
  OUT CHAR16 *Value
  )
{
  UINT64 Register;
  VOID   *Tree;

  switch (Field) {
    case 0:
      __asm__ volatile ("mrs %0, CurrentEL" : "=r" (Register));
      UnicodeSPrint (Value, 200, L"EL%u", (UINT32)((Register >> 2) & 3));
      return;
    case 1:
      __asm__ volatile ("mrs %0, ID_AA64PFR0_EL1" : "=r" (Register));
      StrCpyS (Value, 100, ((Register >> 8) & 15) ? L"Supported" : L"Absent");
      return;
    case 2:
      __asm__ volatile ("mrs %0, ID_AA64MMFR1_EL1" : "=r" (Register));
      StrCpyS (Value, 100, ((Register >> 8) & 15) ? L"Supported" : L"Absent");
      return;
  }

  if (EFI_ERROR (EfiGetSystemConfigurationTable (&gFdtTableGuid, &Tree)) ||
      (Tree == NULL) || (fdt_check_header (Tree) != 0)) {
    StrCpyS (Value, 100, L"No active FDT");
    return;
  }

  switch (Field) {
    case 3:
      StrCpyS (Value, 100, HasNode (Tree, "arm,gic-v3") ? L"Present" : L"Not listed");
      break;
    case 4:
      StrCpyS (Value, 100, HasNode (Tree, "arm,smmu-v3") ? L"Present" : L"Not listed");
      break;
    case 5:
      UnicodeSPrint (Value, 200, L"%u", (UINT32)MappedPcieHosts (Tree));
      break;
  }
}

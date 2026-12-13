// SPDX-License-Identifier: BSD-2-Clause-Patent
#ifndef M6_BOOT_POLICY_H
#define M6_BOOT_POLICY_H
#include <Uefi.h>
#include <Library/UefiBootManagerLib.h>

#define M6_POLICY_NAME L"M6BootPolicy"
enum { Disabled, DiskGroup, UsbGroup, NetGroup, AllGroups };
typedef struct {
  UINT32 Id;
  UINT16 Rank;
  UINT16 Group;
} M6_POSITION;

typedef struct {
  UINT32 Version;
  UINT8 Legacy[4];
  M6_POSITION Positions[64]; // Only discovered files need positions outside BootOrder.
  UINT64 Slot[32]; // Zero, group, or a canonical device path key with bit 63 set.
} M6_POLICY;

UINT64 M6TargetKey (EFI_DEVICE_PATH_PROTOCOL *Path);
UINTN M6Owner (M6_POLICY *Policy, UINT64 Key, UINTN Group);
EFI_BOOT_MANAGER_LOAD_OPTION *
M6Inventory (M6_POLICY *Policy, UINTN Filter, UINT16 *Order, UINTN Length, UINTN *Count,
             UINTN Ends[AllGroups]);

VOID M6Decode (M6_POLICY *Policy, CONST VOID *Data, UINTN Size);
UINT32 M6Identity (EFI_DEVICE_PATH_PROTOCOL *Path);
EFI_BOOT_MANAGER_LOAD_OPTION *
M6Candidates (M6_POLICY *Policy, UINTN Filter, UINT16 *Order, UINTN Length, UINTN *Count);
EFI_BOOT_MANAGER_LOAD_OPTION *M6Automatic (UINTN *Count);
#endif

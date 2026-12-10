/** @file
  Dispatch Recovery from the independent EFI System Partition.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "RecoveryPath.h"
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootManagerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/M6RecoveryFdt.h>

EFI_STATUS
EFIAPI
RecoveryBootEntry (
  IN EFI_HANDLE ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_STATUS Status;
  EFI_STATUS Restore;
  EFI_DEVICE_PATH_PROTOCOL *Path;
  EFI_HANDLE Child;
  M6_RECOVERY_FDT_PROTOCOL *Fdt;

  EfiBootManagerConnectAll ();
  Status = FindRecoveryPath (&Path);
  if (EFI_ERROR (Status)) {
    Print (L"System Recovery media or loader unavailable: %r\r\n", Status);
    return Status;
  }

  Status = gBS->LocateProtocol (&gM6RecoveryFdtProtocolGuid, NULL, (VOID **)&Fdt);
  if (!EFI_ERROR (Status)) {
    Status = Fdt->Begin ();
    if (!EFI_ERROR (Status)) {
      Status = gBS->LoadImage (FALSE, ImageHandle, Path, NULL, 0, &Child);
      if (!EFI_ERROR (Status)) {
        Status = gBS->StartImage (Child, NULL, NULL);
      }
      Restore = Fdt->End ();
      if (EFI_ERROR (Restore)) {
        Status = Restore;
      }
    }
  }
  FreePool (Path);
  Print (L"System Recovery returned: %r\r\n", Status);
  return EFI_ERROR (Status) ? Status : EFI_ABORTED;
}

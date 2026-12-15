/** @file
  Dispatch Recovery from the independent EFI System Partition.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "RecoveryPath.h"
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/PartitionInfo.h>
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

  STATIC CONST EFI_GUID RescueEsp =
    { 0x57ba6f76, 0xd548, 0x480c, { 0xa5, 0x8e, 0x58, 0xaf, 0x92, 0x27, 0xdd, 0x63 } };
  EFI_LOADED_IMAGE_PROTOCOL *Loaded;
  EFI_PARTITION_INFO_PROTOCOL *Info;

  EfiBootManagerConnectAll ();
  // A removable rescue dispatcher must never select the internal live image.
  if (!EFI_ERROR (gBS->HandleProtocol (ImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&Loaded)) &&
      Loaded->DeviceHandle != NULL &&
      !EFI_ERROR (gBS->HandleProtocol (Loaded->DeviceHandle, &gEfiPartitionInfoProtocolGuid, (VOID **)&Info)) &&
      Info->Type == PARTITION_TYPE_GPT && Info->System &&
      CompareGuid (&Info->Info.Gpt.UniquePartitionGUID, &RescueEsp)) {
    Path = FileDevicePath (Loaded->DeviceHandle, L"\\EFI\\NanoPi\\Rescue.efi");
    Status = Path == NULL ? EFI_OUT_OF_RESOURCES : EFI_SUCCESS;
  } else {
    Status = FindRecoveryPath (&Path, TRUE);
  }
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

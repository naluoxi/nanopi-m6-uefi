/** @file
  Locate and check the dedicated Recovery loader without touching any disk data.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "RecoveryPath.h"
#include <Library/BaseCryptLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/PartitionInfo.h>
#include <Protocol/SimpleFileSystem.h>

STATIC CONST EFI_GUID mRecoveryEsp =
  { 0x3b49a761, 0xd3b5, 0x4b20, { 0xb0, 0x78, 0x6e, 0x9d, 0x76, 0x7e, 0xf3, 0xec } };
STATIC CHAR16 mLoader[] = L"\\EFI\\NanoPi\\Recovery.efi";

STATIC CHAR16 mAlternate[] = L"\\EFI\\NanoPi\\RecoveryB.efi";

// Marker is a consistency check. The offline updater authenticates both files.
STATIC
BOOLEAN
UseAlternate (EFI_FILE_PROTOCOL *Root)
{
  EFI_FILE_PROTOCOL *File;
  UINT8 Marker[37];
  UINT8 Digest[32];
  UINT8 *Buffer;
  VOID *Hash;
  UINTN Size = sizeof (Marker);
  BOOLEAN Valid;
  UINTN Total = 0;

  if (EFI_ERROR (Root->Open (Root, &File, L"\\EFI\\NanoPi\\active.b", EFI_FILE_MODE_READ, 0))) {
    return FALSE;
  }
  Valid = !EFI_ERROR (File->Read (File, &Size, Marker)) && Size == 36 && !CompareMem (Marker, "M6RB", 4);
  File->Close (File);
  if (!Valid || EFI_ERROR (Root->Open (Root, &File, mAlternate, EFI_FILE_MODE_READ, 0))) {
    return FALSE;
  }
  Hash = AllocatePool (Sha256GetContextSize ());
  Buffer = AllocatePool (SIZE_1MB);
  Valid = Hash != NULL && Buffer != NULL && Sha256Init (Hash);
  while (Valid) {
    Size = SIZE_1MB;
    Valid = !EFI_ERROR (File->Read (File, &Size, Buffer));
    if (!Valid || Size == 0) {
      break;
    }
    Total += Size;
    Valid = Total <= SIZE_256MB && Sha256Update (Hash, Buffer, Size);
  }
  Valid = Valid && Total > 0 && Sha256Final (Hash, Digest) && !CompareMem (Digest, Marker + 4, sizeof (Digest));
  if (Hash != NULL) {
    FreePool (Hash);
  }
  if (Buffer != NULL) {
    FreePool (Buffer);
  }
  File->Close (File);
  return Valid;
}

EFI_STATUS
FindRecoveryPath (
  OUT EFI_DEVICE_PATH_PROTOCOL **Path,
  IN BOOLEAN Dispatch
  )
{
  CHAR16 *Loader = mLoader;
  EFI_HANDLE *Handles;
  EFI_HANDLE Found = NULL;
  EFI_PARTITION_INFO_PROTOCOL *Info;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root;
  EFI_FILE_PROTOCOL *File;
  EFI_STATUS Status;
  UINTN Count;

  *Path = NULL;
  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = EFI_NOT_FOUND;
  for (UINTN Index = 0; Index < Count; Index++) {
    if (!EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiPartitionInfoProtocolGuid, (VOID **)&Info)) &&
        Info->Type == PARTITION_TYPE_GPT && Info->System &&
        CompareGuid (&Info->Info.Gpt.UniquePartitionGUID, &mRecoveryEsp)) {
      if (Found != NULL) {
        Status = EFI_ACCESS_DENIED;
        break;
      }
      Found = Handles[Index];
      Status = EFI_SUCCESS;
    }
  }
  FreePool (Handles);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = gBS->HandleProtocol (Found, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
  if (!EFI_ERROR (Status)) {
    Status = Fs->OpenVolume (Fs, &Root);
    if (!EFI_ERROR (Status)) {
      if (Dispatch && UseAlternate (Root)) {
        Loader = mAlternate;
      }
      Status = Root->Open (Root, &File, Loader, EFI_FILE_MODE_READ, 0);
      Root->Close (Root);
      if (!EFI_ERROR (Status)) {
        File->Close (File);
        *Path = FileDevicePath (Found, Loader);
        Status = *Path == NULL ? EFI_OUT_OF_RESOURCES : EFI_SUCCESS;
      }
    }
  }
  return Status;
}

/** @file Authenticated, fixed range M6 V1 FIT replacement.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Setup.h"
#include "UpdateKey.h"
#include <Library/BaseCryptLib.h>
#include <Library/FileHandleLib.h>
#include <Protocol/BlockIo.h>

#define START   1048576U
#define LIMIT   6294016U
#define IMAGE   6915584U
#define LENGTH  (LIMIT - START)
#define PREFIX  2560U

STATIC
BOOLEAN
OnBus (EFI_HANDLE Handle, UINT8 Bus)
{
  EFI_DEVICE_PATH_PROTOCOL *P = DevicePathFromHandle (Handle);
  while (P != NULL && !IsDevicePathEnd (P)) {
    if (DevicePathType (P) == MESSAGING_DEVICE_PATH && DevicePathSubType (P) == Bus) {
      return TRUE;
    }
    P = NextDevicePathNode (P);
  }
  return FALSE;
}

STATIC
BOOLEAN
Matches (UINT8 *Data, UINTN Size, UINT8 *Expected)
{
  UINT8 Digest[32];
  return Sha256HashAll (Data, Size, Digest) && CompareMem (Digest, Expected, 32) == 0;
}

STATIC
BOOLEAN
Authenticate (UINT8 *P)
{
  UINT8 Digest[32];
  STATIC CONST UINT8 Exponent[] = { 1, 0, 1 };
  STATIC UINT8 Layout[] = {
    0xaf,0x36,0x43,0x96,0x62,0x36,0x2b,0xaa,0x32,0x76,0x5c,0xbf,0x1d,0xac,0x8d,0xde,
    0x6d,0x99,0x5c,0x4f,0xf0,0x4e,0xaa,0xfb,0xa4,0x6f,0x2e,0x84,0xe2,0x30,0x90,0xae
  };
  UINT8 Fit[PREFIX];
  VOID *Rsa;
  BOOLEAN Ok;
  if (CompareMem (P, "M6V1FIT", 8) || ReadUnaligned32 ((UINT32 *)(P + 8)) != 1 ||
      ReadUnaligned32 ((UINT32 *)(P + 12)) != START ||
      ReadUnaligned32 ((UINT32 *)(P + 16)) != LENGTH ||
      !IsZeroBuffer (P + 156, 100) || !Matches (P + 512, LENGTH, P + 60) ||
      !Sha256HashAll (P, 256, Digest)) {
    return FALSE;
  }
  CopyMem (Fit, P + 512, PREFIX);
  ZeroMem (Fit + 108, 4);
  ZeroMem (Fit + 372, 32);
  if (!Matches (Fit, PREFIX, Layout) || !Matches (P + 512 + PREFIX, LENGTH - PREFIX, P + 512 + 372)) {
    return FALSE;
  }
  Rsa = RsaNew ();
  if (Rsa == NULL) {
    return FALSE;
  }
  Ok = RsaSetKey (Rsa, RsaKeyN, mUpdateKey, sizeof (mUpdateKey)) &&
       RsaSetKey (Rsa, RsaKeyE, Exponent, sizeof (Exponent)) &&
       RsaPkcs1Verify (Rsa, Digest, sizeof (Digest), P + 256, 256);
  RsaFree (Rsa);
  return Ok;
}

STATIC
EFI_STATUS
ReadExact (EFI_FILE_PROTOCOL *Root, CHAR16 *Path, UINT8 *Data, UINTN Bytes)
{
  EFI_FILE_PROTOCOL *File;
  UINT64 Length;
  UINTN Count = Bytes;
  EFI_STATUS Status = Root->Open (Root, &File, Path, EFI_FILE_MODE_READ, 0);
  if (!EFI_ERROR (Status)) {
    Status = FileHandleGetSize (File, &Length);
    if (!EFI_ERROR (Status)) {
      Status = Length == Bytes ? File->Read (File, &Count, Data) : EFI_BAD_BUFFER_SIZE;
      if (Count != Bytes) {
        Status = EFI_DEVICE_ERROR;
      }
    }
    File->Close (File);
  }
  return Status;
}

STATIC
EFI_STATUS
Backup (EFI_FILE_PROTOCOL *Root, UINT8 *Old, UINT8 *Check)
{
  EFI_FILE_PROTOCOL *File;
  CHAR16 Name[40];
  UINT8 Hash[32];
  UINTN Count = LENGTH;
  EFI_STATUS Status;
  if (!Sha256HashAll (Old, LENGTH, Hash)) {
    return EFI_DEVICE_ERROR;
  }
  UnicodeSPrint (Name, sizeof (Name), L"\\M6-%016lx.fit", ReadUnaligned64 ((UINT64 *)Hash));
  Status = ReadExact (Root, Name, Check, LENGTH);
  if (Status == EFI_NOT_FOUND) {
    Status = Root->Open (Root, &File, Name, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
    if (!EFI_ERROR (Status)) {
      Status = File->Write (File, &Count, Old);
      if (!EFI_ERROR (Status)) {
        Status = File->Flush (File);
      }
      File->Close (File);
      if (!EFI_ERROR (Status) && Count == LENGTH) {
        Status = ReadExact (Root, Name, Check, LENGTH);
      } else {
        return EFI_DEVICE_ERROR;
      }
    }
  }
  return EFI_ERROR (Status) ? Status : (CompareMem (Old, Check, LENGTH) ? EFI_CRC_ERROR : EFI_SUCCESS);
}

STATIC
EFI_STATUS
Replace (EFI_BLOCK_IO_PROTOCOL *Io, UINT32 Id, UINT8 *Fit, UINT8 *Check)
{
  // One fixed slot. Header last reduces exposure but cannot guarantee atomicity.
  for (UINTN Pass = 0; Pass < 2; Pass++) {
    UINTN Offset = Pass == 0 ? PREFIX : 0;
    UINTN Bytes = Pass == 0 ? LENGTH - PREFIX : PREFIX;
    EFI_LBA Lba = (START + Offset) / 512;
    EFI_STATUS Status = Io->WriteBlocks (Io, Id, Lba, Bytes, Fit + Offset);
    if (EFI_ERROR (Status) || EFI_ERROR (Io->FlushBlocks (Io)) ||
        EFI_ERROR (Io->ReadBlocks (Io, Id, Lba, Bytes, Check)) ||
        CompareMem (Check, Fit + Offset, Bytes)) {
      return EFI_DEVICE_ERROR;
    }
  }
  return EFI_SUCCESS;
}

STATIC
BOOLEAN
LayoutOk (UINT8 *Base)
{
  STATIC CONST UINT32 Start[] = { 2048, 32768, 65536, 1114112 };
  STATIC CONST UINT32 End[] = { 18431, 36863, 1114111, 7405567 };
  UINT32 Crc;
  UINT8 Header[92];
  CopyMem (Header, Base + 512, sizeof (Header));
  ZeroMem (Header + 16, 4);
  if (CompareMem (Header, "EFI PART", 8) || ReadUnaligned32 ((UINT32 *)(Header + 12)) != sizeof (Header) ||
      ReadUnaligned64 ((UINT64 *)(Base + 584)) != 2 || ReadUnaligned32 ((UINT32 *)(Base + 592)) != 128 ||
      ReadUnaligned32 ((UINT32 *)(Base + 596)) != 128 ||
      EFI_ERROR (gBS->CalculateCrc32 (Header, sizeof (Header), &Crc)) ||
      Crc != ReadUnaligned32 ((UINT32 *)(Base + 528)) ||
      EFI_ERROR (gBS->CalculateCrc32 (Base + 1024, 128 * 128, &Crc)) ||
      Crc != ReadUnaligned32 ((UINT32 *)(Base + 600))) {
    return FALSE;
  }
  for (UINTN I = 0; I < ARRAY_SIZE (Start); I++) {
    if (ReadUnaligned64 ((UINT64 *)(Base + 1056 + I * 128)) != Start[I] ||
        ReadUnaligned64 ((UINT64 *)(Base + 1064 + I * 128)) != End[I]) {
      return FALSE;
    }
  }
  return TRUE;
}

STATIC
EFI_STATUS
Install (SETUP *S, EFI_FILE_PROTOCOL *Root, UINT8 *Pkg, UINT8 *Base, UINT8 *Check)
{
  EFI_HANDLE *Handles;
  EFI_BLOCK_IO_PROTOCOL *Io = NULL;
  UINTN Count;
  UINT32 Id;
  CHAR16 Prompt[192];
  CHAR8 Revision[9] = { 0 };
  EFI_STATUS Status = gBS->LocateHandleBuffer (ByProtocol, &gRockchipFirmwareBootDeviceProtocolGuid,
                                               NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  if (Count == 1 && OnBus (Handles[0], MSG_EMMC_DP)) {
    gBS->HandleProtocol (Handles[0], &gEfiBlockIoProtocolGuid, (VOID **)&Io);
  }
  FreePool (Handles);
  if (Io == NULL || Io->Media == NULL || Io->Media->LogicalPartition || Io->Media->ReadOnly ||
      Io->Media->BlockSize != 512 || Io->Media->IoAlign > 512 || Io->Media->LastBlock != 61079551) {
    return EFI_UNSUPPORTED;
  }
  Id = Io->Media->MediaId;
  Status = Io->ReadBlocks (Io, Id, 0, IMAGE, Base);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  if (!LayoutOk (Base) ||
      !Matches (Base + 32768, START - 32768, Pkg + 92) ||
      !Matches (Base + LIMIT, IMAGE - LIMIT, Pkg + 124)) {
    return EFI_INCOMPATIBLE_VERSION;
  }
  if (!CompareMem (Base + START, Pkg + 512, LENGTH)) {
    return EFI_ALREADY_STARTED;
  }
  CopyMem (Revision, Pkg + 20, 8);
  UnicodeSPrint (Prompt, sizeof (Prompt), L"Install signed build %a on eMMC? Keep power connected. Reset required.", Revision);
  if (!Confirm (&S->Console, L"Firmware Update", Prompt)) {
    return EFI_ABORTED;
  }
  Status = Backup (Root, Base + START, Check);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = Replace (Io, Id, Pkg + 512, Check);
  if (EFI_ERROR (Status)) {
    Message (&S->Console, L"Write failed", EFI_ERROR (Replace (Io, Id, Base + START, Check)) ?
             L"Rollback failed. Use MaskROM and the signed rescue image." : L"Previous firmware restored and verified.");
  }
  return Status;
}

STATIC
BOOLEAN
UpdateFile (SETUP *S, EFI_HANDLE Handle, EFI_FILE_PROTOCOL *Root, CHAR16 *Path, VOID *Context)
{
  UINTN Pages = EFI_SIZE_TO_PAGES (IMAGE);
  UINT8 *Buf;
  EFI_STATUS Status;
  if (!OnBus (Handle, MSG_USB_DP) && !OnBus (Handle, MSG_SD_DP)) {
    Message (&S->Console, L"Firmware Update", L"Select a writable USB or TF volume.");
    return TRUE;
  }
  Buf = AllocatePages (Pages * 3);
  if (Buf == NULL) {
    Status = EFI_OUT_OF_RESOURCES;
  } else {
    Status = ReadExact (Root, Path, Buf, LENGTH + 512);
    if (!EFI_ERROR (Status)) {
      Status = Authenticate (Buf) ? Install (S, Root, Buf, Buf + EFI_PAGES_TO_SIZE (Pages),
                                              Buf + EFI_PAGES_TO_SIZE (2 * Pages)) : EFI_SECURITY_VIOLATION;
    }
    FreePages (Buf, Pages * 3);
  }
  if (Status == EFI_SUCCESS) {
    Message (&S->Console, L"Update verified", L"Backup saved. Press Enter to restart.");
    gRT->ResetSystem (EfiResetCold, EFI_SUCCESS, 0, NULL);
  } else if (Status == EFI_ALREADY_STARTED) {
    Message (&S->Console, L"Firmware Update", L"Already installed. Signature and image verified.");
  } else if (Status != EFI_ABORTED) {
    StatusMessage (&S->Console, L"Firmware Update", Status);
  }
  return TRUE;
}

VOID
UpdateFirmware (SETUP *Setup)
{
  BrowseFiles (Setup, L".m6fw", L"Firmware Update Utility", FALSE, UpdateFile, NULL);
}

/** @file
  Versioned, checksummed two-slot resource storage on the firmware boot disk.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Library/M6LogoLib.h>
#include <M6Settings.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/BlockIo.h>
#include <Protocol/DiskIo.h>
#include <Protocol/PartitionInfo.h>

#define RESOURCE_VERSION 1
#define RESOURCE_BMP     1
#define RESOURCE_DELETED 2

typedef struct {
  UINT8  Magic[8];
  UINT32 Version;
  UINT32 Kind;
  UINT64 Sequence;
  UINT32 Bytes;
  UINT32 DataCrc;
  UINT32 HeaderCrc;
  UINT32 Reserved;
} RESOURCE_HEADER;

typedef struct {
  EFI_DISK_IO_PROTOCOL  *Disk;
  EFI_BLOCK_IO_PROTOCOL *Block;
  UINT32 MediaId;
  UINT32 BlockSize;
} RESOURCE_STORE;

STATIC CONST UINT8 mMagic[] = { 'M', '6', 'R', 'E', 'S', 'O', 'U', 'R' };

STATIC
EFI_STATUS
OpenStore (
  OUT RESOURCE_STORE *Store
  )
{
  EFI_HANDLE *Disks;
  EFI_HANDLE *Partitions;
  EFI_PARTITION_INFO_PROTOCOL *Info;
  EFI_BLOCK_IO_PROTOCOL *Block;
  EFI_DISK_IO_PROTOCOL *Disk;
  CONST EFI_DEVICE_PATH_PROTOCOL *Parent;
  CONST EFI_DEVICE_PATH_PROTOCOL *Child;
  EFI_STATUS Status;
  UINTN Count;
  UINTN DiskCount;
  UINTN Prefix;

  Status = gBS->LocateHandleBuffer (ByProtocol, &gRockchipFirmwareBootDeviceProtocolGuid, NULL, &DiskCount, &Disks);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Parent = DiskCount == 1 ? DevicePathFromHandle (Disks[0]) : NULL;
  FreePool (Disks);
  if (Parent == NULL || IsDevicePathEnd (Parent)) {
    return EFI_UNSUPPORTED;
  }
  Prefix = GetDevicePathSize (Parent) - END_DEVICE_PATH_LENGTH;
  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiPartitionInfoProtocolGuid, NULL, &Count, &Partitions);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = EFI_NOT_FOUND;
  for (UINTN Index = 0; Index < Count; Index++) {
    Child = DevicePathFromHandle (Partitions[Index]);
    if (Child == NULL || GetDevicePathSize (Child) <= Prefix + END_DEVICE_PATH_LENGTH ||
        CompareMem (Child, Parent, Prefix) != 0 ||
        EFI_ERROR (gBS->HandleProtocol (Partitions[Index], &gEfiPartitionInfoProtocolGuid, (VOID **)&Info)) ||
        Info->Type != PARTITION_TYPE_GPT || !CompareGuid (&Info->Info.Gpt.PartitionTypeGUID, &gM6ResourcePartitionGuid)) {
      continue;
    }
    if (Status != EFI_NOT_FOUND) {
      Status = EFI_ACCESS_DENIED;
      break;
    }
    if (EFI_ERROR (gBS->HandleProtocol (Partitions[Index], &gEfiDiskIoProtocolGuid, (VOID **)&Disk)) ||
        EFI_ERROR (gBS->HandleProtocol (Partitions[Index], &gEfiBlockIoProtocolGuid, (VOID **)&Block)) ||
        Block->Media == NULL || !Block->Media->MediaPresent || !Block->Media->LogicalPartition) {
      Status = EFI_NO_MEDIA;
      break;
    }

    UINT32 BlockSize = Block->Media->BlockSize;
    if ((BlockSize != 512 && BlockSize != 4096) ||
        Info->Info.Gpt.StartingLBA < (16U * 1024 * 1024) / BlockSize ||
        Block->Media->LastBlock < (2 * M6_LOGO_SLOT_BYTES) / BlockSize - 1) {
      Status = EFI_BAD_BUFFER_SIZE;
      break;
    }
    Store->Disk = Disk;
    Store->Block = Block;
    Store->MediaId = Block->Media->MediaId;
    Store->BlockSize = BlockSize;
    Status = EFI_SUCCESS;
  }
  FreePool (Partitions);
  return Status;
}

EFI_STATUS
M6LogoStoreStatus (VOID)
{
  RESOURCE_STORE Store;
  return OpenStore (&Store);
}

STATIC
EFI_STATUS
Header (
  IN RESOURCE_STORE *Store,
  IN UINTN Slot,
  OUT RESOURCE_HEADER *Item
  )
{
  EFI_STATUS Status;
  UINT32 Expected;
  UINT32 Actual;

  Status = Store->Disk->ReadDisk (Store->Disk, Store->MediaId, Slot * M6_LOGO_SLOT_BYTES,
                                 sizeof (*Item), Item);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  if (CompareMem (Item->Magic, mMagic, sizeof (mMagic)) != 0) {
    return EFI_NOT_FOUND;
  }
  Expected = Item->HeaderCrc;
  Item->HeaderCrc = 0;
  Status = gBS->CalculateCrc32 (Item, sizeof (*Item), &Actual);
  Item->HeaderCrc = Expected;
  if (EFI_ERROR (Status) || Expected != Actual) {
    return EFI_CRC_ERROR;
  }
  if (Item->Version != RESOURCE_VERSION) {
    return EFI_INCOMPATIBLE_VERSION;
  }
  if (Item->Sequence == 0 || Item->Reserved != 0 ||
      !((Item->Kind == RESOURCE_BMP && Item->Bytes > 0 && Item->Bytes <= M6_LOGO_MAX_FILE) ||
        (Item->Kind == RESOURCE_DELETED && Item->Bytes == 0 && Item->DataCrc == 0))) {
    return EFI_COMPROMISED_DATA;
  }
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
Latest (
  IN RESOURCE_STORE *Store,
  OUT RESOURCE_HEADER *Item,
  OUT UINTN *Slot
  )
{
  RESOURCE_HEADER A;
  RESOURCE_HEADER B;
  EFI_STATUS First = Header (Store, 0, &A);
  EFI_STATUS Second = Header (Store, 1, &B);

  if (First == EFI_INCOMPATIBLE_VERSION || Second == EFI_INCOMPATIBLE_VERSION) {
    return EFI_INCOMPATIBLE_VERSION;
  }
  if (EFI_ERROR (First) && First != EFI_NOT_FOUND && First != EFI_CRC_ERROR) {
    return First;
  }
  if (EFI_ERROR (Second) && Second != EFI_NOT_FOUND && Second != EFI_CRC_ERROR) {
    return Second;
  }
  if (EFI_ERROR (First) && EFI_ERROR (Second)) {
    return EFI_NOT_FOUND;
  }
  if (!EFI_ERROR (First) && !EFI_ERROR (Second) && A.Sequence == B.Sequence) {
    return EFI_COMPROMISED_DATA;
  }

  *Slot = !EFI_ERROR (First) && (EFI_ERROR (Second) || A.Sequence > B.Sequence) ? 0 : 1;
  *Item = *Slot == 0 ? A : B;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
ReadPayload (
  IN RESOURCE_STORE *Store,
  IN CONST RESOURCE_HEADER *Item,
  IN UINTN Slot,
  OUT VOID **Data
  )
{
  VOID *Buffer = AllocatePool (Item->Bytes);
  UINT32 Crc;
  EFI_STATUS Status;

  if (Buffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }
  Status = Store->Disk->ReadDisk (Store->Disk, Store->MediaId,
                                 Slot * M6_LOGO_SLOT_BYTES + Store->BlockSize, Item->Bytes, Buffer);
  if (!EFI_ERROR (Status)) {
    Status = gBS->CalculateCrc32 (Buffer, Item->Bytes, &Crc);
    if (!EFI_ERROR (Status) && Crc != Item->DataCrc) {
      Status = EFI_CRC_ERROR;
    }
  }
  if (EFI_ERROR (Status)) {
    FreePool (Buffer);
  } else {
    *Data = Buffer;
  }
  return Status;
}

EFI_STATUS
M6ReadLogo (
  OUT VOID **Data,
  OUT UINTN *Size
  )
{
  RESOURCE_STORE Store;
  RESOURCE_HEADER Item;
  UINTN Slot;
  EFI_STATUS Status = OpenStore (&Store);

  *Data = NULL;
  *Size = 0;
  if (!EFI_ERROR (Status)) {
    Status = Latest (&Store, &Item, &Slot);
  }
  if (EFI_ERROR (Status)) {
    return Status;
  }
  if (Item.Kind == RESOURCE_DELETED) {
    return EFI_NOT_FOUND;
  }
  Status = ReadPayload (&Store, &Item, Slot, Data);
  if (!EFI_ERROR (Status)) {
    *Size = Item.Bytes;
  }
  return Status;
}

STATIC
EFI_STATUS
WriteAndFlush (
  IN RESOURCE_STORE *Store,
  IN UINT64 Offset,
  IN UINTN Size,
  IN CONST VOID *Data
  )
{
  EFI_STATUS Status = Store->Disk->WriteDisk (Store->Disk, Store->MediaId, Offset, Size, (VOID *)Data);
  return EFI_ERROR (Status) ? Status : Store->Block->FlushBlocks (Store->Block);
}

EFI_STATUS
M6WriteLogo (
  IN CONST VOID *Data OPTIONAL,
  IN UINTN Size
  )
{
  RESOURCE_STORE Store;
  RESOURCE_HEADER Previous;
  RESOURCE_HEADER Verify;
  RESOURCE_HEADER *Next;
  UINTN Slot = 1;
  UINT64 Offset;
  UINT64 Sequence = 1;
  EFI_STATUS Status;
  VOID *Block;
  VOID *Check;
  UINT32 HeaderCrc;
  UINTN Width;
  UINTN Height;

  if (Data != NULL) {
    Status = M6InspectBmp (Data, Size, &Width, &Height);
    if (EFI_ERROR (Status)) {
      return Status;
    }
  } else if (Size != 0) {
    return EFI_INVALID_PARAMETER;
  }

  Status = OpenStore (&Store);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  if (Store.Block->Media->ReadOnly) {
    return EFI_WRITE_PROTECTED;
  }
  Status = Latest (&Store, &Previous, &Slot);
  if (Status != EFI_NOT_FOUND) {
    if (EFI_ERROR (Status)) {
      return Status;
    }
    if (Previous.Sequence == MAX_UINT64) {
      return EFI_VOLUME_FULL;
    }
    Sequence = Previous.Sequence + 1;
  }
  Slot ^= 1;
  Offset = Slot * M6_LOGO_SLOT_BYTES;
  Block = AllocateZeroPool (Store.BlockSize);
  if (Block == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  // Invalidate only the inactive slot, then publish its header last.
  Status = WriteAndFlush (&Store, Offset, Store.BlockSize, Block);
  if (EFI_ERROR (Status)) {
    goto Done;
  }
  Next = Block;
  CopyMem (Next->Magic, mMagic, sizeof (mMagic));
  Next->Version = RESOURCE_VERSION;
  Next->Kind = Data == NULL ? RESOURCE_DELETED : RESOURCE_BMP;
  Next->Sequence = Sequence;
  Next->Bytes = (UINT32)Size;
  if (Size != 0) {
    Status = WriteAndFlush (&Store, Offset + Store.BlockSize, Size, Data);
    if (EFI_ERROR (Status)) {
      goto Done;
    }
    Status = gBS->CalculateCrc32 ((VOID *)Data, Size, &Next->DataCrc);
    if (EFI_ERROR (Status)) {
      goto Done;
    }
    // Verify the payload before making it visible to a future boot.
    Status = ReadPayload (&Store, Next, Slot, &Check);
    if (EFI_ERROR (Status)) {
      goto Done;
    }
    FreePool (Check);
  }

  Status = gBS->CalculateCrc32 (Next, sizeof (*Next), &HeaderCrc);
  if (EFI_ERROR (Status)) {
    goto Done;
  }
  Next->HeaderCrc = HeaderCrc;
  Status = WriteAndFlush (&Store, Offset, Store.BlockSize, Block);
  if (!EFI_ERROR (Status)) {
    Status = Header (&Store, Slot, &Verify);
    if (!EFI_ERROR (Status) && CompareMem (&Verify, Next, sizeof (Verify)) != 0) {
      Status = EFI_DEVICE_ERROR;
    }
  }

Done:
  FreePool (Block);
  return Status;
}

UINT32
M6LogoMode (VOID)
{
  UINT32 Mode;
  UINTN Size = sizeof (Mode);
  EFI_STATUS Status = gRT->GetVariable (M6_LOGO_VARIABLE, &gM6SettingsGuid, NULL, &Size, &Mode);
  return EFI_ERROR (Status) || Size != sizeof (Mode) || Mode > M6_LOGO_OFF ? M6_LOGO_DEFAULT : Mode;
}

/** @file
  Block and filesystem inventory, EFI file picker and Shell launch.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "Setup.h"
#include "RecoveryPath.h"
#include <Guid/FileInfo.h>
#include <Guid/FileSystemInfo.h>
#include <Pi/PiFirmwareFile.h>
#include <Library/DxeServicesLib.h>
#include <Library/SortLib.h>
#include <Protocol/BlockIo.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>

#define REMOVABLE_ENTRY L"\\EFI\\BOOT\\BOOTAA64.EFI"

typedef struct {
  CHAR16 *Name;
  CHAR16 *Label;
  BOOLEAN Directory;
} FILE_CHOICE;

STATIC
INTN
EFIAPI
CompareChoices (
  IN CONST VOID *Left,
  IN CONST VOID *Right
  )
{
  CONST FILE_CHOICE *First = Left;
  CONST FILE_CHOICE *Second = Right;
  CONST CHAR16 *A = First->Name;
  CONST CHAR16 *B = Second->Name;

  if (First->Directory != Second->Directory) {
    return First->Directory ? -1 : 1;
  }

  while (*A != 0 && CharToUpper (*A) == CharToUpper (*B)) {
    A++;
    B++;
  }

  return (INTN)CharToUpper (*A) - (INTN)CharToUpper (*B);
}

STATIC
VOID
FreeChoices (
  IN FILE_CHOICE *Choices,
  IN UINTN Count
  )
{
  for (UINTN Index = 0; Index < Count; Index++) {
    FreePool (Choices[Index].Name);
    FreePool (Choices[Index].Label);
  }

  if (Choices != NULL) {
    FreePool (Choices);
  }
}

STATIC
BOOLEAN
FileSuffix (
  IN CONST CHAR16 *Name,
  IN CONST CHAR16 *Suffix
  )
{
  UINTN Length = StrLen (Name);
  UINTN Tail = StrLen (Suffix);

  if (Length <= Tail) {
    return FALSE;
  }
  Name += Length - Tail;
  while (*Suffix != 0) {
    if (CharToUpper (*Name++) != CharToUpper (*Suffix++)) {
      return FALSE;
    }
  }
  return TRUE;
}

STATIC
EFI_STATUS
ReadChoices (
  IN EFI_FILE_PROTOCOL *Folder,
  IN CONST CHAR16 *Extension,
  OUT FILE_CHOICE **Choices,
  OUT UINTN *Count
  )
{
  EFI_FILE_INFO *Entry;
  EFI_FILE_INFO *Larger;
  FILE_CHOICE *Expanded;
  FILE_CHOICE *Item;
  UINTN Capacity;
  UINTN Size;
  EFI_STATUS Status;
  BOOLEAN Directory;

  *Choices = NULL;
  *Count = 0;
  Capacity = 1024;
  Entry = AllocatePool (Capacity);
  if (Entry == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  for (;;) {
    Size = Capacity;
    Status = Folder->Read (Folder, &Size, Entry);
    if (Status == EFI_BUFFER_TOO_SMALL) {
      Larger = ReallocatePool (Capacity, Size, Entry);
      if (Larger == NULL) {
        Status = EFI_OUT_OF_RESOURCES;
        break;
      }

      Entry = Larger;
      Capacity = Size;
      continue;
    }

    if (EFI_ERROR (Status) || Size == 0) {
      break;
    }

    Directory = (Entry->Attribute & EFI_FILE_DIRECTORY) != 0;
    if (StrCmp (Entry->FileName, L".") == 0 || StrCmp (Entry->FileName, L"..") == 0 ||
        (!Directory && (Extension == NULL || !FileSuffix (Entry->FileName, Extension)))) {
      continue;
    }

    Expanded = ReallocatePool (*Count * sizeof (**Choices), (*Count + 1) * sizeof (**Choices), *Choices);
    if (Expanded == NULL) {
      Status = EFI_OUT_OF_RESOURCES;
      break;
    }

    *Choices = Expanded;
    Item = &Expanded[*Count];
    Item->Name = AllocateCopyPool (StrSize (Entry->FileName), Entry->FileName);
    Size = StrSize (Entry->FileName) + 2 * sizeof (CHAR16);
    Item->Label = AllocatePool (Size);
    if (Item->Name == NULL || Item->Label == NULL) {
      if (Item->Name != NULL) {
        FreePool (Item->Name);
      }

      if (Item->Label != NULL) {
        FreePool (Item->Label);
      }

      Status = EFI_OUT_OF_RESOURCES;
      break;
    }

    Item->Directory = Directory;
    UnicodeSPrint (Item->Label, Size, Directory ? L"[%s]" : L"%s", Item->Name);
    (*Count)++;
  }

  FreePool (Entry);
  if (!EFI_ERROR (Status) && *Count > 1) {
    PerformQuickSort (*Choices, *Count, sizeof (**Choices), CompareChoices);
  }

  return Status;
}

VOID
DescribeDevice (
  IN EFI_DEVICE_PATH_PROTOCOL *Path OPTIONAL,
  IN EFI_FILE_PROTOCOL *Root OPTIONAL,
  OUT CHAR16 *Label,
  IN UINTN LabelSize
  )
{
  EFI_DEVICE_PATH_PROTOCOL *Node;
  EFI_DEVICE_PATH_PROTOCOL *Remaining;
  EFI_HANDLE Handle;
  EFI_BLOCK_IO_PROTOCOL *Block;
  EFI_FILE_SYSTEM_INFO *Info = NULL;
  CONST CHAR16 *Type = L"EFI device";
  CONST CHAR16 *Name = NULL;
  UINTN InfoSize = 0;
  UINT64 Bytes = 0;

  if (Path != NULL) {
    for (Node = Path; !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) {
      if (DevicePathType (Node) == MESSAGING_DEVICE_PATH) {
        switch (DevicePathSubType (Node)) {
          case MSG_USB_DP:
          case MSG_USB_CLASS_DP:
          case MSG_USB_WWID_DP:
            Type = L"USB";
            break;
          case MSG_NVME_NAMESPACE_DP:
            Type = L"NVMe";
            break;
          case MSG_SD_DP:
            Type = L"SD / TF";
            break;
          case MSG_EMMC_DP:
            Type = L"eMMC";
            break;
          case MSG_SATA_DP:
            Type = L"SATA";
            break;
          case MSG_SCSI_DP:
            Type = L"SCSI";
            break;
          case MSG_MAC_ADDR_DP:
          case MSG_URI_DP:
            Type = L"Network";
            break;
        }
      } else if (DevicePathType (Node) == MEDIA_DEVICE_PATH &&
                 DevicePathSubType (Node) == MEDIA_PIWG_FW_FILE_DP) {
        Type = L"Firmware";
      }
    }

    Remaining = Path;
    if (!EFI_ERROR (gBS->LocateDevicePath (&gEfiBlockIoProtocolGuid, &Remaining, &Handle)) &&
        !EFI_ERROR (gBS->HandleProtocol (Handle, &gEfiBlockIoProtocolGuid, (VOID **)&Block)) &&
        Block->Media != NULL && Block->Media->MediaPresent) {
      if (StrCmp (Type, L"EFI device") == 0) {
        Type = Block->Media->RemovableMedia ? L"Removable disk" : L"Disk";
      }

      Bytes = MultU64x32 (Block->Media->LastBlock + 1, Block->Media->BlockSize);
    }
  }

  if (Root != NULL && Root->GetInfo (Root, &gEfiFileSystemInfoGuid, &InfoSize, NULL) == EFI_BUFFER_TOO_SMALL &&
      InfoSize >= sizeof (EFI_FILE_SYSTEM_INFO)) {
    Info = AllocatePool (InfoSize);
    if (Info != NULL && !EFI_ERROR (Root->GetInfo (Root, &gEfiFileSystemInfoGuid, &InfoSize, Info))) {
      if (Info->VolumeLabel[0] != 0) {
        Name = Info->VolumeLabel;
      }

      Bytes = Info->VolumeSize;
    }
  }

  if (Bytes >= SIZE_1GB) {
    UnicodeSPrint (Label, LabelSize, L"%s%s%s, %Lu GiB", Type, Name != NULL ? L" / " : L"",
                   Name != NULL ? Name : L"", RShiftU64 (Bytes, 30));
  } else if (Bytes != 0) {
    UnicodeSPrint (Label, LabelSize, L"%s%s%s, %Lu MiB", Type, Name != NULL ? L" / " : L"",
                   Name != NULL ? Name : L"", RShiftU64 (Bytes, 20));
  } else {
    UnicodeSPrint (Label, LabelSize, L"%s%s%s", Type, Name != NULL ? L" / " : L"", Name != NULL ? Name : L"");
  }

  if (Info != NULL) {
    FreePool (Info);
  }
}

STATIC
VOID
PickFile (
  IN OUT SETUP *Setup,
  IN EFI_HANDLE Handle,
  IN EFI_FILE_PROTOCOL *Root,
  IN CONST CHAR16 *Extension,
  IN CONST CHAR16 *Title,
  IN BOOLEAN OfferFallback,
  IN SETUP_FILE_ACTION Action,
  IN VOID *ActionContext
  )
{
  EFI_FILE_PROTOCOL *Folder;
  EFI_FILE_PROTOCOL *Fallback;
  CHAR16 Path[512];
  CHAR16 Next[512];
  CHAR16 Context[640];
  CHAR16 Device[96];
  FILE_CHOICE *Choices;
  UINTN Count;
  UINTN Index;
  UINTN Pick;
  UINTN Prefix;
  CONST CHAR16 **Items;
  EFI_STATUS Status;
  BOOLEAN Done;
  BOOLEAN HasFallback;
  BOOLEAN AtRoot;
  BOOLEAN DefaultEntry;

  HasFallback = OfferFallback && !EFI_ERROR (Root->Open (Root, &Fallback, REMOVABLE_ENTRY, EFI_FILE_MODE_READ, 0));
  if (HasFallback) {
    Fallback->Close (Fallback);
  }

  DescribeDevice (DevicePathFromHandle (Handle), Root, Device, sizeof (Device));
  StrCpyS (Path, ARRAY_SIZE (Path), L"\\");
  for (;;) {
    Status = Root->Open (Root, &Folder, Path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR (Status)) {
      StatusMessage (&Setup->Console, L"Cannot open directory", Status);
      return;
    }

    Status = ReadChoices (Folder, Extension, &Choices, &Count);
    Folder->Close (Folder);
    if (EFI_ERROR (Status)) {
      FreeChoices (Choices, Count);
      StatusMessage (&Setup->Console, L"Cannot read directory", Status);
      return;
    }

    AtRoot = Path[1] == 0;
    DefaultEntry = HasFallback && AtRoot;
    Prefix = (!AtRoot || DefaultEntry) ? 1 : 0;
    if (Extension == NULL) {
      Prefix++;
    }
    Items = AllocatePool (MAX (1, Count + Prefix) * sizeof (*Items));
    if (Items == NULL) {
      FreeChoices (Choices, Count);
      return;
    }

    if (Prefix != 0) {
      Items[0] = DefaultEntry ? L"> Boot default EFI program on this device" : L"[..] Parent directory";
    }

    if (Extension == NULL) {
      Items[Prefix - 1] = L"> Save in this folder";
    }
    for (Index = 0; Index < Count; Index++) {
      Items[Index + Prefix] = Choices[Index].Label;
    }

    UnicodeSPrint (Context, sizeof (Context), L"%s  %s", Device, Path);
    Pick = PickListAt (&Setup->Console, Title, Context, Items, Count + Prefix, NULL);
    Done = Pick == MAX_UINTN && AtRoot;
    if (!AtRoot && (Pick == 0 || Pick == MAX_UINTN)) {
      Index = StrLen (Path) - 1;
      while (Index > 0 && Path[Index] != L'\\') {
        Index--;
      }

      Path[MAX (Index, 1)] = 0;
    } else if (Extension == NULL && Pick == Prefix - 1) {
      Done = Action (Setup, Handle, Root, Path, ActionContext);
    } else if (!Done) {
      if (DefaultEntry && Pick == 0) {
        StrCpyS (Next, ARRAY_SIZE (Next), REMOVABLE_ENTRY);
      } else {
        Index = Pick - Prefix;
        if (StrLen (Path) + StrLen (Choices[Index].Name) + 2 > ARRAY_SIZE (Next)) {
          Message (&Setup->Console, Title, L"Directory path exceeds the supported length.");
          FreePool (Items);
          FreeChoices (Choices, Count);
          continue;
        }

        UnicodeSPrint (Next, sizeof (Next), L"%s%s%s", Path,
                       StrLen (Path) == 1 ? L"" : L"\\", Choices[Index].Name);
      }

      if (Pick >= Prefix && Choices[Pick - Prefix].Directory) {
        StrCpyS (Path, ARRAY_SIZE (Path), Next);
      } else {
        Done = Action (Setup, Handle, Root, Next, ActionContext);
      }
    }

    FreePool (Items);
    FreeChoices (Choices, Count);
    if (Done) {
      return;
    }
  }
}

VOID
BrowseFiles (
  IN OUT SETUP *Setup,
  IN CONST CHAR16 *Extension,
  IN CONST CHAR16 *Title,
  IN BOOLEAN OfferFallback,
  IN SETUP_FILE_ACTION Action,
  IN VOID *Context
  )
{
  EFI_HANDLE *Handles;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root;
  UINTN Count;
  UINTN Index;
  UINTN Pick;
  CHAR16 **Items;
  CHAR16 Label[120];
  CHAR16 Device[96];
  EFI_STATUS Status;

  EfiBootManagerConnectAll ();
  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"No readable file systems", Status);
    return;
  }

  Items = AllocateZeroPool (Count * sizeof (*Items));
  if (Items == NULL) {
    FreePool (Handles);
    return;
  }

  for (Index = 0; Index < Count; Index++) {
    Root = NULL;
    if (!EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs))) {
      Fs->OpenVolume (Fs, &Root);
    }

    DescribeDevice (DevicePathFromHandle (Handles[Index]), Root, Device, sizeof (Device));
    if (Root != NULL) {
      Root->Close (Root);
    }

    UnicodeSPrint (Label, sizeof (Label), L"%u. %s", Index + 1, Device);
    Items[Index] = AllocateCopyPool (StrSize (Label), Label);
    if (Items[Index] == NULL) {
      break;
    }
  }

  if (Index == Count) {
    Pick = PickList (&Setup->Console, L"EFI file systems", (CONST CHAR16 *CONST *)Items, Count);
    if (Pick != MAX_UINTN) {
      Status = gBS->HandleProtocol (Handles[Pick], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
      if (!EFI_ERROR (Status)) {
        Status = Fs->OpenVolume (Fs, &Root);
      }

      if (EFI_ERROR (Status)) {
        StatusMessage (&Setup->Console, L"Cannot open file system", Status);
      } else {
        PickFile (Setup, Handles[Pick], Root, Extension, Title, OfferFallback, Action, Context);
        Root->Close (Root);
      }
    }
  }

  for (Index = 0; Index < Count; Index++) {
    if (Items[Index] != NULL) {
      FreePool (Items[Index]);
    }
  }

  FreePool (Items);
  FreePool (Handles);
}

STATIC
BOOLEAN
ChooseEfi (
  IN OUT SETUP *Setup,
  IN EFI_HANDLE Handle,
  IN EFI_FILE_PROTOCOL *Root,
  IN CHAR16 *Path,
  IN VOID *Context
  )
{
  BOOLEAN Create = *(BOOLEAN *)Context;
  EFI_DEVICE_PATH_PROTOCOL *DevicePath = FileDevicePath (Handle, Path);
  if (DevicePath != NULL) {
    if (Create || Confirm (&Setup->Console, L"Run EFI file?", Path)) {
      BootPath (Setup, DevicePath, Path, Create);
    }
    FreePool (DevicePath);
  }
  return Create;
}

VOID
BrowseEfi (
  IN OUT SETUP *Setup,
  IN BOOLEAN Create
  )
{
  if (Create && SettingsChanged (Setup)) {
    Message (&Setup->Console, L"Pending Changes", L"Save or discard pending changes before creating a Boot#### entry.");
    return;
  }

  BrowseFiles (Setup, L".efi", L"EFI File Browser", !Create, ChooseEfi, &Create);
}

EFI_STATUS
GetShellPath (
  OUT EFI_DEVICE_PATH_PROTOCOL **Path
  )
{
  return GetFileDevicePathFromAnyFv (&gUefiShellFileGuid, EFI_SECTION_PE32, 0, Path);
}

VOID
StartShell (
  IN OUT SETUP *Setup
  )
{
  EFI_DEVICE_PATH_PROTOCOL *Path;
  EFI_STATUS Status;

  Status = GetShellPath (&Path);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"UEFI Shell unavailable in the firmware", Status);
    return;
  }

  BootPath (Setup, Path, L"UEFI Shell", FALSE);
  FreePool (Path);
}

VOID
ShowStorage (
  IN OUT SETUP *Setup
  )
{
  EFI_HANDLE *Handles;
  EFI_BLOCK_IO_PROTOCOL *Block;
  EFI_STATUS Status;
  UINTN Count;
  UINTN Index;
  UINTN Used = 0;
  CHAR16 **Rows;
  CHAR16 Model[64];
  CHAR16 Device[72];
  CHAR16 Line[180];
  EFI_DEVICE_PATH_PROTOCOL *Path;

  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiBlockIoProtocolGuid, NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Storage inventory", Status);
    return;
  }

  Rows = AllocateZeroPool (Count * sizeof (*Rows));
  if (Rows == NULL) {
    FreePool (Handles);
    return;
  }

  for (Index = 0; Index < Count; Index++) {
    Status = gBS->HandleProtocol (Handles[Index], &gEfiBlockIoProtocolGuid, (VOID **)&Block);
    if (EFI_ERROR (Status) || Block->Media == NULL || Block->Media->LogicalPartition || !Block->Media->MediaPresent) {
      continue;
    }

    Path = DevicePathFromHandle (Handles[Index]);
    Model[0] = 0;
    NvmeModel (Path, Model, ARRAY_SIZE (Model));
    DescribeDevice (Path, NULL, Device, sizeof (Device));
    UnicodeSPrint (Line, sizeof (Line), L"%s  %s  %s", Device,
                   Block->Media->RemovableMedia ? L"Removable" : L"Fixed", Model);

    Rows[Used] = AllocateCopyPool (StrSize (Line), Line);
    if (Rows[Used] != NULL) {
      Used++;
    }
  }

  PickList (&Setup->Console, L"Detected storage devices", (CONST CHAR16 *CONST *)Rows, Used);
  for (Index = 0; Index < Used; Index++) {
    FreePool (Rows[Index]);
  }

  FreePool (Rows);
  FreePool (Handles);
}

VOID
FreeBootMedia (IN BOOT_MEDIA *Media OPTIONAL, IN UINTN Count)
{
  for (UINTN Index = 0; Index < Count; Index++) {
    FreePool (Media[Index].Path);
    FreePool (Media[Index].Label);
  }

  if (Media != NULL) {
    FreePool (Media);
  }
}

EFI_STATUS
DiscoverBootMedia (OUT BOOT_MEDIA **Media, OUT UINTN *Count)
{
  EFI_HANDLE *Handles;
  UINTN HandleCount;
  EFI_STATUS Status;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root;
  EFI_FILE_PROTOCOL *File;
  EFI_DEVICE_PATH_PROTOCOL *Path;
  CHAR16 Label[144];
  CHAR16 Device[96];

  *Count = 0;
  *Media = NULL;
  EfiBootManagerConnectAll ();
  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &HandleCount, &Handles);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  *Media = AllocateZeroPool (HandleCount * sizeof (**Media));
  if (*Media == NULL) {
    FreePool (Handles);
    return EFI_OUT_OF_RESOURCES;
  }

  for (UINTN Index = 0; Index < HandleCount; Index++) {
    Status = gBS->HandleProtocol (Handles[Index], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
    if (EFI_ERROR (Status) || EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
      continue;
    }

    Status = Root->Open (Root, &File, REMOVABLE_ENTRY, EFI_FILE_MODE_READ, 0);
    if (!EFI_ERROR (Status) && (File->GetInfo != NULL)) {
      UINT64 Storage[24];
      EFI_FILE_INFO *Information = (EFI_FILE_INFO *)Storage;
      UINTN Size = sizeof (Storage);

      // A directory named BOOTAA64.EFI is not a boot candidate.
      if (!EFI_ERROR (File->GetInfo (File, &gEfiFileInfoGuid, &Size, Information)) &&
          (Information->Attribute & EFI_FILE_DIRECTORY) != 0) {
        Status = EFI_NOT_FOUND;
      }

      File->Close (File);
    }

    if (!EFI_ERROR (Status)) {
      DescribeDevice (DevicePathFromHandle (Handles[Index]), Root, Device, sizeof (Device));
    }

    Root->Close (Root);
    if (EFI_ERROR (Status)) {
      continue;
    }

    Path = FileDevicePath (Handles[Index], REMOVABLE_ENTRY);
    if (Path == NULL) {
      continue;
    }

    UnicodeSPrint (Label, sizeof (Label), L"%s (media %u)", Device, *Count + 1);
    (*Media)[*Count].Label = AllocateCopyPool (StrSize (Label), Label);
    if ((*Media)[*Count].Label == NULL) {
      FreePool (Path);
      continue;
    }

    (*Media)[(*Count)++].Path = Path;
  }

  FreePool (Handles);
  return EFI_SUCCESS;
}

VOID
StartRecovery (
  IN OUT SETUP *Setup
  )
{
  EFI_DEVICE_PATH_PROTOCOL *Path;
  EFI_STATUS Status;

  EfiBootManagerConnectAll ();
  Status = FindRecoveryPath (&Path, FALSE);
  if (!EFI_ERROR (Status)) {
    FreePool (Path);
    Status = GetFileDevicePathFromAnyFv (&gM6RecoveryBootGuid, EFI_SECTION_PE32, 0, &Path);
  }
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"System Recovery unavailable", Status);
    return;
  }
  BootPath (Setup, Path, L"NanoPi System Recovery", FALSE);
  FreePool (Path);
}

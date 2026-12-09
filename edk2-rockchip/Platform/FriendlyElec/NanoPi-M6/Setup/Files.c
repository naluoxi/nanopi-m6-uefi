/** @file
  Block and filesystem inventory, EFI file picker and Shell launch.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "Setup.h"
#include <Guid/FileInfo.h>
#include <Pi/PiFirmwareFile.h>
#include <Library/DxeServicesLib.h>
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
EfiSuffix (
  IN CONST CHAR16 *Name
  )
{
  UINTN Length = StrLen (Name);
  return Length > 4 && Name[Length - 4] == L'.' &&
         CharToUpper (Name[Length - 3]) == L'E' &&
         CharToUpper (Name[Length - 2]) == L'F' &&
         CharToUpper (Name[Length - 1]) == L'I';
}

STATIC
EFI_STATUS
ReadChoices (
  IN EFI_FILE_PROTOCOL *Folder,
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
        (!Directory && !EfiSuffix (Entry->FileName))) {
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
  return Status;
}

STATIC
VOID
PickFile (
  IN OUT SETUP *Setup,
  IN EFI_HANDLE Handle,
  IN EFI_FILE_PROTOCOL *Root,
  IN BOOLEAN Create
  )
{
  EFI_FILE_PROTOCOL *Folder;
  EFI_FILE_PROTOCOL *Fallback;
  EFI_DEVICE_PATH_PROTOCOL *DevicePath;
  CHAR16 Path[512];
  CHAR16 Next[512];
  FILE_CHOICE *Choices;
  UINTN Count;
  UINTN Index;
  UINTN Pick;
  UINTN Prefix;
  CONST CHAR16 **Items;
  EFI_STATUS Status;
  BOOLEAN Done;
  BOOLEAN HasFallback;

  HasFallback = !EFI_ERROR (Root->Open (Root, &Fallback, REMOVABLE_ENTRY, EFI_FILE_MODE_READ, 0));
  if (HasFallback) {
    Fallback->Close (Fallback);
  }

  StrCpyS (Path, ARRAY_SIZE (Path), L"\\");
  for (;;) {
    Status = Root->Open (Root, &Folder, Path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR (Status)) {
      StatusMessage (&Setup->Console, L"Cannot open directory", Status);
      return;
    }

    Status = ReadChoices (Folder, &Choices, &Count);
    Folder->Close (Folder);
    if (EFI_ERROR (Status)) {
      FreeChoices (Choices, Count);
      StatusMessage (&Setup->Console, L"Cannot read directory", Status);
      return;
    }

    Prefix = (!Create && HasFallback && StrLen (Path) == 1) ? 2 : 1;
    Items = AllocatePool ((Count + Prefix) * sizeof (*Items));
    if (Items == NULL) {
      FreeChoices (Choices, Count);
      return;
    }

    Items[0] = L"[..] Parent directory";
    if (Prefix == 2) {
      Items[1] = L"> Boot default EFI program on this device";
    }

    for (Index = 0; Index < Count; Index++) {
      Items[Index + Prefix] = Choices[Index].Label;
    }

    Pick = PickList (&Setup->Console, Path, Items, Count + Prefix);
    Done = Pick == MAX_UINTN || (Pick == 0 && StrLen (Path) == 1);
    if (!Done && Pick == 0) {
      Index = StrLen (Path) - 1;
      while (Index > 0 && Path[Index] != L'\\') {
        Index--;
      }

      Path[MAX (Index, 1)] = 0;
    } else if (!Done) {
      if (Prefix == 2 && Pick == 1) {
        StrCpyS (Next, ARRAY_SIZE (Next), REMOVABLE_ENTRY);
      } else {
        Index = Pick - Prefix;
        if (StrLen (Path) + StrLen (Choices[Index].Name) + 2 > ARRAY_SIZE (Next)) {
          Message (&Setup->Console, L"EFI File Browser", L"Directory path exceeds the supported length.");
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
        DevicePath = FileDevicePath (Handle, Next);
        if (DevicePath != NULL) {
          BootPath (Setup, DevicePath, Next, Create);
          FreePool (DevicePath);
        }

        Done = TRUE;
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
BrowseEfi (
  IN OUT SETUP *Setup,
  IN BOOLEAN Create
  )
{
  EFI_HANDLE *Handles;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root;
  UINTN Count;
  UINTN Index;
  UINTN Pick;
  CHAR16 **Items;
  EFI_STATUS Status;

  if (Create && SettingsChanged (Setup)) {
    Message (&Setup->Console, L"Pending Changes", L"Save or discard pending changes before creating a Boot#### entry.");
    return;
  }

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
    Items[Index] = ConvertDevicePathToText (DevicePathFromHandle (Handles[Index]), TRUE, TRUE);
  }

  // Give unavailable paths a display label without copying a literal into owned memory.
  for (Index = 0; Index < Count; Index++) {
    if (Items[Index] == NULL) {
      Items[Index] = AllocateCopyPool (sizeof (L"UEFI file system"), L"UEFI file system");
      if (Items[Index] == NULL) {
        break;
      }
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
        PickFile (Setup, Handles[Pick], Root, Create);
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

VOID
StartShell (
  IN OUT SETUP *Setup
  )
{
  EFI_DEVICE_PATH_PROTOCOL *Path;
  EFI_STATUS Status;

  Status = GetFileDevicePathFromAnyFv (&gUefiShellFileGuid, EFI_SECTION_PE32, 0, &Path);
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
  CHAR16 *Path;
  CHAR16 Line[180];
  UINT64 MiB;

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

    Path = ConvertDevicePathToText (DevicePathFromHandle (Handles[Index]), TRUE, TRUE);
    MiB = RShiftU64 (MultU64x32 (Block->Media->LastBlock + 1, Block->Media->BlockSize), 20);
    UnicodeSPrint (Line, sizeof (Line), L"%Lu MiB  %s  %s", MiB,
                   Block->Media->RemovableMedia ? L"Removable" : L"Fixed", Path != NULL ? Path : L"Unknown");
    if (Path != NULL) {
      FreePool (Path);
    }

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
  CHAR16 *Text;
  CHAR16 Label[144];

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
    Root->Close (Root);
    if (EFI_ERROR (Status)) {
      continue;
    }

    File->Close (File);
    Path = FileDevicePath (Handles[Index], REMOVABLE_ENTRY);
    if (Path == NULL) {
      continue;
    }

    Text = ConvertDevicePathToText (DevicePathFromHandle (Handles[Index]), TRUE, TRUE);
    UnicodeSPrint (Label, sizeof (Label), L"Media boot %s", Text != NULL ? Text : L"(device path unavailable)");
    if (Text != NULL) {
      FreePool (Text);
    }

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

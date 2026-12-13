/** @file
  Standard Boot####, BootOrder, BootNext and one-time boot operations.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "Setup.h"
#include "RecoveryPath.h"
#include <Protocol/DiskInfo.h>
#include <Protocol/BlockIo.h>
#include <Protocol/ComponentName2.h>
#include <Protocol/NvmExpressPassthru.h>

STATIC CONST EFI_GUID mAutoOption =
  { 0x8108ac4e, 0x9f11, 0x4d59, { 0x85, 0x0e, 0xe2, 0x1a, 0x52, 0x2c, 0x59, 0xb2 } };

STATIC
BOOLEAN
Automatic (
  IN CONST EFI_BOOT_MANAGER_LOAD_OPTION *Option
  )
{
  return (Option->OptionalDataSize == sizeof (EFI_GUID)) &&
         CompareMem (Option->OptionalData, &mAutoOption, sizeof (EFI_GUID)) == 0;
}

STATIC
BOOLEAN
Protected (
  IN CONST EFI_BOOT_MANAGER_LOAD_OPTION *Option
  )
{
  return ((Option->Attributes & (LOAD_OPTION_CATEGORY | LOAD_OPTION_HIDDEN)) != 0);
}

STATIC
INTN
Find (
  IN EFI_BOOT_MANAGER_LOAD_OPTION *Items,
  IN UINTN Count,
  IN UINTN Number
  )
{
  UINTN Index;

  for (Index = 0; Index < Count; Index++) {
    if (Items[Index].OptionNumber == Number) {
      return (INTN)Index;
    }
  }

  return -1;
}

STATIC
EFI_STATUS
AddNamedOption (
  IN OUT EFI_BOOT_MANAGER_LOAD_OPTION **Items,
  IN OUT UINTN *Count,
  IN UINT16 Number
  )
{
  CHAR16 Name[9];
  EFI_BOOT_MANAGER_LOAD_OPTION Option;
  EFI_BOOT_MANAGER_LOAD_OPTION *Expanded;
  EFI_STATUS Status;

  if (Find (*Items, *Count, Number) >= 0) {
    return EFI_SUCCESS;
  }

  UnicodeSPrint (Name, sizeof (Name), L"Boot%04x", Number);
  Status = EfiBootManagerVariableToLoadOption (Name, &Option);
  if (EFI_ERROR (Status)) {
    // A stale BootOrder entry can point to an absent or malformed option.
    return Status == EFI_OUT_OF_RESOURCES ? Status : EFI_SUCCESS;
  }

  Expanded = ReallocatePool (*Count * sizeof (Option), (*Count + 1) * sizeof (Option), *Items);
  if (Expanded == NULL) {
    EfiBootManagerFreeLoadOption (&Option);
    return EFI_OUT_OF_RESOURCES;
  }

  *Items = Expanded;
  Expanded[(*Count)++] = Option;
  return EFI_SUCCESS;
}

STATIC
BOOLEAN
HexDigit (IN CHAR16 Digit)
{
  Digit = CharToUpper (Digit);
  return (Digit >= L'0' && Digit <= L'9') || (Digit >= L'A' && Digit <= L'F');
}

STATIC
EFI_STATUS
CollectOptions (
  IN SETUP *Setup,
  OUT EFI_BOOT_MANAGER_LOAD_OPTION **Items,
  OUT UINTN *Count
  )
{
  SETTING *Order;
  UINT16 *Numbers;
  UINTN Index;
  UINTN Size;
  UINTN Capacity;
  CHAR16 *Name;
  CHAR16 *Larger;
  EFI_GUID Guid;
  EFI_STATUS Status;

  *Count = 0;
  *Items = NULL;
  Order = &Setup->Settings[SettingOrder];
  Numbers = Order->Pending;
  for (Index = 0; Index < Order->PendingSize / sizeof (UINT16); Index++) {
    Status = AddNamedOption (Items, Count, Numbers[Index]);
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  Capacity = 64;
  Name = AllocateZeroPool (Capacity);
  if (Name == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  ZeroMem (&Guid, sizeof (Guid));
  for (;;) {
    Size = Capacity;
    Status = gRT->GetNextVariableName (&Size, Name, &Guid);
    if (Status == EFI_BUFFER_TOO_SMALL) {
      Larger = ReallocatePool (Capacity, Size, Name);
      if (Larger == NULL) {
        Status = EFI_OUT_OF_RESOURCES;
        break;
      }

      Name = Larger;
      Capacity = Size;
      continue;
    }

    if (EFI_ERROR (Status)) {
      break;
    }

    if (Size == sizeof (L"Boot0000") && CompareGuid (&Guid, &gEfiGlobalVariableGuid) &&
        StrnCmp (Name, L"Boot", 4) == 0 &&
        HexDigit (Name[4]) && HexDigit (Name[5]) && HexDigit (Name[6]) && HexDigit (Name[7])) {
      Status = AddNamedOption (Items, Count, (UINT16)StrHexToUintn (Name + 4));
      if (EFI_ERROR (Status)) {
        break;
      }
    }
  }

  FreePool (Name);
  return Status == EFI_NOT_FOUND ? EFI_SUCCESS : Status;
}

STATIC
EFI_STATUS
MoveOption (
  IN OUT SETTING *Order,
  IN UINT16 Number,
  IN UINT16 Neighbor
  )
{
  UINT16 *Numbers;
  UINTN Index;
  UINTN To;
  UINTN Count;

  if (Order->PendingSize % sizeof (UINT16) != 0) {
    return EFI_COMPROMISED_DATA;
  }

  Numbers = Order->Pending;
  Count = Order->PendingSize / sizeof (UINT16);
  for (Index = 0; Index < Count; Index++) {
    if (Numbers[Index] == Number) {
      break;
    }
  }

  if (Index == Count) {
    return EFI_NOT_FOUND;
  }

  for (To = 0; To < Count && Numbers[To] != Neighbor; To++) {
  }
  if (To == Count) {
    return EFI_NOT_FOUND;
  }

  Numbers[Index] = Numbers[To];
  Numbers[To] = Number;
  return EFI_SUCCESS;
}

VOID
ShowBootDetails (
  IN SETUP_CONSOLE *Console,
  IN CONST EFI_BOOT_MANAGER_LOAD_OPTION *Option OPTIONAL,
  IN EFI_DEVICE_PATH_PROTOCOL *Path,
  IN CONST CHAR16 *Label
  )
{
  CHAR16 *PathText;
  CHAR16 *Text;
  CHAR16 Id[48];
  UINTN Size;

  if (Option != NULL && Option->OptionNumber != LoadOptionNumberUnassigned) {
    UnicodeSPrint (Id, sizeof (Id), L"Boot%04x (%s)", Option->OptionNumber,
                   (Option->Attributes & LOAD_OPTION_ACTIVE) != 0 ? L"active" : L"inactive");
  } else {
    StrCpyS (Id, ARRAY_SIZE (Id), L"Session-only option");
  }

  PathText = ConvertDevicePathToText (Path, FALSE, FALSE);
  Size = StrSize (Id) + StrSize (Label) + (PathText != NULL ? StrSize (PathText) : sizeof (L"Not available")) +
         sizeof (L"\n\nEFI device path:\n");
  Text = AllocatePool (Size);
  if (Text != NULL) {
    UnicodeSPrint (Text, Size, L"%s\n%s\nEFI device path:\n%s", Id, Label,
                   PathText != NULL ? PathText : L"Not available");
    Message (Console, L"EFI device path", Text);
    FreePool (Text);
  }

  if (PathText != NULL) {
    FreePool (PathText);
  }
}

STATIC
BOOLEAN
IsFvAppPath (
  IN EFI_DEVICE_PATH_PROTOCOL *Path,
  IN CONST EFI_GUID *Guid
  )
{
  EFI_DEVICE_PATH_PROTOCOL *Node;

  for (Node = Path; !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) {
    if (DevicePathType (Node) == MEDIA_DEVICE_PATH &&
        DevicePathSubType (Node) == MEDIA_PIWG_FW_FILE_DP &&
        DevicePathNodeLength (Node) == sizeof (MEDIA_FW_VOL_FILEPATH_DEVICE_PATH) &&
        CompareGuid (&((MEDIA_FW_VOL_FILEPATH_DEVICE_PATH *)Node)->FvFileName, Guid)) {
      return TRUE;
    }
  }

  return FALSE;
}

STATIC
BOOLEAN
SamePath (
  IN EFI_DEVICE_PATH_PROTOCOL *First,
  IN EFI_DEVICE_PATH_PROTOCOL *Second
  )
{
  UINTN Size = GetDevicePathSize (First);

  return Size == GetDevicePathSize (Second) && CompareMem (First, Second, Size) == 0;
}

// Network Boot is a view over the ordered load options, never a Boot####.
// Use the controller path through MAC(), not a localized boot description.
STATIC
UINTN
AdapterPrefix (EFI_DEVICE_PATH_PROTOCOL *Path)
{
  EFI_DEVICE_PATH_PROTOCOL *Node;

  for (Node = Path; !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) {
    if (DevicePathType (Node) == MESSAGING_DEVICE_PATH &&
        DevicePathSubType (Node) == MSG_MAC_ADDR_DP &&
        DevicePathNodeLength (Node) == sizeof (MAC_ADDR_DEVICE_PATH)) {
      return (UINT8 *)NextDevicePathNode (Node) - (UINT8 *)Path;
    }
  }
  return 0;
}

STATIC
BOOLEAN
SameAdapter (EFI_DEVICE_PATH_PROTOCOL *A, EFI_DEVICE_PATH_PROTOCOL *B)
{
  UINTN Size = AdapterPrefix (A);
  return B != NULL && Size != 0 && Size == AdapterPrefix (B) && CompareMem (A, B, Size) == 0;
}

STATIC
EFI_DEVICE_PATH_PROTOCOL *
OnlyAdapter (EFI_BOOT_MANAGER_LOAD_OPTION *List, UINTN Count)
{
  EFI_DEVICE_PATH_PROTOCOL *First = NULL;
  UINTN I;

  for (I = 0; I < Count; I++) {
    if (AdapterPrefix (List[I].FilePath) != 0) {
      if (First != NULL && !SameAdapter (First, List[I].FilePath)) {
        return NULL;
      }
      First = List[I].FilePath;
    }
  }
  return First;
}

STATIC
EFI_DEVICE_PATH_PROTOCOL *
Adapter (EFI_BOOT_MANAGER_LOAD_OPTION *Item, EFI_DEVICE_PATH_PROTOCOL *Only)
{
  if (IsFvAppPath (Item->FilePath, &gM6NetworkBootGuid)) {
    // The embedded client chooses its own interface. Never bind it to
    // an arbitrary port when several adapters are available.
    return Only;
  }
  return AdapterPrefix (Item->FilePath) != 0 ? Item->FilePath : NULL;
}

// Identical models, partition numbers and labels can still refer to
// different ESPs. Show a short path tag only in that ambiguous case.
VOID
LoaderName (EFI_BOOT_MANAGER_LOAD_OPTION *List, UINTN Count, UINTN Index,
            CHAR16 *Text, UINTN Size, BOOLEAN Picker)
{
  CHAR16 Device[96];
  CHAR16 Other[96];
  CHAR16 Tag[16] = {0};
  UINTN I;
  EFI_BOOT_MANAGER_LOAD_OPTION *Option = &List[Index];

  CandidateLabel (Option->FilePath, Device, sizeof (Device));
  for (I = 0; I < Count; I++) {
    if (I == Index || StrCmp (List[I].Description, Option->Description) != 0) {
      continue;
    }
    CandidateLabel (List[I].FilePath, Other, sizeof (Other));
    if (StrCmp (Device, Other) == 0) {
      UnicodeSPrint (Tag, sizeof (Tag), L" #%08x", (UINT32)M6TargetKey (Option->FilePath));
      break;
    }
  }
  UnicodeSPrint (Text, Size, Picker ? L"%s%s  [%s]" : L"%s%s (%s)", Option->Description, Tag, Device);
}

BOOLEAN
OneTimeLabel (EFI_BOOT_MANAGER_LOAD_OPTION *List, UINTN Count, UINTN Index,
              CHAR16 *Label, UINTN Size)
{
  EFI_DEVICE_PATH_PROTOCOL *Only = OnlyAdapter (List, Count);
  EFI_DEVICE_PATH_PROTOCOL *Path = Adapter (&List[Index], Only);
  UINTN I;

  if (Path != NULL) {
    for (I = 0; I < Index; I++) {
      if (SameAdapter (Path, Adapter (&List[I], Only))) {
        return FALSE;
      }
    }
    if (Only != NULL) {
      UnicodeSPrint (Label, Size, L"> Network Boot  [Ethernet]");
    } else {
      UnicodeSPrint (Label, Size, L"> Network Boot  [Ethernet, Boot%04x]", List[Index].OptionNumber);
    }
  } else if (IsFvAppPath (List[Index].FilePath, &gUefiShellFileGuid)) {
    UnicodeSPrint (Label, Size, L"UEFI Shell  [Firmware]");
  } else {
    LoaderName (List, Count, Index, Label, Size, TRUE);
  }
  return TRUE;
}

STATIC
EFI_STATUS
RunOption (SETUP *Setup, EFI_BOOT_MANAGER_LOAD_OPTION *Option)
{
  gST->ConOut->SetAttribute (gST->ConOut, EFI_TEXT_ATTR (EFI_LIGHTGRAY, EFI_BLACK));
  gST->ConOut->ClearScreen (gST->ConOut);
  EfiBootManagerBoot (Option);
  Invalidate (&Setup->Console);
  return Option->Status;
}

VOID
OneTimeBoot (SETUP *Setup, EFI_BOOT_MANAGER_LOAD_OPTION *List, UINTN Count, UINTN Index)
{
  EFI_DEVICE_PATH_PROTOCOL *Only = OnlyAdapter (List, Count);
  EFI_DEVICE_PATH_PROTOCOL *Path = Adapter (&List[Index], Only);
  EFI_BOOT_MANAGER_LOAD_OPTION **Options;
  CONST CHAR16 **Names;
  CHAR16 (*Methods)[64];
  UINTN Used = 0;
  UINTN I;
  UINTN Choice;
  EFI_STATUS Status = EFI_NOT_FOUND;
  MAC_ADDR_DEVICE_PATH *Mac;
  UINT8 *Address;
  CHAR16 Hint[128];

  if (Path == NULL) {
    BootNow (Setup, &List[Index]);
    return;
  }
  Options = AllocatePool (Count * sizeof (*Options));
  Names = AllocatePool ((Count + 1) * sizeof (*Names));
  Methods = AllocatePool (Count * sizeof (*Methods));
  if (Options == NULL || Names == NULL || Methods == NULL) {
    StatusMessage (&Setup->Console, L"Network Boot", EFI_OUT_OF_RESOURCES);
    goto Done;
  }
  Names[0] = L"Auto (network priority order)";
  for (I = 0; I < Count; I++) {
    if (SameAdapter (Path, Adapter (&List[I], Only))) {
      CONST CHAR16 *Name = List[I].Description;
      CONST CHAR16 *Suffix = StrStr (Name, L" (MAC:");
      UINTN Length = StrLen (Name);

      // Compact EDK2's standard suffix only. Keep custom names and
      // URI-specific suffixes intact, and never edit the load option.
      if (IsFvAppPath (List[I].FilePath, &gM6NetworkBootGuid)) {
        Name = L"iPXE";
      } else if (Suffix != NULL && Suffix > Name && StrnCmp (Name, L"UEFI ", 5) == 0 &&
                 Name[Length - 1] == L')' && StrLen (Suffix) == 19 &&
                 (UINTN)(Suffix - Name) < ARRAY_SIZE (Methods[Used])) {
        StrnCpyS (Methods[Used], ARRAY_SIZE (Methods[Used]), Name, Suffix - Name);
        Name = Methods[Used];
      }
      Options[Used++] = &List[I];
      Names[Used] = Name;
    }
  }
  Mac = (MAC_ADDR_DEVICE_PATH *)((UINT8 *)Path + AdapterPrefix (Path) - sizeof (*Mac));
  Address = Mac->MacAddress.Addr;
  UnicodeSPrint (Hint, sizeof (Hint), L"MAC %02x:%02x:%02x:%02x:%02x:%02x\nSelect a method for this boot only.",
                 Address[0], Address[1], Address[2], Address[3], Address[4], Address[5]);
  Choice = Choose (&Setup->Console, L"Network Boot", Hint, Names, Used + 1, 0);
  if (Choice == 0) {
    for (I = 0; I < Used; I++) {
      Status = RunOption (Setup, Options[I]);
      if (!EFI_ERROR (Status) || Status == EFI_ABORTED || Status == EFI_SECURITY_VIOLATION) {
        break;
      }
    }
    if (EFI_ERROR (Status) && Status != EFI_ABORTED) {
      StatusMessage (&Setup->Console, L"Network Boot", Status);
    }
  } else if (Choice <= Used) {
    BootNow (Setup, Options[Choice - 1]);
  }
Done:
  if (Options != NULL) { FreePool (Options); }
  if (Names != NULL) { FreePool (Names); }
  if (Methods != NULL) { FreePool (Methods); }
}

VOID
BootNow (
  IN OUT SETUP *Setup,
  IN OUT EFI_BOOT_MANAGER_LOAD_OPTION *Option
  )
{
  RunOption (Setup, Option);
  if (EFI_ERROR (Option->Status)) {
    StatusMessage (&Setup->Console, L"EFI program returned", Option->Status);
  }
}

VOID
BootPath (
  IN OUT SETUP *Setup,
  IN EFI_DEVICE_PATH_PROTOCOL *Path,
  IN CONST CHAR16 *Label,
  IN BOOLEAN Create
  )
{
  EFI_BOOT_MANAGER_LOAD_OPTION Option;
  EFI_STATUS Status;
  CHAR16 Name[96];

  UnicodeSPrint (Name, sizeof (Name), L"%s", Label);
  if (Create && !EditText (&Setup->Console, L"New EFI boot entry - description", Name, ARRAY_SIZE (Name))) {
    return;
  }

  Status = EfiBootManagerInitializeLoadOption (&Option, LoadOptionNumberUnassigned,
                                              LoadOptionTypeBoot, LOAD_OPTION_ACTIVE,
                                              Create ? Name : (CHAR16 *)Label, Path, NULL, 0);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Cannot create EFI option", Status);
    return;
  }

  if (!Create) {
    BootNow (Setup, &Option);
  } else if (Confirm (&Setup->Console, L"Create Boot Entry", L"Write the new Boot#### and append it to BootOrder now?")) {
    Status = EfiBootManagerAddLoadOptionVariable (&Option, MAX_UINTN);
    if (!EFI_ERROR (Status)) {
      Status = SettingsDiscard (Setup);
    }

    StatusMessage (&Setup->Console, L"Create Boot Entry", Status);
  }

  EfiBootManagerFreeLoadOption (&Option);
}

STATIC
VOID
ManageOption (
  IN OUT SETUP *Setup,
  IN OUT EFI_BOOT_MANAGER_LOAD_OPTION *Option
  )
{
  CONST CHAR16 *Actions[] = { L"Show device path", L"Rename entry now", L"Toggle active now",
                              L"Delete entry now", L"Add to pending BootOrder" };
  UINTN Action;
  CHAR16 Name[96];
  CHAR16 *NewName;
  UINT16 Number;
  EFI_STATUS Status;
  SETTING *Order;
  UINT16 *Updated;

  Action = Choose (&Setup->Console, L"Boot entry actions", NULL, Actions,
                     (!Protected (Option) && !Automatic (Option)) ? ARRAY_SIZE (Actions) : 1, 0);
  if (Action == MAX_UINTN) {
    return;
  }

  if (Action == 0) {
    ShowBootDetails (&Setup->Console, Option, Option->FilePath, Option->Description);

    return;
  }

  if (Action == 4) {
    Order = &Setup->Settings[SettingOrder];
    if (Order->PendingSize % sizeof (UINT16) != 0) {
      StatusMessage (&Setup->Console, L"Invalid BootOrder", EFI_COMPROMISED_DATA);
      return;
    }

    for (UINTN Index = 0; Index < Order->PendingSize / sizeof (UINT16); Index++) {
      if (((UINT16 *)Order->Pending)[Index] == Option->OptionNumber) {
        Message (&Setup->Console, L"BootOrder", L"This option is already in BootOrder.");
        return;
      }
    }

    Updated = ReallocatePool (Order->PendingSize, Order->PendingSize + sizeof (UINT16), Order->Pending);
    if (Updated == NULL) {
      StatusMessage (&Setup->Console, L"BootOrder", EFI_OUT_OF_RESOURCES);
      return;
    }

    Updated[Order->PendingSize / sizeof (UINT16)] = (UINT16)Option->OptionNumber;
    Order->PendingSize += sizeof (UINT16);
    Order->Pending = Updated;
    return;
  }

  if (SettingsChanged (Setup)) {
    Message (&Setup->Console, L"Pending Changes", L"Save or discard pending changes before a direct Boot#### edit.");
    return;
  }

  if (Action == 1) {
    UnicodeSPrint (Name, sizeof (Name), L"%s", Option->Description);
    if (!EditText (&Setup->Console, L"Boot entry description", Name, ARRAY_SIZE (Name))) {
      return;
    }
  }

  if (!Confirm (&Setup->Console, L"Apply boot entry action", L"Write this change to UEFI variables immediately?")) {
    return;
  }

  Number = (UINT16)Option->OptionNumber;
  if (Action == 3) {
    Status = EfiBootManagerDeleteLoadOptionVariable (Number, LoadOptionTypeBoot);
    if (!EFI_ERROR (Status) && SettingNumber (Setup, SettingNext) == Number) {
      Status = gRT->SetVariable (L"BootNext", &gEfiGlobalVariableGuid, 0, 0, NULL);
    }
  } else {
    if (Action == 1) {
      NewName = AllocateCopyPool (StrSize (Name), Name);
      if (NewName == NULL) {
        StatusMessage (&Setup->Console, L"Boot entry action", EFI_OUT_OF_RESOURCES);
        return;
      }

      FreePool (Option->Description);
      Option->Description = NewName;
    } else {
      Option->Attributes ^= LOAD_OPTION_ACTIVE;
    }

    Status = EfiBootManagerLoadOptionToVariable (Option);
  }

  if (!EFI_ERROR (Status)) {
    Status = SettingsDiscard (Setup);
  }

  StatusMessage (&Setup->Console, L"Boot entry action", Status);
  return;
}

VOID
NvmeModel (EFI_DEVICE_PATH_PROTOCOL *Path, CHAR16 *Base, UINTN Capacity)
{
  EFI_DEVICE_PATH_PROTOCOL *Rest = Path;
  EFI_DISK_INFO_PROTOCOL *Info;
  EFI_HANDLE Child;
  EFI_HANDLE Parent;
  EFI_OPEN_PROTOCOL_INFORMATION_ENTRY *Entries;
  EFI_COMPONENT_NAME2_PROTOCOL *Names;
  CHAR16 *Name;
  UINTN Count;
  UINTN I;
  UINTN Length;

  // NvmExpressDxe exposes namespace data through DiskInfo.Identify.
  // Its ComponentName2 child name contains SN[20]-MN[40]-EUI64.
  if (Path == NULL || Capacity < 41 ||
      EFI_ERROR (gBS->LocateDevicePath (&gEfiDiskInfoProtocolGuid, &Rest, &Child)) ||
      EFI_ERROR (gBS->HandleProtocol (Child, &gEfiDiskInfoProtocolGuid, (VOID **)&Info)) ||
      !CompareGuid (&Info->Interface, &gEfiDiskInfoNvmeInterfaceGuid)) {
    return;
  }
  Rest = Path;
  if (EFI_ERROR (gBS->LocateDevicePath (&gEfiNvmExpressPassThruProtocolGuid, &Rest, &Parent)) ||
      EFI_ERROR (gBS->OpenProtocolInformation (Parent, &gEfiPciIoProtocolGuid, &Entries, &Count))) {
    return;
  }
  for (I = 0; I < Count; I++) {
    if ((Entries[I].Attributes & EFI_OPEN_PROTOCOL_BY_DRIVER) != 0 &&
        !EFI_ERROR (gBS->HandleProtocol (Entries[I].AgentHandle, &gEfiComponentName2ProtocolGuid, (VOID **)&Names)) &&
        !EFI_ERROR (Names->GetControllerName (Names, Parent, Child, "en", &Name)) &&
        Name != NULL && StrLen (Name) >= 62 && Name[20] == '-' && Name[61] == '-') {
      Length = 40;
      while (Length && Name[20 + Length] == ' ') {
        Length--;
      }
      if (Length != 0) {
        StrnCpyS (Base, Capacity, Name + 21, Length);
      }
      break;
    }
  }
  FreePool (Entries);
}

// Only collapse a GPT record when its partition is absent. Keep the full
// BootOrder view available for editing disconnected disks and their order.
STATIC BOOLEAN
MissingPartition (EFI_DEVICE_PATH_PROTOCOL *Path, EFI_HANDLE *Handles, UINTN Count, EFI_DEVICE_PATH_PROTOCOL **Resolved)
{
  EFI_DEVICE_PATH_PROTOCOL *Node;
  HARDDRIVE_DEVICE_PATH *Hd;
  UINTN I;

  *Resolved = Path;
  if (Handles == NULL) {
    return FALSE;
  }
  for (; !IsDevicePathEnd (Path); Path = NextDevicePathNode (Path)) {
    if (DevicePathType (Path) != MEDIA_DEVICE_PATH || DevicePathSubType (Path) != MEDIA_HARDDRIVE_DP ||
        DevicePathNodeLength (Path) != sizeof (*Hd)) {
      continue;
    }
    Hd = (HARDDRIVE_DEVICE_PATH *)Path;
    if (Hd->SignatureType != SIGNATURE_TYPE_GUID) {
      return FALSE;
    }
    for (I = 0; I < Count; I++) {
      Node = DevicePathFromHandle (Handles[I]);
      for (; Node != NULL && !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) {
        if (DevicePathType (Node) == MEDIA_DEVICE_PATH && DevicePathSubType (Node) == MEDIA_HARDDRIVE_DP &&
            DevicePathNodeLength (Node) == sizeof (*Hd) &&
            CompareMem (Hd->Signature, ((HARDDRIVE_DEVICE_PATH *)Node)->Signature, 16) == 0) {
          *Resolved = DevicePathFromHandle (Handles[I]);
          return FALSE;
        }
      }
    }
    return TRUE;
  }
  return FALSE;
}

// Resolve short-form HD paths against present partitions, then take the
// longest whole-disk path prefix. A partition handle is not the physical disk.
STATIC EFI_HANDLE
DiskLabel (EFI_DEVICE_PATH_PROTOCOL *Path, CHAR16 *Device, UINTN Size, UINTN *Partition)
{
  EFI_HANDLE *Handles = NULL;
  EFI_HANDLE Disk = NULL;
  EFI_DEVICE_PATH_PROTOCOL *Full = Path;
  EFI_DEVICE_PATH_PROTOCOL *Node;
  EFI_BLOCK_IO_PROTOCOL *Block;
  UINTN Count = 0;
  UINTN Prefix = 0;
  UINTN Length;
  UINTN I;
  CHAR16 Model[48] = {0};
  CHAR16 Base[72];

  *Partition = 0;
  if (!EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiBlockIoProtocolGuid, NULL, &Count, &Handles))) {
    MissingPartition (Path, Handles, Count, &Full);
    for (I = 0; I < Count; I++) {
      Node = DevicePathFromHandle (Handles[I]);
      if (Node == NULL || EFI_ERROR (gBS->HandleProtocol (Handles[I], &gEfiBlockIoProtocolGuid, (VOID **)&Block)) ||
          Block->Media == NULL || Block->Media->LogicalPartition || !Block->Media->MediaPresent) {
        continue;
      }
      Length = GetDevicePathSize (Node) - sizeof (*Node);
      if (Length > Prefix && Length < GetDevicePathSize (Full) && CompareMem (Node, Full, Length) == 0) {
        Disk = Handles[I];
        Prefix = Length;
      }
    }
    FreePool (Handles);
  }
  for (Node = Full; !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) {
    if (DevicePathType (Node) == MEDIA_DEVICE_PATH && DevicePathSubType (Node) == MEDIA_HARDDRIVE_DP &&
        DevicePathNodeLength (Node) == sizeof (HARDDRIVE_DEVICE_PATH)) {
      *Partition = ((HARDDRIVE_DEVICE_PATH *)Node)->PartitionNumber;
      break;
    }
  }
  Node = Disk ? DevicePathFromHandle (Disk) : Full;
  DescribeDevice (Node, NULL, Base, sizeof (Base));
  NvmeModel (Node, Model, ARRAY_SIZE (Model));
  UnicodeSPrint (Device, Size, L"%s%s%s", Base, Model[0] ? L" / " : L"", Model);
  return Disk;
}

VOID
CandidateLabel (EFI_DEVICE_PATH_PROTOCOL *Path, CHAR16 *Device, UINTN Size)
{
  UINTN Partition;
  CHAR16 Base[128];
  DiskLabel (Path, Base, sizeof (Base), &Partition);
  if (Partition != 0) {
    UnicodeSPrint (Device, Size, L"%s, P%u", Base, Partition);
  } else {
    UnicodeSPrint (Device, Size, L"%s", Base);
  }
}

VOID
BootItems (
  IN OUT SETUP *Setup,
  IN PICK_MODE Mode
  )
{
  EFI_BOOT_MANAGER_LOAD_OPTION *Options;
  EFI_BOOT_MANAGER_LOAD_OPTION *Option;
  UINTN Count;
  UINTN Selected;
  UINTN Used;
  UINTN Index;
  UINTN First;
  UINTN Row;
  UINTN Visible;
  UINT16 Number;
  UINTN *Mapping;
  EFI_DEVICE_PATH_PROTOCOL *ShellPath = NULL;
  BOOLEAN ShellListed;
  BOOLEAN ShowAll = FALSE;
  EFI_HANDLE *Handles;
  UINTN HandleCount;
  UINTN Hidden;
  EFI_DEVICE_PATH_PROTOCOL *Resolved;
  BOOLEAN Offline;
  CHAR16 Hint[96];
  CONST UINTN ShellItem = MAX_UINTN - 1;
  CONST UINTN RecoveryItem = MAX_UINTN - 2;
  EFI_DEVICE_PATH_PROTOCOL *RecoveryPath = NULL;
  CHAR16 (*Labels)[144];
  UINTN Follow = MAX_UINTN;
  CHAR16 Line[140];
  EFI_INPUT_KEY Key;
  EFI_STATUS Status;
  BOOLEAN Refresh;
  BOOLEAN Done;
  SETUP_CONSOLE *Console = &Setup->Console;

  Selected = 0;
  Done = FALSE;
  do {
    Refresh = FALSE;
    ShellListed = FALSE;
    if (Mode == PickDirect) {
      EfiBootManagerConnectAll ();
      if (ShellPath != NULL) {
        FreePool (ShellPath);
        ShellPath = NULL;
      }

      GetShellPath (&ShellPath);
      if (RecoveryPath != NULL) {
        FreePool (RecoveryPath);
      }
      FindRecoveryPath (&RecoveryPath);
    }

    if (Mode == PickDirect) {
      M6_POLICY Policy;
      SETTING *Item = &Setup->Settings[SettingPriority];
      SETTING *Order = &Setup->Settings[SettingOrder];
      M6Decode (&Policy, Item->Pending, Item->PendingSize);
      Options = M6Candidates (&Policy, AllGroups, Order->Pending, Order->PendingSize / 2, &Count);
      Status = EFI_SUCCESS;
    } else {
      Status = CollectOptions (Setup, &Options, &Count);
    }
    if (EFI_ERROR (Status)) {
      StatusMessage (Console, L"Cannot enumerate UEFI variables", Status);
      EfiBootManagerFreeLoadOptions (Options, Count);
      break;
    }

    Mapping = AllocatePool ((Count + 3) * sizeof (*Mapping));
    if (Mapping == NULL) {
      EfiBootManagerFreeLoadOptions (Options, Count);
      break;
    }

    Labels = AllocateZeroPool (MAX (Count, 1) * sizeof (*Labels));
    if (Labels == NULL) {
      FreePool (Mapping);
      EfiBootManagerFreeLoadOptions (Options, Count);
      break;
    }
    Used = 0;
    Handles = NULL;
    HandleCount = 0;
    Hidden = 0;
    if (Mode != PickDirect) {
      gBS->LocateHandleBuffer (ByProtocol, &gEfiBlockIoProtocolGuid, NULL, &HandleCount, &Handles);
    }
    for (Index = 0; Index < Count; Index++) {
      Option = &Options[Index];
      if (Mode != PickDirect && ((Mode == PickManage && Protected (Option)) || MissingPartition (Option->FilePath, Handles, HandleCount, &Resolved))) {
        Hidden++;
        if (!ShowAll) {
          continue;
        }
      }
      if (Mode != PickManage && IsFvAppPath (Option->FilePath, &gM6NetworkBootGuid) && !NetworkBootEnabled ()) {
        continue;
      }
      if (Mode == PickDirect && ShellPath != NULL && IsFvAppPath (Option->FilePath, &gUefiShellFileGuid) &&
          !SamePath (Option->FilePath, ShellPath)) {
        continue;
      }

      if (Mode == PickManage || (!Protected (Option) &&
          (Mode != PickDirect || (Option->Attributes & LOAD_OPTION_ACTIVE) != 0))) {
        if (Mode == PickDirect && !OneTimeLabel (Options, Count, Index, Labels[Index], sizeof (*Labels))) {
          continue;
        }
        Mapping[Used++] = Index;
        if (Mode != PickDirect && MissingPartition (Option->FilePath, Handles, HandleCount, &Resolved)) {
          UnicodeSPrint (Labels[Index], sizeof (*Labels), L"Missing disk %08x", M6Identity (Option->FilePath));
        } else if (Mode != PickDirect) {
          CandidateLabel (Option->FilePath, Labels[Index], sizeof (*Labels));
        }
        if (Mode == PickDirect && IsFvAppPath (Option->FilePath, &gUefiShellFileGuid)) {
          ShellListed = TRUE;
        }
      }
    }

    UnicodeSPrint (Hint, sizeof (Hint), L"F3 %s (%u offline/internal)  F5/F6 Move  Enter Actions  Esc Back",
                   ShowAll ? L"Filter" : L"Show all", Hidden);
    if (ShellPath != NULL && !ShellListed) {
      Mapping[Used++] = ShellItem;
    }

    if (RecoveryPath != NULL) {
      Mapping[Used++] = RecoveryItem;
    }

    if (Follow != MAX_UINTN) {
      for (Index = 0; Index < Used; Index++) {
        if (Mapping[Index] < Count && Options[Mapping[Index]].OptionNumber == Follow) {
          Selected = Index;
          break;
        }
      }

      Follow = MAX_UINTN;
    }

    Mapping[Used++] = MAX_UINTN;

    Selected = MIN (Selected, Used - 1);
    Visible = Console->Rows - 7;
    First = Selected >= Visible ? Selected - Visible + 1 : 0;
    DrawFrame (Console, Mode == PickManage ? L"Boot Manager / BootOrder" :
               (Mode == PickNext ? L"Select BootNext" : L"F12 One-time Boot Menu"),
               Mode == PickManage ? Hint :
                 (Mode == PickNext ? L"Up/Down Select    Enter Choose    F3 Toggle offline    Esc Back" :
                                     L"Up/Down Select  Enter Boot  F1 Details  F5 Rescan  Esc Back"));
    while (!Done && !Refresh) {
      for (Row = 0; Row < Visible; Row++) {
        Index = First + Row;
        Line[0] = L'\0';
        if (Index < Used && Mapping[Index] == MAX_UINTN) {
          UnicodeSPrint (Line, sizeof (Line), L"%s",
                         Mode == PickManage ? L"+ Add EFI entry from file" :
                         (Mode == PickNext ? L"Clear BootNext" : L"> Browse boot devices / EFI files"));
        } else if (Index < Used && Mapping[Index] == ShellItem) {
          StrCpyS (Line, ARRAY_SIZE (Line), L"UEFI Shell  [Firmware]");
        } else if (Index < Used && Mapping[Index] == RecoveryItem) {
          StrCpyS (Line, ARRAY_SIZE (Line), L"NanoPi System Recovery");
        } else if (Index < Used) {
          Option = &Options[Mapping[Index]];
          if (Mode == PickDirect) {
            UnicodeSPrint (Line, sizeof (Line), L"%s", Labels[Mapping[Index]]);
          } else {
            Offline = MissingPartition (Option->FilePath, Handles, HandleCount, &Resolved);
            UnicodeSPrint (Line, sizeof (Line), L"Boot%04x [%s] %s  -  %s",
                         Option->OptionNumber,
                         Offline ?
                         L"Offline" : Protected (Option) ? L"Firmware" :
                         (Automatic (Option) ? L"Auto" : ((Option->Attributes & LOAD_OPTION_ACTIVE) ? L"On" : L"Off")),
                           Option->Description, Labels[Mapping[Index]]);
          }
        }

        DrawLine (Console, Row + 3, 2, Console->Columns - 4,
                  EFI_TEXT_ATTR (Index == Selected ? EFI_WHITE : EFI_BLACK,
                                 Index == Selected ? EFI_BLUE : EFI_LIGHTGRAY), Line);
      }

      Key = ReadKey (Console);
      if (Key.ScanCode == SCAN_ESC) {
        Done = TRUE;
      } else if (Mode != PickDirect && Key.ScanCode == SCAN_F3) {
        ShowAll = !ShowAll;
        Selected = 0;
        Refresh = TRUE;
      } else if (Mode == PickDirect && Key.ScanCode == SCAN_F5) {
        Selected = 0;
        Refresh = TRUE;
      } else if (Mode == PickDirect && Key.ScanCode == SCAN_F1 && Mapping[Selected] != MAX_UINTN) {
        Index = Mapping[Selected];
        if (Index == ShellItem) {
          ShowBootDetails (Console, NULL, ShellPath, L"UEFI Shell");
        } else if (Index == RecoveryItem) {
          ShowBootDetails (Console, NULL, RecoveryPath, L"NanoPi System Recovery");
        } else {
          Option = &Options[Index];
          ShowBootDetails (Console, Option, Option->FilePath, Option->Description);
        }

        Refresh = TRUE;
      } else if (Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
        Option = Mapping[Selected] >= Count ? NULL : &Options[Mapping[Selected]];
        if (Mode == PickNext) {
          Number = Option != NULL ? (UINT16)Option->OptionNumber : 0;
          Status = PendingSet (&Setup->Settings[SettingNext], Option != NULL ? sizeof (Number) : 0, &Number);
          if (EFI_ERROR (Status)) {
            StatusMessage (Console, L"BootNext", Status);
          }

          Done = TRUE;
        } else if (Option != NULL && Mode == PickManage) {
          ManageOption (Setup, Option);
          Refresh = TRUE;
        } else if (Option != NULL) {
          OneTimeBoot (Setup, Options, Count, Mapping[Selected]);
          Refresh = TRUE;
        } else if (Mapping[Selected] == ShellItem) {
          BootPath (Setup, ShellPath, L"UEFI Shell", FALSE);
          Refresh = TRUE;
        } else if (Mapping[Selected] == RecoveryItem) {
          StartRecovery (Setup);
          Refresh = TRUE;
        } else {
          BrowseEfi (Setup, Mode == PickManage);
          Refresh = TRUE;
        }
      } else if (Mode == PickManage && Mapping[Selected] != MAX_UINTN &&
                 (Key.ScanCode == SCAN_F5 || Key.ScanCode == SCAN_F6)) {
        Option = &Options[Mapping[Selected]];
        Number = (UINT16)Option->OptionNumber;
        if ((Key.ScanCode == SCAN_F5 && Selected == 0) ||
            (Key.ScanCode == SCAN_F6 && Selected + 1 >= Used - 1)) {
          continue;
        }
        Index = Mapping[Key.ScanCode == SCAN_F5 ? Selected - 1 : Selected + 1];
        Status = Protected (Option) || Index >= Count || Protected (&Options[Index]) ?
                 EFI_ACCESS_DENIED : MoveOption (&Setup->Settings[SettingOrder], Number,
                                                (UINT16)Options[Index].OptionNumber);
        if (EFI_ERROR (Status)) {
          StatusMessage (Console, L"Cannot move this entry", Status);
        } else {
          Follow = Number;
        }

        Refresh = TRUE;
      }

      MoveSelection (&Selected, &First, Used, Visible, Key.ScanCode);
    }

    if (Handles != NULL) {
      FreePool (Handles);
    }
    FreePool (Labels);
    FreePool (Mapping);
    EfiBootManagerFreeLoadOptions (Options, Count);
  } while (!Done);

  if (ShellPath != NULL) {
    FreePool (ShellPath);
  }
  if (RecoveryPath != NULL) {
    FreePool (RecoveryPath);
  }
}

STATIC EFI_STATUS
SwapPriority (SETUP *Setup, UINTN Group, EFI_BOOT_MANAGER_LOAD_OPTION *List,
              UINTN Count, UINTN From, UINTN To)
{
  SETTING *Item = &Setup->Settings[SettingPriority];
  SETTING *Order = &Setup->Settings[SettingOrder];
  UINT16 *Numbers = Order->Pending;
  M6_POLICY Old;
  M6_POLICY New;
  UINTN I;
  UINTN J;
  UINTN N = 0;
  UINTN A = List[From].OptionNumber;
  UINTN B = List[To].OptionNumber;

  if (A != LoadOptionNumberUnassigned && B != LoadOptionNumberUnassigned) {
    for (I = 0; I < Order->PendingSize / 2; I++) {
      if (Numbers[I] == A || Numbers[I] == B) {
        Numbers[I] = Numbers[I] == A ? (UINT16)B : (UINT16)A;
      }
    }
    return EFI_SUCCESS;
  }

  M6Decode (&Old, Item->Pending, Item->PendingSize);
  New = Old;
  ZeroMem (New.Positions, sizeof (New.Positions));
  for (I = 0; I < Count; I++) {
    J = I == From ? To : I == To ? From : I;
    if (List[J].OptionNumber == LoadOptionNumberUnassigned) {
      if (N == ARRAY_SIZE (New.Positions)) {
        return EFI_OUT_OF_RESOURCES;
      }
      New.Positions[N].Id = M6Identity (List[J].FilePath);
      New.Positions[N].Rank = (UINT16)I;
      New.Positions[N++].Group = (UINT16)Group;
    }
  }
  for (I = 0; I < ARRAY_SIZE (Old.Positions); I++) {
    M6_POSITION *P = &Old.Positions[I];
    if (P->Group == 0) {
      continue;
    }
    for (J = 0; J < N; J++) {
      if (New.Positions[J].Id == P->Id && New.Positions[J].Group == P->Group) {
        break;
      }
    }
    if (J == N) {
      if (N == ARRAY_SIZE (New.Positions)) {
        return EFI_OUT_OF_RESOURCES;
      }
      New.Positions[N++] = *P;
    }
  }
  return PendingSet (Item, sizeof (New), &New);
}

typedef struct {
  EFI_HANDLE Disk;
  CHAR16     Label[100];
  UINTN      Partition;
  UINTN      Group;
} DISK_ROW;

STATIC VOID
OrderView (SETUP *Setup, UINTN Group, EFI_BOOT_MANAGER_LOAD_OPTION *List,
           UINTN Count, DISK_ROW *Rows, UINTN *View, UINTN Length, CONST CHAR16 *Title)
{
  SETUP_CONSOLE *C = &Setup->Console;
  UINTN Selected = 0;
  UINTN First = 0;
  UINTN Visible = C->Rows - 7;
  UINTN I;
  UINTN From;
  UINTN To;
  UINTN At;
  CHAR16 Line[200];
  CHAR16 Part[20];
  EFI_INPUT_KEY Key;
  EFI_STATUS Status;
  EFI_BOOT_MANAGER_LOAD_OPTION Temp;
  DISK_ROW TmpRow;

  for (;;) {
    DrawFrame (C, Title, L"Up/Down Select   F5/F6 Move   Enter Details   Esc Back");
    for (I = First; I < MIN (Length, First + Visible); I++) {
      At = View[I];
      Part[0] = 0;
      if (Rows[At].Partition) {
        UnicodeSPrint (Part, sizeof (Part), L"P%u  ", Rows[At].Partition);
      }
      UnicodeSPrint (Line, sizeof (Line), L"#%u  %s%s  [%s]  %s", At + 1, Part, List[At].Description,
                     List[At].OptionNumber == LoadOptionNumberUnassigned ? L"Detected" : L"Saved", Rows[At].Label);
      DrawLine (C, I-First+3, 2, C->Columns-4, EFI_TEXT_ATTR (I == Selected ? EFI_WHITE : EFI_BLACK,
                I == Selected ? EFI_BLUE : EFI_LIGHTGRAY), Line);
    }
    Key = ReadKey (C);
    From = View[Selected];
    if (Key.ScanCode == SCAN_ESC) {
      return;
    }
    if (Key.UnicodeChar == CHAR_CARRIAGE_RETURN || Key.ScanCode == SCAN_F1) {
      ShowBootDetails (C, &List[From], List[From].FilePath, List[From].Description);
    } else if ((Key.ScanCode == SCAN_F5 && Selected) || (Key.ScanCode == SCAN_F6 && Selected + 1 < Length)) {
      To = View[Key.ScanCode == SCAN_F5 ? Selected - 1 : Selected + 1];
      Status = SwapPriority (Setup, Group, List, Count, From, To);
      if (EFI_ERROR (Status)) {
        StatusMessage (C, L"Move failed", Status);
      } else {
        Temp = List[To];
        List[To] = List[From];
        List[From] = Temp;
        TmpRow = Rows[To];
        Rows[To] = Rows[From];
        Rows[From] = TmpRow;
        MoveSelection (&Selected, &First, Length, Visible, To < From ? SCAN_UP : SCAN_DOWN);
      }
    } else {
      MoveSelection (&Selected, &First, Length, Visible, Key.ScanCode);
    }
  }
}

VOID
Priorities (SETUP *Setup, UINTN Group)
{
  STATIC CONST CHAR16 *Titles[] = { L"", L"Hard Disk Boot Priorities", L"USB Boot Priorities", L"Network Boot Priorities" };
  SETUP_CONSOLE *C = &Setup->Console;
  SETTING *Order = &Setup->Settings[SettingOrder];
  SETTING *Item = &Setup->Settings[SettingPriority];
  M6_POLICY Policy;
  UINTN Count;
  UINTN I;
  UINTN J;
  UINTN Devices = 0;
  UINTN Selected = 0;
  UINTN Length;
  UINTN *View;
  DISK_ROW *Rows;
  CHAR16 (*Names)[120];
  CONST CHAR16 **Menu;
  EFI_BOOT_MANAGER_LOAD_OPTION *List;

  M6Decode (&Policy, Item->Pending, Item->PendingSize);
  EfiBootManagerConnectAll ();
  List = M6Candidates (&Policy, Group, Order->Pending, Order->PendingSize / 2, &Count);
  if (List == NULL) {
    Message (C, Titles[Group], L"No active candidates available. Class preference is retained.");
    return;
  }
  View = AllocatePool (Count * sizeof (*View));
  Rows = AllocateZeroPool (Count * sizeof (*Rows));
  Names = AllocatePool ((Count + 1) * sizeof (*Names));
  Menu = AllocatePool ((Count + 1) * sizeof (*Menu));
  if (View == NULL || Rows == NULL || Names == NULL || Menu == NULL) {
    StatusMessage (C, Titles[Group], EFI_OUT_OF_RESOURCES);
    goto Done;
  }
  Menu[0] = L"All devices - change overall order";
  for (I = 0; I < Count; I++) {
    Rows[I].Disk = DiskLabel (List[I].FilePath, Rows[I].Label, sizeof (Rows[I].Label), &Rows[I].Partition);
    if (Group == NetGroup || Rows[I].Disk == NULL) {
      continue;
    }
    for (J = 0; J < I && Rows[J].Disk != Rows[I].Disk; J++) {
    }
    if (J == I) {
      Devices++;
      UnicodeSPrint (Names[Devices], sizeof (*Names), L"Drive %u   %s", Devices, Rows[I].Label);
      Menu[Devices] = Names[Devices];
      Rows[I].Group = Devices;
    } else {
      Rows[I].Group = Rows[J].Group;
    }
  }
  if (Devices != 0) {
    Selected = 1;
  }
  do {
    if (Devices != 0) {
      Selected = Choose (C, Titles[Group], L"Choose a drive to order its loaders, or edit the complete class.", Menu, Devices + 1, Selected);
      if (Selected == MAX_UINTN) {
        break;
      }
    }
    Length = 0;
    for (I = 0; I < Count; I++) {
      if (!Selected || Rows[I].Group == Selected) {
        View[Length++] = I;
      }
    }
    if (Length) {
      OrderView (Setup, Group, List, Count, Rows, View, Length, Selected ? Menu[Selected] : Titles[Group]);
    }
  } while (Devices != 0);
Done:
  if (Menu) { FreePool (Menu); }
  if (Names) { FreePool (Names); }
  if (Rows) { FreePool (Rows); }
  if (View) { FreePool (View); }
  EfiBootManagerFreeLoadOptions (List, Count);
}

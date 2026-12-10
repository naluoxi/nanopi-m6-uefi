/** @file
  Standard Boot####, BootOrder, BootNext and one-time boot operations.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "Setup.h"
#include "RecoveryPath.h"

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
  IN BOOLEAN Earlier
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

  if ((Earlier && Index == 0) || (!Earlier && Index + 1 == Count)) {
    return EFI_SUCCESS;
  }

  To = Earlier ? Index - 1 : Index + 1;
  Numbers[Index] = Numbers[To];
  Numbers[To] = Number;
  return EFI_SUCCESS;
}

STATIC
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

  if (Option != NULL) {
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

STATIC
BOOLEAN
HasMediaOption (
  IN EFI_BOOT_MANAGER_LOAD_OPTION *Options,
  IN UINTN Count,
  IN EFI_DEVICE_PATH_PROTOCOL *Path
  )
{
  for (UINTN Index = 0; Index < Count; Index++) {
    if (!Protected (&Options[Index]) && (Options[Index].Attributes & LOAD_OPTION_ACTIVE) != 0 &&
        SamePath (Options[Index].FilePath, Path)) {
      return TRUE;
    }
  }

  return FALSE;
}

STATIC
VOID
BootNow (
  IN OUT SETUP *Setup,
  IN OUT EFI_BOOT_MANAGER_LOAD_OPTION *Option
  )
{
  CHAR16 *Prompt;
  UINTN Size = StrSize (Option->Description) + sizeof (L"Start this EFI program?\n\nBootOrder is kept.");
  BOOLEAN Yes;

  Prompt = AllocatePool (Size);
  if (Prompt == NULL) {
    return;
  }

  UnicodeSPrint (Prompt, Size, L"Start this EFI program?\n%s\nBootOrder is kept.", Option->Description);
  Yes = Confirm (&Setup->Console, L"Boot Override", Prompt);
  FreePool (Prompt);
  if (!Yes) {
    return;
  }

  gST->ConOut->SetAttribute (gST->ConOut, EFI_TEXT_ATTR (EFI_LIGHTGRAY, EFI_BLACK));
  gST->ConOut->ClearScreen (gST->ConOut);
  EfiBootManagerBoot (Option);
  StatusMessage (&Setup->Console, L"EFI program returned", Option->Status);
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

  Action = PickList (&Setup->Console, L"Boot entry actions", Actions,
                     (!Protected (Option) && !Automatic (Option)) ? ARRAY_SIZE (Actions) : 1);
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
  UINTN MediaCount = 0;
  BOOT_MEDIA *Media = NULL;
  EFI_DEVICE_PATH_PROTOCOL *ShellPath = NULL;
  BOOLEAN ShellListed;
  CONST UINTN ShellItem = MAX_UINTN - 1;
  CONST UINTN RecoveryItem = MAX_UINTN - 2;
  EFI_DEVICE_PATH_PROTOCOL *RecoveryPath = NULL;
  CHAR16 Device[72];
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
      FreeBootMedia (Media, MediaCount);
      DiscoverBootMedia (&Media, &MediaCount);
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

    Status = CollectOptions (Setup, &Options, &Count);
    if (EFI_ERROR (Status)) {
      StatusMessage (Console, L"Cannot enumerate UEFI variables", Status);
      EfiBootManagerFreeLoadOptions (Options, Count);
      break;
    }

    Mapping = AllocatePool ((Count + MediaCount + 3) * sizeof (*Mapping));
    if (Mapping == NULL) {
      EfiBootManagerFreeLoadOptions (Options, Count);
      break;
    }

    Used = 0;
    for (Index = 0; Index < Count; Index++) {
      Option = &Options[Index];
      if (Mode != PickManage && IsFvAppPath (Option->FilePath, &gM6NetworkBootGuid) && !NetworkBootEnabled ()) {
        continue;
      }
      if (Mode == PickDirect && ShellPath != NULL && IsFvAppPath (Option->FilePath, &gUefiShellFileGuid) &&
          !SamePath (Option->FilePath, ShellPath)) {
        continue;
      }

      if (Mode == PickManage || (!Protected (Option) &&
          (Mode != PickDirect || (Option->Attributes & LOAD_OPTION_ACTIVE) != 0))) {
        Mapping[Used++] = Index;
        if (Mode == PickDirect && IsFvAppPath (Option->FilePath, &gUefiShellFileGuid)) {
          ShellListed = TRUE;
        }
      }
    }

    for (Index = 0; Index < MediaCount; Index++) {
      if (!HasMediaOption (Options, Count, Media[Index].Path)) {
        Mapping[Used++] = Count + Index;
      }
    }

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
               Mode == PickManage ? L"Up/Down Select    F5/F6 Move    Enter Actions    Esc Back" :
                 (Mode == PickNext ? L"Up/Down Select    Enter Choose    Esc Back" :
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
        } else if (Index < Used && Mapping[Index] >= Count) {
          UnicodeSPrint (Line, sizeof (Line), L"> %s", Media[Mapping[Index] - Count].Label);
        } else if (Index < Used) {
          Option = &Options[Mapping[Index]];
          if (Mode == PickDirect) {
            DescribeDevice (Option->FilePath, NULL, Device, sizeof (Device));
            if (IsFvAppPath (Option->FilePath, &gUefiShellFileGuid)) {
              StrCpyS (Line, ARRAY_SIZE (Line), L"UEFI Shell  [Firmware]");
            } else if (Automatic (Option)) {
              UnicodeSPrint (Line, sizeof (Line), L"%s  [Automatic]", Device);
            } else {
              UnicodeSPrint (Line, sizeof (Line), L"%s  [%s]", Option->Description, Device);
            }
          } else {
            UnicodeSPrint (Line, sizeof (Line), L"Boot%04x [%s] %s",
                         Option->OptionNumber,
                         Protected (Option) ? L"Firmware" :
                         (Automatic (Option) ? L"Auto" : ((Option->Attributes & LOAD_OPTION_ACTIVE) ? L"On" : L"Off")),
                           Option->Description);
          }
        }

        DrawLine (Console, Row + 3, 2, Console->Columns - 4,
                  EFI_TEXT_ATTR (Index == Selected ? EFI_WHITE : EFI_BLACK,
                                 Index == Selected ? EFI_BLUE : EFI_LIGHTGRAY), Line);
      }

      Key = ReadKey (Console);
      if (Key.ScanCode == SCAN_ESC) {
        Done = TRUE;
      } else if (Mode == PickDirect && Key.ScanCode == SCAN_F5) {
        Selected = 0;
        Refresh = TRUE;
      } else if (Mode == PickDirect && Key.ScanCode == SCAN_F1 && Mapping[Selected] != MAX_UINTN) {
        Index = Mapping[Selected];
        if (Index == ShellItem) {
          ShowBootDetails (Console, NULL, ShellPath, L"UEFI Shell");
        } else if (Index == RecoveryItem) {
          ShowBootDetails (Console, NULL, RecoveryPath, L"NanoPi System Recovery");
        } else if (Index >= Count) {
          ShowBootDetails (Console, NULL, Media[Index - Count].Path, Media[Index - Count].Label);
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
          BootNow (Setup, Option);
          Refresh = TRUE;
        } else if (Mapping[Selected] == ShellItem) {
          BootPath (Setup, ShellPath, L"UEFI Shell", FALSE);
          Refresh = TRUE;
        } else if (Mapping[Selected] == RecoveryItem) {
          StartRecovery (Setup);
          Refresh = TRUE;
        } else if (Mapping[Selected] != MAX_UINTN) {
          BootPath (Setup, Media[Mapping[Selected] - Count].Path, L"Removable media fallback", FALSE);
          Refresh = TRUE;
        } else {
          BrowseEfi (Setup, Mode == PickManage);
          Refresh = TRUE;
        }
      } else if (Mode == PickManage && Mapping[Selected] != MAX_UINTN &&
                 (Key.ScanCode == SCAN_F5 || Key.ScanCode == SCAN_F6)) {
        Option = &Options[Mapping[Selected]];
        Number = (UINT16)Option->OptionNumber;
        Status = Protected (Option) ? EFI_ACCESS_DENIED : MoveOption (&Setup->Settings[SettingOrder], Number, Key.ScanCode == SCAN_F5);
        if (EFI_ERROR (Status)) {
          StatusMessage (Console, L"Cannot move this entry", Status);
        } else {
          Follow = Number;
        }

        Refresh = TRUE;
      }

      MoveSelection (&Selected, &First, Used, Visible, Key.ScanCode);
    }

    FreePool (Mapping);
    EfiBootManagerFreeLoadOptions (Options, Count);
  } while (!Done);

  FreeBootMedia (Media, MediaCount);
  if (ShellPath != NULL) {
    FreePool (ShellPath);
  }
  if (RecoveryPath != NULL) {
    FreePool (RecoveryPath);
  }
}

/** @file
  Native NanoPi Setup front page and page registry.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "Setup.h"

typedef enum {
  NoAction,
  Storage,
  FdtMode,
  TableMode,
  BootOrder,
  CreateEntry,
  NextBoot,
  Override,
  Timeout,
  SecureState,
  Shell,
  SaveExit,
  DiscardExit,
  Save,
  Discard,
  Defaults,
  Reset
} ACTION;

typedef struct {
  CONST CHAR16 *Label;
  ACTION       Action;
  CONST CHAR16 *Help;
} ROW;

typedef struct {
  CONST CHAR16 *Title;
  CONST ROW    *Rows;
  UINTN        Count;
} PAGE;

STATIC CONST ROW mMain[] = {
  { L"System model", NoAction, L"SMBIOS product name." },
  { L"Hardware revision", NoAction, L"SMBIOS system version, when available." },
  { L"Firmware revision", NoAction, L"UEFI system table vendor and revision." },
  { L"Firmware build", NoAction, L"Version supplied by the firmware build." },
  { L"CPU architecture", NoAction, L"Architecture and target Rockchip SoC." },
  { L"CPU cores", NoAction, L"Core counts reported by SMBIOS." },
  { L"Installed memory", NoAction, L"Capacity reported by SMBIOS memory devices." },
  { L"Device tree", NoAction, L"Publication state for the currently running firmware." },
  { L"System date and time", NoAction, L"Current value from EFI GetTime." },
  { L"RTC status", NoAction, L"EFI time service status. Battery condition is unknown." },
  { L"Detected storage devices", Storage, L"Enumerate present whole devices through Block I/O." },
};

STATIC CONST ROW mAdvanced[] = {
  { L"Device tree compatibility", FdtMode, L"Choose the embedded Mainline or Vendor tree. Applies on the next restart." },
  { L"OS configuration tables", TableMode, L"Choose FDT, ACPI, or both. Applies on the next restart." },
};

STATIC CONST ROW mSecurity[] = {
  { L"Secure Boot state", SecureState, L"Read-only state from the standard SecureBoot EFI variable." },
};

STATIC CONST ROW mBoot[] = {
  { L"Boot Manager / BootOrder", BootOrder, L"Inspect Boot#### properties and change the pending priority with F5/F6." },
  { L"Add EFI boot entry", CreateEntry, L"Browse an EFI file. The confirmed new entry is written immediately." },
  { L"BootNext", NextBoot, L"Stage one standard EFI boot option for a subsequent boot." },
  { L"Boot timeout (seconds)", Timeout, L"F5 decreases and F6 increases. Zero disables the BDS delay." },
  { L"Boot Override", Override, L"Start an EFI entry now without editing BootOrder." },
};

STATIC CONST ROW mTools[] = {
  { L"UEFI Shell", Shell, L"Launch the standard Shell packaged in the firmware volume." },
  { L"EFI file browser", Override, L"Choose an EFI boot entry or browse a readable device." },
};

STATIC CONST ROW mExit[] = {
  { L"Save Changes and Exit", SaveExit, L"Write pending values and return to the firmware boot process." },
  { L"Discard Changes and Exit", DiscardExit, L"Drop pending edits and continue booting." },
  { L"Save Changes", Save, L"Write pending values and remain in Setup." },
  { L"Discard Changes", Discard, L"Reload saved values and remain in Setup." },
  { L"Load Setup Defaults", Defaults, L"Stage standard timeout, Mainline FDT and FDT-only. Keep boot entries and keys." },
  { L"Reset System", Reset, L"Restart the system after confirmation." },
};

#define PAGE_ENTRY(Title, Rows) { Title, Rows, ARRAY_SIZE (Rows) }
STATIC CONST PAGE mPages[] = {
  PAGE_ENTRY (L"Main", mMain),
  PAGE_ENTRY (L"Advanced", mAdvanced),
  PAGE_ENTRY (L"Security", mSecurity),
  PAGE_ENTRY (L"Boot", mBoot),
  PAGE_ENTRY (L"Tools", mTools),
  PAGE_ENTRY (L"Exit", mExit)
};

CONST CHAR16 *
FdtLabel (
  IN UINT32 Mode
  )
{
  return Mode == 2 ? L"Mainline" : (Mode == 1 ? L"Vendor" : L"Unknown");
}

CONST CHAR16 *
TableLabel (
  IN UINT32 Mode
  )
{
  switch (Mode) {
    case 1: return L"ACPI only";
    case 2: return L"FDT only";
    case 3: return L"ACPI + FDT";
    default: return L"Unknown";
  }
}

STATIC
VOID
RowValue (
  IN SETUP *Setup,
  IN ACTION Action,
  OUT CHAR16 *Value
  )
{
  UINT32 Number;
  UINT8 Enabled;
  UINTN Size;

  *Value = 0;
  switch (Action) {
    case Timeout:
      UnicodeSPrint (Value, 100 * sizeof (CHAR16), L"%u", SettingNumber (Setup, SettingTimeout));
      break;
    case FdtMode:
      StrCpyS (Value, 100, FdtLabel (SettingNumber (Setup, SettingFdt)));
      break;
    case TableMode:
      StrCpyS (Value, 100, TableLabel (SettingNumber (Setup, SettingTable)));
      break;
    case NextBoot:
      Number = SettingNumber (Setup, SettingNext);
      if (Number == MAX_UINT32) {
        StrCpyS (Value, 100, L"None");
      } else {
        UnicodeSPrint (Value, 100 * sizeof (CHAR16), L"Boot%04x", Number);
      }

      break;
    case SecureState:
      Size = sizeof (Enabled);
      StrCpyS (Value, 100, EFI_ERROR (gRT->GetVariable (L"SecureBoot", &gEfiGlobalVariableGuid,
                                                       NULL, &Size, &Enabled)) ?
                          L"Not available" : (Enabled ? L"Enabled" : L"Disabled"));
      break;
    default:
      break;
  }
}

STATIC
VOID
Adjust (
  IN OUT SETUP *Setup,
  IN ACTION Action,
  IN BOOLEAN Increase
  )
{
  UINT32 Value;
  UINT16 Seconds;
  EFI_STATUS Status;

  switch (Action) {
    case Timeout:
      Seconds = (UINT16)SettingNumber (Setup, SettingTimeout);
      Seconds = MIN (Seconds, 60);
      if (Increase && Seconds < 60) {
        Seconds++;
      } else if (!Increase && Seconds > 0) {
        Seconds--;
      }

      Status = PendingSet (&Setup->Settings[SettingTimeout], sizeof (Seconds), &Seconds);
      break;
    case FdtMode:
      Value = SettingNumber (Setup, SettingFdt) == 2 ? 1 : 2;
      Status = PendingSet (&Setup->Settings[SettingFdt], sizeof (Value), &Value);
      break;
    case TableMode:
      Value = SettingNumber (Setup, SettingTable);
      Value = (Value < 1 || Value > 3) ? 2 :
              (Increase ? Value % 3 + 1 : (Value == 1 ? 3 : Value - 1));
      Status = PendingSet (&Setup->Settings[SettingTable], sizeof (Value), &Value);
      break;
    default:
      return;
  }

  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Cannot edit setting", Status);
  }
}

STATIC
VOID
LeaveSetup (IN OUT SETUP *Setup)
{
  if (!Setup->MustResetForBootNext) {
    Setup->Exit = TRUE;
  } else if (Confirm (&Setup->Console, L"Restart for BootNext",
                         L"BootNext changed while an earlier request may be queued. Restart to apply the saved value?")) {
    gRT->ResetSystem (EfiResetCold, EFI_SUCCESS, 0, NULL);
  }
}

STATIC
VOID
RunAction (
  IN OUT SETUP *Setup,
  IN ACTION Action
  )
{
  EFI_STATUS Status;
  SETUP_CONSOLE *Console = &Setup->Console;
  BOOLEAN ReplacesNext;

  switch (Action) {
    case Storage:
      ShowStorage (Setup);
      break;
    case FdtMode:
    case TableMode:
      Adjust (Setup, Action, TRUE);
      break;
    case BootOrder:
      BootItems (Setup, PickManage);
      break;
    case CreateEntry:
      BrowseEfi (Setup, TRUE);
      break;
    case NextBoot:
      BootItems (Setup, PickNext);
      break;
    case Override:
      BootItems (Setup, PickDirect);
      break;
    case Shell:
      StartShell (Setup);
      break;
    case Save:
    case SaveExit:
      if (SettingsChanged (Setup) && !Confirm (Console, L"Save Changes", L"Commit pending changes to UEFI variables?")) {
        break;
      }

      ReplacesNext = Setup->Settings[SettingNext].Size != 0 && SettingChanged (&Setup->Settings[SettingNext]);
      Status = SettingsSave (Setup);
      if (!EFI_ERROR (Status)) {
        Setup->MustResetForBootNext |= ReplacesNext;
      }

      if (EFI_ERROR (Status)) {
        StatusMessage (Console, L"Could not save - reload settings if NVRAM changed", Status);
      } else if (Action == SaveExit) {
        LeaveSetup (Setup);
      } else {
        Message (Console, L"Save Changes", L"Settings saved.");
      }

      break;
    case Discard:
    case DiscardExit:
      if (SettingsChanged (Setup) && !Confirm (Console, L"Discard Changes", L"Drop pending changes and keep saved values?")) {
        break;
      }

      Status = SettingsDiscard (Setup);
      if (EFI_ERROR (Status)) {
        StatusMessage (Console, L"Could not reload settings", Status);
      } else if (Action == DiscardExit) {
        LeaveSetup (Setup);
      }

      break;
    case Defaults:
      if (Confirm (Console, L"Load Setup Defaults", L"Stage defaults for timeout and device tree settings?")) {
        Status = SettingsDefaults (Setup);
        if (EFI_ERROR (Status)) {
          StatusMessage (Console, L"Could not stage defaults", Status);
        }
      }

      break;
    case Reset:
      if (Confirm (Console, L"Reset System", L"Restart now? Pending edits will be lost.")) {
        gRT->ResetSystem (EfiResetCold, EFI_SUCCESS, 0, NULL);
      }

      break;
    default:
      break;
  }
}

STATIC
VOID
DrawPage (
  IN SETUP *Setup,
  IN UINTN Tab,
  IN UINTN Row
  )
{
  SETUP_CONSOLE *Console = &Setup->Console;
  CONST PAGE *Page = &mPages[Tab];
  CONST CHAR16 *Help = Page->Rows[Row].Help;
  UINTN Pane = Console->Columns * 2 / 3;
  UINTN Width = Console->Columns - Pane - 2;
  UINTN Index;
  UINTN Col;
  UINTN First;
  UINTN Visible = Console->Rows - 8;
  UINTN Offset;
  UINTN Length;
  CHAR16 Main[10][100];
  CHAR16 Value[100];
  CHAR16 Line[160];
  UINTN Attr;

  DrawFrame (Console, L"", L"F1 Help   F5/F6 Change   F9 Defaults   F10 Save & Exit   Esc Back");
  Col = 1;
  for (Index = 0; Index < ARRAY_SIZE (mPages); Index++) {
    Length = StrLen (mPages[Index].Title) + 2;
    UnicodeSPrint (Line, sizeof (Line), L" %s ", mPages[Index].Title);
    DrawLine (Console, 1, Col, Length,
              EFI_TEXT_ATTR (Index == Tab ? EFI_BLACK : EFI_WHITE, Index == Tab ? EFI_LIGHTGRAY : EFI_BLUE),
              Line);
    Col += Length;
  }

  DrawLine (Console, 3, 2, Pane - 3, EFI_TEXT_ATTR (EFI_BLUE, EFI_LIGHTGRAY),
            SettingsChanged (Setup) ? L"Pending changes" : L"Saved settings");
  DrawLine (Console, 3, Pane, Width, EFI_TEXT_ATTR (EFI_BLUE, EFI_LIGHTGRAY), L"Item Help");

  if (Tab == 0) {
    MainValues (Setup, Main);
  }

  First = Row >= Visible ? Row - Visible + 1 : 0;
  for (Index = First; Index < MIN (Page->Count, First + Visible); Index++) {
    RowValue (Setup, Page->Rows[Index].Action, Value);
    if (Tab == 0 && Index < ARRAY_SIZE (Main)) {
      StrCpyS (Value, ARRAY_SIZE (Value), Main[Index]);
    }

    if (Value[0] != 0) {
      UnicodeSPrint (Line, sizeof (Line), L"%-23s %s", Page->Rows[Index].Label, Value);
    } else {
      UnicodeSPrint (Line, sizeof (Line), L"> %s", Page->Rows[Index].Label);
    }

    Attr = Index == Row ? EFI_TEXT_ATTR (EFI_WHITE, EFI_BLUE) :
           EFI_TEXT_ATTR ((Page->Rows[Index].Action == NoAction || Page->Rows[Index].Action == SecureState) ?
                          EFI_DARKGRAY : EFI_BLACK, EFI_LIGHTGRAY);
    DrawLine (Console, 5 + Index - First, 2, Pane - 3, Attr, Line);
  }

  Width = MIN (Width, ARRAY_SIZE (Line) - 1);
  if (Width == 0) {
    return;
  }

  Length = StrLen (Help);
  Offset = 0;
  for (Index = 5; Index + 3 < Console->Rows && Offset < Length; Index++) {
    UINTN Chunk = MIN (Length - Offset, Width);
    if (Offset + Chunk < Length) {
      UINTN Split = Chunk;
      while (Split > 0 && Help[Offset + Split] != L' ') {
        Split--;
      }

      if (Split > 0) {
        Chunk = Split;
      }
    }

    CopyMem (Line, Help + Offset, Chunk * sizeof (CHAR16));
    Line[Chunk] = 0;
    DrawLine (Console, Index, Pane, Width, EFI_TEXT_ATTR (EFI_BLACK, EFI_LIGHTGRAY), Line);
    Offset += Chunk;
    if (Help[Offset] == L' ') {
      Offset++;
    }
  }
}

STATIC
EFI_STATUS
RunSetup (
  IN BOOLEAN PickerOnly
  )
{
  SETUP Setup;
  EFI_STATUS Status;
  EFI_INPUT_KEY Key;
  UINTN Tab = 0;
  UINTN Rows[ARRAY_SIZE (mPages)] = { 0 };
  INT32 Attribute;
  BOOLEAN Cursor;
  ACTION Action;

  ZeroMem (&Setup, sizeof (Setup));
  Status = ConsoleOpen (&Setup.Console);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = SettingsOpen (&Setup);
  if (EFI_ERROR (Status)) {
    FreePool (Setup.Console.Line);
    return Status;
  }

  Attribute = gST->ConOut->Mode->Attribute;
  Cursor = gST->ConOut->Mode->CursorVisible;
  if (PickerOnly) {
    BootItems (&Setup, PickDirect);
  }

  while (!PickerOnly && !Setup.Exit) {
    DrawPage (&Setup, Tab, Rows[Tab]);
    Key = ReadKey (&Setup.Console);
    Action = mPages[Tab].Rows[Rows[Tab]].Action;
    if (Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
      RunAction (&Setup, Action);
      continue;
    }

    switch (Key.ScanCode) {
      case SCAN_LEFT:
        Tab = (Tab + ARRAY_SIZE (mPages) - 1) % ARRAY_SIZE (mPages);
        break;
      case SCAN_RIGHT:
        Tab = (Tab + 1) % ARRAY_SIZE (mPages);
        break;
      case SCAN_UP:
        if (Rows[Tab] != 0) {
          Rows[Tab]--;
        }
        break;
      case SCAN_DOWN:
        if (Rows[Tab] + 1 < mPages[Tab].Count) {
          Rows[Tab]++;
        }
        break;
      case SCAN_F1:
        Message (&Setup.Console, L"Setup Help", L"Left and right change pages. Up and down select fields. Enter opens a field, and F5/F6 change supported settings. F9 stages defaults. F10 saves and exits.");
        break;
      case SCAN_F5:
      case SCAN_F6:
        Adjust (&Setup, Action, Key.ScanCode == SCAN_F6);
        break;
      case SCAN_F9:
        RunAction (&Setup, Defaults);
        break;
      case SCAN_F10:
        RunAction (&Setup, SaveExit);
        break;
      case SCAN_ESC:
        RunAction (&Setup, DiscardExit);
        break;
      default:
        break;
    }
  }

  gST->ConOut->SetAttribute (gST->ConOut, Attribute);
  gST->ConOut->ClearScreen (gST->ConOut);
  gST->ConOut->EnableCursor (gST->ConOut, Cursor);
  SettingsClose (&Setup);
  FreePool (Setup.Console.Line);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
SetupEntry (
  IN EFI_HANDLE ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  return RunSetup (FALSE);
}

EFI_STATUS
EFIAPI
PickerEntry (
  IN EFI_HANDLE ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  return RunSetup (TRUE);
}

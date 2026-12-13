/** @file
  Native NanoPi Setup front page and page registry.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "Setup.h"
#include <Library/PcdLib.h>
#include <Guid/ImageAuthentication.h>

typedef enum {
  NoAction,
  Storage,
  SystemDate, SystemTime,
  CpuPage, UsbPage, OnboardPage, PciePage, TreePage,
  CpuLittle, CpuBig01, CpuBig23, CpuProfile, CpuDetails,
  UsbRole, GpuPolicy, NpuPolicy, EmmcPolicy, DisplayPolicy, PcieDetails,
  FdtMode,
  TableMode,
  Slot1, Slot2, Slot3, Slot4,
  HardPriorities, UsbPriorities, NetPriorities,
  Compatibility,
  BootOrder,
  CreateEntry,
  NextBoot,
  Override,
  Timeout,
  SecureState, SetupState, PlatformKey, ExchangeKey, AllowDb, DenyDb, RuntimeState, FilePage, LiveBoot, SaveReset,
  Shell,
  Network,
  NetworkBoot,
  Recovery,
  Logo,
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
  { L"Firmware vendor", NoAction, L"UEFI system table vendor and revision." },
  { L"Firmware build", NoAction, L"Version supplied by the firmware build." },
  { L"CPU architecture", NoAction, L"Architecture and target Rockchip SoC." },
  { L"CPU cores", NoAction, L"Core counts reported by SMBIOS." },
  { L"Installed memory", NoAction, L"Capacity reported by SMBIOS memory devices." },
  { L"Device tree", NoAction, L"Publication state for the currently running firmware." },
  { L"System Date", SystemDate, L"Edit YYYY-MM-DD. Saved to the RTC only on Save Changes." },
  { L"System Time", SystemTime, L"Edit HH:MM:SS in 24-hour time. Saved to the RTC only on Save Changes." },
  { L"RTC status", NoAction, L"EFI time service status. Battery and power-off retention are unverified." },
  { L"RTC source", NoAction, L"M6 RTC bus identification if supplied by platform firmware." },
  { L"Detected storage devices", Storage, L"Enumerate present whole devices through Block I/O." },
};

STATIC CONST ROW mAdvanced[] = {
  { L"CPU Configuration", CpuPage, L"Firmware clock configuration and readback. Linux owns runtime CPUFreq." },
  { L"USB Configuration", UsbPage, L"Configure the OS FDT USB dual-role controller." },
  { L"Onboard Devices", OnboardPage, L"Control eMMC, GPU and NPU visibility in the embedded OS FDT." },
  { L"PCIe Configuration", PciePage, L"Inspect fixed board wiring and firmware support." },
  { L"Network Configuration", Network, L"Configure the embedded iPXE client and inspect firmware Ethernet interfaces." },
  { L"Device Tree Configuration", TreePage, L"Select the embedded tree and OS configuration tables." },
  { L"Hardware Monitor", CpuDetails, L"Read current SCMI clocks and regulator setpoints." },
};

STATIC CONST ROW mTree[] = {
  { L"Device tree compatibility", FdtMode, L"Choose the embedded Mainline or Vendor tree. Applies on the next restart." },
  { L"OS configuration tables", TableMode, L"Choose FDT, ACPI, or both. Applies on the next restart." },
};

STATIC CONST ROW mCpu[] = {
  { L"CPU Information", CpuDetails, L"View cluster topology, live SCMI frequencies, available rates and regulator readings." },
  { L"CPU Profile", CpuProfile, L"Apply a preset to all clusters at next restart. Firmware only; Linux manages CPUFreq." },
  { L"Cortex-A55 (CPUL)", CpuLittle, L"Select a supported firmware cap for the little cluster. Applies next restart." },
  { L"Cortex-A76 (CPUB01)", CpuBig01, L"Select a supported firmware cap for the first big cluster. Applies next restart." },
  { L"Cortex-A76 (CPUB23)", CpuBig23, L"Select a supported firmware cap for the second big cluster. Applies next restart." },
};

STATIC CONST ROW mUsb[] = {
  { L"Dual-role controller", UsbRole, L"Tree default, Host, or OTG for Linux. Applies on the next restart to the embedded FDT. UEFI and ACPI unchanged." },
};

STATIC CONST ROW mOnboard[] = {
  { L"GPU in OS FDT", GpuPolicy, L"Disable Linux probing, or keep the selected tree's default. Applies on next restart." },
  { L"eMMC Visibility", EmmcPolicy, L"Next boot. Recovery always sees eMMC. This controls OS access. Runtime boot edits are session-only when compatibility is enabled." },
  { L"NPU in OS FDT", NpuPolicy, L"Disable Linux probing, or keep the selected tree's default. Applies on next restart." },
  { L"HDMI Handoff", DisplayPolicy, L"Mainline FDT, next boot. Fixed GOP keeps one mode. Choose Native for KMS with HDMI-QP drivers. Recovery is independent." },
};

STATIC CONST ROW mPcie[] = {
  { L"Board wiring", PcieDetails, L"M6 V1 lane assignments are fixed by the platform DSC and board routing." },
};

STATIC CONST ROW mSecurity[] = {
  { L"Secure Boot state", SecureState, L"Read-only state from the standard SecureBoot EFI variable." },
  { L"Platform mode", SetupState, L"SetupMode indicates whether the firmware is in Setup Mode or User Mode." },
  { L"Platform Key (PK)", PlatformKey, L"Presence of the platform ownership key. Read only." },
  { L"Key Exchange Keys (KEK)", ExchangeKey, L"Keys used to authorize signature database updates." },
  { L"Allowed signatures (db)", AllowDb, L"Signature database of permitted EFI images." },
  { L"Runtime boot writes", RuntimeState, L"Pending policy for Boot#### and BootOrder. Session-only edits are lost at reset. Other nonvolatile writes stay protected." },
  { L"Revoked signatures (dbx)", DenyDb, L"Signature database of revoked EFI images." },
};

STATIC CONST CHAR16 *CONST mClasses[] = { L"Disabled", L"Hard Disk", L"USB Device", L"Network" };

STATIC CONST ROW mBoot[] = {
  { L"Boot Option #1", Slot1, L"Enter selects a class. Moving an assigned class swaps slots. Disabled slots are skipped. F12 remains available." },
  { L"Boot Option #2", Slot2, L"Enter selects a class. Moving an assigned class swaps slots. Disabled slots are skipped. F12 remains available." },
  { L"Boot Option #3", Slot3, L"Enter selects a class. Moving an assigned class swaps slots. Disabled slots are skipped. F12 remains available." },
  { L"Boot Option #4", Slot4, L"Enter selects a class. Moving an assigned class swaps slots. Disabled slots are skipped. F12 remains available." },
  { L"Hard Disk Boot Priorities", HardPriorities, L"F5/F6 move saved loaders and detected ESP files within this class." },
  { L"USB Boot Priorities", UsbPriorities, L"USB disks and virtual installation media." },
  { L"Network Boot Priorities", NetPriorities, L"Order the available UEFI network boot methods." },
  { L"Boot Manager / BootOrder", BootOrder, L"F5/F6 edit BootOrder within each class. Class slots take precedence." },
  { L"Add EFI boot entry", CreateEntry, L"Browse an EFI file. The confirmed new entry is written immediately." },
  { L"BootNext", NextBoot, L"Stage one standard EFI boot option for a subsequent boot." },
  { L"Boot timeout (seconds)", Timeout, L"F5 decreases and F6 increases. Zero disables the BDS delay." },
  { L"Boot Override", Override, L"Start an EFI entry now without editing BootOrder." },
  { L"Runtime Boot Compatibility", Compatibility, L"Runtime Boot Variable Compatibility. Allow OS Boot#### and BootOrder edits in RAM until reset. Disabled protects all nonvolatile variables at runtime." },
};

STATIC CONST ROW mTools[] = {
  { L"UEFI Shell", Shell, L"Launch the standard Shell packaged in the firmware volume." },
  { L"EFI file browser", FilePage, L"Browse a volume and confirm execution of an EFI file." },
  { L"Logo Manager", Logo, L"Preview and manage the boot logo and its separate resource partition." },
  { L"iPXE Network Boot", NetworkBoot, L"Launch iPXE with saved firmware network settings." },
  { L"System Recovery", Recovery, L"Boot the independent rescue operating system from its dedicated partition." },
};

STATIC CONST ROW mExit[] = {
  { L"Save Changes and Exit", SaveExit, L"Write pending values and return to the firmware boot process." },
  { L"Discard Changes and Exit", DiscardExit, L"Drop pending edits and continue booting." },
  { L"Save Changes and Reset", SaveReset, L"Save pending changes and restart the system." },
  { L"Discard Changes and Reset", Reset, L"Restart without saving pending edits." },
  { L"Save Changes", Save, L"Write pending values and remain in Setup." },
  { L"Discard Changes", Discard, L"Reload saved values and remain in Setup." },
  { L"Load Setup Defaults", Defaults, L"Stage defaults for boot timeout, device tree and platform policy. Keep boot entries, RTC and keys." },
  { L"UEFI Shell", Shell, L"Start the firmware shell immediately." },
};

#define PAGE_ENTRY(Title, Rows) { Title, Rows, ARRAY_SIZE (Rows) }
STATIC CONST PAGE mPages[] = {
  PAGE_ENTRY (L"Main", mMain),
  PAGE_ENTRY (L"Advanced", mAdvanced),
  PAGE_ENTRY (L"Security", mSecurity),
  PAGE_ENTRY (L"Boot", mBoot),
  PAGE_ENTRY (L"Tools", mTools),
  PAGE_ENTRY (L"Save & Exit", mExit)
};

STATIC CONST PAGE mAdvancedPages[] = {
  PAGE_ENTRY (L"CPU Configuration", mCpu),
  PAGE_ENTRY (L"USB Configuration", mUsb),
  PAGE_ENTRY (L"Onboard Devices", mOnboard),
  PAGE_ENTRY (L"PCIe Configuration", mPcie),
  PAGE_ENTRY (L"Device Tree Configuration", mTree)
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
BOOLEAN
CompatibilityEnabled (
  IN SETUP *Setup
  )
{
  SETTING *Item = &Setup->Settings[SettingCompatibility];

  return Item->PendingSize == 0 ||
         (Item->PendingSize == sizeof (UINT8) && *(UINT8 *)Item->Pending == 1);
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
    case Compatibility:
      UnicodeSPrint (Value, 200, L"[%s]", CompatibilityEnabled (Setup) ? L"Enabled" : L"Disabled");
      break;
    case Slot1:
    case Slot2:
    case Slot3:
    case Slot4:
    {
      M6_POLICY Policy;
      SETTING *Item = &Setup->Settings[SettingPriority];
      M6Decode (&Policy, Item->Pending, Item->PendingSize);
      UnicodeSPrint (Value, 200, L"[%s]", mClasses[Policy.Slot[Action - Slot1]]);
      break;
    }
    case CpuLittle:
    case CpuBig01:
    case CpuBig23:
    case CpuProfile:
      FormatCpuSetting (Setup, Action - CpuLittle, Value);
      break;
    case UsbRole:
      FormatDeviceSetting (Setup, M6_USB_HOST | M6_USB_OTG, Value);
      break;
    case DisplayPolicy:
      FormatDeviceSetting (Setup, M6_NATIVE_KMS, Value);
      break;
    case EmmcPolicy:
      FormatDeviceSetting (Setup, M6_EMMC_VISIBLE, Value);
      break;
    case GpuPolicy:
    case NpuPolicy:
      FormatDeviceSetting (Setup, Action == GpuPolicy ? M6_GPU_DISABLED : M6_NPU_DISABLED, Value);
      break;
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
    case RuntimeState:
      StrCpyS (Value, 100, CompatibilityEnabled (Setup) ? L"Session only" : L"Write protected");
      break;
    case PlatformKey:
    case ExchangeKey:
    case AllowDb:
    case DenyDb:
    {
      STATIC CHAR16 *Names[] = { L"PK", L"KEK", L"db", L"dbx" };
      EFI_STATUS Status;
      Size = 0;
      Status = gRT->GetVariable (Names[Action - PlatformKey],
                  Action >= AllowDb ? &gEfiImageSecurityDatabaseGuid : &gEfiGlobalVariableGuid,
                  NULL, &Size, NULL);
      if (Status == EFI_BUFFER_TOO_SMALL) {
        UnicodeSPrint (Value, 200, L"Present (%u bytes)", Size);
      } else {
        StrCpyS (Value, 100, Status == EFI_NOT_FOUND ? L"Not present" : L"Unavailable");
      }
      break;
    }
    case SetupState:
    case SecureState:
      Size = sizeof (Enabled);
      StrCpyS (Value, 100, EFI_ERROR (gRT->GetVariable (Action == SetupState ? L"SetupMode" : L"SecureBoot", &gEfiGlobalVariableGuid,
                                                       NULL, &Size, &Enabled)) ?
                          L"Not available" : Action == SetupState ? (Enabled ? L"Setup" : L"User") : (Enabled ? L"Enabled" : L"Disabled"));
      break;
    default:
      break;
  }
}

STATIC VOID
SelectClass (SETUP *Setup, UINTN Index, INTN Delta)
{
  M6_POLICY Policy;
  SETTING *Item = &Setup->Settings[SettingPriority];
  UINTN I;
  UINTN Choice;
  EFI_STATUS Status;

  M6Decode (&Policy, Item->Pending, Item->PendingSize);
  Choice = Delta ? (Policy.Slot[Index] + 4 + Delta) % 4 :
           Choose (&Setup->Console, L"Boot Option Priorities", NULL, mClasses, ARRAY_SIZE (mClasses), Policy.Slot[Index]);
  if (Choice >= ARRAY_SIZE (mClasses) || Choice == Policy.Slot[Index]) {
    return;
  }
  for (I = 0; I < 4; I++) {
    if (Choice && Policy.Slot[I] == Choice) {
      Policy.Slot[I] = Policy.Slot[Index];
    }
  }
  Policy.Slot[Index] = (UINT8)Choice;
  Status = PendingSet (Item, sizeof (Policy), &Policy);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Cannot edit priority", Status);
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
    case Slot1:
    case Slot2:
    case Slot3:
    case Slot4:
      SelectClass (Setup, Action - Slot1, Increase ? 1 : -1);
      return;
    case Compatibility:
    {
      UINT8 Flag = !CompatibilityEnabled (Setup);
      Status = PendingSet (&Setup->Settings[SettingCompatibility], sizeof (Flag), &Flag);
      break;
    }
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

STATIC BOOLEAN
ReviewChanges (SETUP *Setup, BOOLEAN Restart)
{
  STATIC CONST CHAR16 *Names[SettingCount] = {
    L"Boot timeout", L"Device tree", L"OS tables", L"BootOrder", L"BootNext", L"CPU policy",
    L"Onboard devices / USB", L"Boot logo", L"iPXE", L"Network stack", L"Boot priorities", L"Runtime boot compatibility"
  };
  CHAR16 Text[768];
  CHAR16 Detail[96];
  UINTN I;
  M6_POLICY Policy;

  if (!SettingsChanged (Setup)) {
    return !Restart || Confirm (&Setup->Console, L"Reset System", L"Restart now?");
  }
  StrCpyS (Text, ARRAY_SIZE (Text), Restart ? L"Save and restart?\n" : L"Save pending changes?\n");
  for (I = 0; I < SettingCount; I++) {
    if (!SettingChanged (&Setup->Settings[I])) {
      continue;
    }
    Detail[0] = 0;
    if (I == SettingPriority) {
      M6Decode (&Policy, Setup->Settings[I].Pending, Setup->Settings[I].PendingSize);
      UnicodeSPrint (Detail, sizeof (Detail), L"  %s / %s / %s / %s",
                     mClasses[Policy.Slot[0]], mClasses[Policy.Slot[1]],
                     mClasses[Policy.Slot[2]], mClasses[Policy.Slot[3]]);
    } else if (I == SettingTimeout) {
      UnicodeSPrint (Detail, sizeof (Detail), L"  %u s", SettingNumber (Setup, I));
    } else if (I == SettingFdt || I == SettingTable || I == SettingCompatibility) {
      UnicodeSPrint (Detail, sizeof (Detail), L"  %s", I == SettingFdt ? FdtLabel (SettingNumber (Setup, I)) :
        I == SettingTable ? TableLabel (SettingNumber (Setup, I)) : CompatibilityEnabled (Setup) ? L"Enabled" : L"Disabled");
    }
    StrCatS (Text, ARRAY_SIZE (Text), L"\n  ");
    StrCatS (Text, ARRAY_SIZE (Text), Names[I]);
    StrCatS (Text, ARRAY_SIZE (Text), Detail);
  }
  if (Setup->RtcEdits & RTC_EDIT_DATE) {
    StrCatS (Text, ARRAY_SIZE (Text), L"\n  System Date");
  }
  if (Setup->RtcEdits & RTC_EDIT_TIME) {
    StrCatS (Text, ARRAY_SIZE (Text), L"\n  System Time");
  }
  return Confirm (&Setup->Console, L"Save Changes", Text);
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
    case SystemDate:
    case SystemTime:
      EditSetupTime (Setup, Action == SystemDate);
      break;
    case CpuDetails:
      CpuInventory (Setup);
      break;
    case CpuLittle:
    case CpuBig01:
    case CpuBig23:
    case CpuProfile:
      CpuSelect (Setup, Action - CpuLittle);
      break;
    case UsbRole:
      DeviceSelect (Setup, M6_USB_HOST | M6_USB_OTG);
      break;
    case DisplayPolicy:
      DeviceSelect (Setup, M6_NATIVE_KMS);
      break;
    case EmmcPolicy:
      DeviceSelect (Setup, M6_EMMC_VISIBLE);
      break;
    case GpuPolicy:
    case NpuPolicy:
      DeviceSelect (Setup, Action == GpuPolicy ? M6_GPU_DISABLED : M6_NPU_DISABLED);
      break;
    case PcieDetails:
      Message (Console, L"PCIe board wiring", L"M6 V1 firmware target: M-key NVMe and E-key PCIe. The Combo PHY lanes are board-defined.");
      break;
    case Storage:
      ShowStorage (Setup);
      break;
    case FdtMode:
    case Compatibility:
    case TableMode:
    {
      STATIC CONST CHAR16 *Fdt[] = { L"Vendor", L"Mainline" };
      STATIC CONST CHAR16 *Tables[] = { L"ACPI only", L"FDT only", L"ACPI + FDT" };
      STATIC CONST CHAR16 *Compat[] = { L"Disabled", L"Enabled" };
      SETTING_ID Id = Action == FdtMode ? SettingFdt : Action == Compatibility ? SettingCompatibility : SettingTable;
      UINTN Current = Action == Compatibility ? CompatibilityEnabled (Setup) : SettingNumber (Setup, Id) - 1;
      UINTN Pick = Choose (Console, Action == FdtMode ? L"Device tree" : Action == Compatibility ?
                      L"Runtime Boot Compatibility" : L"OS configuration tables", NULL,
                      Action == FdtMode ? Fdt : Action == Compatibility ? Compat : Tables,
                      Action == TableMode ? 3 : 2, Current);
      if (Pick != MAX_UINTN && Pick != Current) {
        if (Action == Compatibility) {
          Adjust (Setup, Action, TRUE);
        } else {
          UINT32 Value = (UINT32)Pick + 1;
          Status = PendingSet (&Setup->Settings[Id], sizeof (Value), &Value);
          if (EFI_ERROR (Status)) {
            StatusMessage (Console, L"Cannot stage setting", Status);
          }
        }
      }
    }
      break;
    case Slot1:
    case Slot2:
    case Slot3:
    case Slot4:
      SelectClass (Setup, Action - Slot1, 0);
      break;
    case HardPriorities:
    case UsbPriorities:
    case NetPriorities:
      Priorities (Setup, Action - HardPriorities + DiskGroup);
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
    case FilePage:
      BrowseEfi (Setup, FALSE);
      break;
    case Override:
      BootItems (Setup, PickDirect);
      break;
    case Logo:
      LogoManager (Setup);
      break;
    case Network:
      NetworkMenu (Setup);
      break;
    case NetworkBoot:
      StartNetworkBoot (Setup);
      break;
    case Recovery:
      StartRecovery (Setup);
      break;
    case Shell:
      StartShell (Setup);
      break;
    case Save:
    case SaveExit:
    case SaveReset:
      if (!ReviewChanges (Setup, Action == SaveReset)) {
        break;
      }

      ReplacesNext = Setup->Settings[SettingNext].Size != 0 && SettingChanged (&Setup->Settings[SettingNext]);
      Status = SettingsSave (Setup);
      if (!EFI_ERROR (Status)) {
        Setup->MustResetForBootNext |= ReplacesNext;
      }

      if (Status == EFI_ABORTED) {
        Message (Console, L"Save verification failed",
                 L"The RTC or variable state may have changed. Check current values before retrying.");
      } else if (EFI_ERROR (Status)) {
        StatusMessage (Console, L"Could not save settings", Status);
      } else if (Action == SaveReset) {
        gRT->ResetSystem (EfiResetCold, EFI_SUCCESS, 0, NULL);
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
      if (Confirm (Console, L"Load Setup Defaults", L"Stage defaults for timeout, device tree and platform settings?")) {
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

STATIC VOID
Section (SETUP_CONSOLE *Console, UINTN Row, UINTN Width, CONST CHAR16 *Title)
{
  UINTN X;

  DrawLine (Console, Row, 2, Width, EFI_TEXT_ATTR (EFI_BLUE, EFI_LIGHTGRAY), Title);
  for (X = 3 + StrLen (Title); X < Width + 2; X++) {
    Console->Frame[Row * Console->Columns + X] = (EFI_TEXT_ATTR (EFI_BLACK, EFI_LIGHTGRAY) << 16) | 3;
  }
}

STATIC BOOLEAN
OpensMenu (ACTION Action)
{
  return (Action >= CpuPage && Action <= TreePage) ||
         (Action >= HardPriorities && Action <= NetPriorities) ||
         Action == BootOrder || Action == Network || Action == Override ||
         Action == Logo || Action == CreateEntry || Action == FilePage;
}

STATIC
VOID
DrawPage (
  IN SETUP *Setup,
  IN UINTN Tab,
  IN UINTN Row,
  IN CONST PAGE *Page
  )
{
  SETUP_CONSOLE *Console = &Setup->Console;
  BOOLEAN Split = Console->Columns >= 72;
  UINTN Divider = Console->Columns - MAX (24, Console->Columns / 3) - 1;
  UINTN Width = Split ? Divider - 3 : Console->Columns - 4;
  UINTN LabelWidth = MIN (30, Width / 2 + (Tab == 0 ? 0 : 3));
  UINTN HelpRow = Split ? 5 : Console->Rows - 7;
  UINTN HelpCol = Split ? Divider + 2 : 2;
  UINTN LastRow = Split ? Console->Rows - 4 : HelpRow - 2;
  UINTN Visible = LastRow - 4;
  UINTN Spacing = 1;
  UINTN Index;
  UINTN Col;
  UINTN First;
  UINTN Length;
  UINTN ScreenRow;
  CHAR16 Main[MAIN_VALUE_COUNT][100];
  CHAR16 Value[100];
  CHAR16 Label[160];
  UINTN Attr;
  UINTN Gap = Console->Columns < 64 ? 0 : (Console->Columns - 48) / 10;
  ACTION Focus = Page->Rows[Row].Action;
  BOOLEAN Adjustable = (Focus >= Slot1 && Focus <= Slot4) || Focus == FdtMode ||
                       Focus == TableMode || Focus == Timeout || Focus == Compatibility;
  BOOLEAN Legend = Split && Console->Rows >= 24;
  UINTN HelpEnd = Legend ? Console->Rows - 13 : Console->Rows - 4;
  CHAR16 Footer[128];
  CONST CHAR16 *Version = PcdGetPtr (PcdFirmwareVersionString);
  CONST CHAR16 *Revision = StrStr (Version, L"-g");

  // Keep the complete git describe string on Main.
  UnicodeSPrint (Footer, sizeof (Footer), L"  %s     %s",
                 SettingsChanged (Setup) ? L"* Pending changes" : L"NanoPi M6",
                 Revision != NULL && Revision[2] != 0 ? Revision + 2 : Version);
  DrawFrame (Console, L"", Legend ? Footer : L"Left/Right Tabs  Up/Down Items  Enter Select  Esc Back");
  DrawLine (Console, Console->Rows - 1, 0, Console->Columns, EFI_TEXT_ATTR (EFI_LIGHTGRAY, EFI_BLUE),
            Legend ? L"" : L"F1 Help  F7 Size  F9 Defaults  F10 Save & Exit");
  Col = 2;
  for (Index = 0; Index < ARRAY_SIZE (mPages); Index++) {
    UnicodeSPrint (Label, sizeof (Label), L" %s ", Console->Columns < 60 && Index == 5 ? L"Exit" : mPages[Index].Title);
    Length = StrLen (Label);
    DrawLine (Console, 1, Col, Length,
              EFI_TEXT_ATTR (Index == Tab ? EFI_BLACK : EFI_WHITE, Index == Tab ? EFI_LIGHTGRAY : EFI_BLUE),
              Label);
    Col += Length + Gap;
  }

  if (Split) {
    DrawRule (Console, 2, Divider);
    for (Index = 3; Index < Console->Rows - 3; Index++) {
      DrawLine (Console, Index, Divider, 1, EFI_TEXT_ATTR (EFI_BLACK, EFI_LIGHTGRAY), L"|");
    }
    DrawRule (Console, Console->Rows - 3, Divider);
  } else {
    DrawRule (Console, HelpRow - 2, 0);
  }

  DrawLine (Console, HelpRow - 2 + (Split ? 0 : 1), HelpCol, Console->Columns - HelpCol - 2,
            EFI_TEXT_ATTR (EFI_BLUE, EFI_LIGHTGRAY), L"Item Help");

  if (Legend) {
    UINTN X;
    for (X = Divider + 1; X < Console->Columns - 2; X++) {
      Console->Frame[HelpEnd * Console->Columns + X] = (EFI_TEXT_ATTR (EFI_BLACK, EFI_LIGHTGRAY) << 16) | 3;
    }
    DrawWrapped (Console, HelpEnd + 1, HelpCol, Console->Columns - HelpCol - 2, 2,
                 L"Left/Right  Screen\nUp/Down     Item", 0);
    DrawLine (Console, HelpEnd + 3, HelpCol, Console->Columns - HelpCol - 2,
              EFI_TEXT_ATTR (EFI_BLACK, EFI_LIGHTGRAY), Adjustable ? L"F5/F6       Change" :
              (Tab == 2 ? L"Read only" : L"Enter       Select"));
    DrawWrapped (Console, HelpEnd + 4, HelpCol, Console->Columns - HelpCol - 2, 5,
                 L"F1          Help\nF7          Zoom\nF9          Defaults\nF10         Save/Exit\nEsc         Back", 0);
  }
  if (Page != &mPages[Tab] && Tab != 5) {
    Section (Console, 3, Width, Page->Title);
  }

  if (Page == &mPages[Tab] || Tab == 5) {
    STATIC CONST CHAR16 *Titles[] = { L"BIOS Information", L"Platform Configuration",
      L"Secure Boot Information", L"Boot Option Priorities", L"Firmware Utilities", L"Save & Exit" };
    Section (Console, 3, Width, Titles[Tab]);
  }
  if (Tab == 0) {
    MainValues (Setup, Main);
  }

  // Reserve actual rows for headings, never focus them or hide a
  // selected entry below the viewport on short consoles.
  if (Tab == 5 || Tab == 3) {
    Spacing = Visible >= Page->Count + 4 ? 2 : 1;
    Visible -= MIN (Visible - 1, Spacing * 2);
  } else if (Tab == 0 && Visible >= Page->Count + 4) {
    Spacing = Visible >= Page->Count + 8 ? 2 : 1;
  }
  First = Row >= Visible ? Row - Visible + 1 : 0;
  for (Index = First; Index < MIN (Page->Count, First + Visible); Index++) {
    RowValue (Setup, Page->Rows[Index].Action, Value);
    if (Tab == 0 && Index < ARRAY_SIZE (Main)) {
      StrCpyS (Value, ARRAY_SIZE (Value), Main[Index]);
    }

    Attr = Index == Row ? EFI_TEXT_ATTR (EFI_WHITE, EFI_BLUE) :
           EFI_TEXT_ATTR ((Page->Rows[Index].Action == NoAction || Tab == 2) ?
                          EFI_DARKGRAY : EFI_BLACK, EFI_LIGHTGRAY);
    ScreenRow = 4 + Index - First;
    if (Tab == 0 && Visible >= Page->Count + 4) {
      if (Index >= 4) { ScreenRow += Spacing; }
      if (Index >= 6) { ScreenRow += Spacing; }
      if (Index >= 8) { ScreenRow += Spacing; }
      if (Index >= 12) { ScreenRow += Spacing; }
      if (Index == 4 || Index == 6 || Index == 8 || Index == 12) {
        Section (Console, ScreenRow - 1, Width,
                 Index == 4 ? L"Processor Information" : Index == 6 ? L"Memory / Platform" :
                 Index == 8 ? L"System Date / Time" : L"Storage Information");
      }
    } else if (Tab == 5 || Tab == 3) {
      if (Index >= 4 && First < 4) { ScreenRow += Spacing; }
      if (Index >= 7 && First < 7) { ScreenRow += Spacing; }
      if (Index == 4 && First < 4) {
        Section (Console, ScreenRow - 1, Width, Tab == 5 ? L"Save Options" : L"Device Priorities");
      }
      if (Index == 7 && First < 7) {
        Section (Console, ScreenRow - 1, Width, Tab == 5 ? L"Boot Override" : L"Boot Management");
      }
    } else if (Visible >= Page->Count + 3 && Page == &mPages[Tab]) {
      ScreenRow++;
    }
    if (Value[0] != 0) {
      DrawLine (Console, ScreenRow, 2, LabelWidth, Attr, Page->Rows[Index].Label);
      if (Value[0] != L'[' && Tab != 2 && Page->Rows[Index].Action != NoAction) {
        UnicodeSPrint (Label, sizeof (Label), L"[%s]", Value);
        StrCpyS (Value, ARRAY_SIZE (Value), Label);
      }
      DrawLine (Console, ScreenRow, 2 + LabelWidth, Width - LabelWidth,
                Row == Index ? Attr : EFI_TEXT_ATTR (EFI_BLUE, EFI_LIGHTGRAY), Value);
    } else {
      UnicodeSPrint (Label, sizeof (Label), L"%s%s", OpensMenu (Page->Rows[Index].Action) ?
                     L"> " : Page->Rows[Index].Label[0] == L'>' ? L"" : L"  ", Page->Rows[Index].Label);
      DrawLine (Console, ScreenRow, 2, Width, Attr, Label);
    }
  }

  DrawWrapped (Console, HelpRow, HelpCol, Console->Columns - HelpCol - 2,
               Split ? HelpEnd - HelpRow : 3, Page->Rows[Row].Help, 0);
  if (!Legend && SettingsChanged (Setup)) {
    DrawLine (Console, Console->Rows - 4, 2, Width, EFI_TEXT_ATTR (EFI_BLUE, EFI_LIGHTGRAY),
              L"* Pending changes");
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
  CONST PAGE *Subpage = NULL;
  CONST PAGE *Page;
  EFI_BOOT_MANAGER_LOAD_OPTION *Targets = NULL;
  UINTN TargetCount = 0;
  PAGE ExitPage = mPages[5];
  ROW *ExitRows = NULL;
  struct {
    CHAR16 Label[144];
    UINTN Target;
  } *Labels = NULL;
  UINTN Subrow = 0;
  UINTN *Row;

  ZeroMem (&Setup, sizeof (Setup));
  // Both interactive applications inherit the boot option's five-minute
  // timer. The boot manager arms a fresh timer for each subsequent boot.
  Status = gBS->SetWatchdogTimer (0, 0, 0, NULL);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = ConsoleOpen (&Setup.Console);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = SettingsOpen (&Setup);
  if (EFI_ERROR (Status)) {
    CloseDisplay (&Setup.Console);
    return Status;
  }

  Attribute = gST->ConOut->Mode->Attribute;
  Cursor = gST->ConOut->Mode->CursorVisible;
  gST->ConOut->EnableCursor (gST->ConOut, FALSE);
  if (PickerOnly) {
    BootItems (&Setup, PickDirect);
  }

  while (!PickerOnly && !Setup.Exit) {
    if (Tab == 5 && ExitRows == NULL) {
      M6_POLICY Policy;
      SETTING *Item = &Setup.Settings[SettingPriority];
      SETTING *Order = &Setup.Settings[SettingOrder];
      UINTN I;

      M6Decode (&Policy, Item->Pending, Item->PendingSize);
      Targets = M6Candidates (&Policy, AllGroups, Order->Pending, Order->PendingSize / 2, &TargetCount);
      ExitRows = AllocateZeroPool ((ARRAY_SIZE (mExit) + TargetCount) * sizeof (ROW));
      if (TargetCount > 0) {
        Labels = AllocatePool (TargetCount * sizeof (*Labels));
      }
      if (ExitRows != NULL) {
        CopyMem (ExitRows, mExit, sizeof (mExit));
        ExitPage.Rows = ExitRows;
        ExitPage.Count = ARRAY_SIZE (mExit);
        for (I = 0; Labels != NULL && I < TargetCount; I++) {
          UINTN Slot = ExitPage.Count - ARRAY_SIZE (mExit);
          ROW *Entry = &ExitRows[ExitPage.Count];

          if (!OneTimeLabel (Targets, TargetCount, I, Labels[Slot].Label, sizeof (Labels[Slot].Label))) {
            continue;
          }
          Labels[Slot].Target = I;
          Entry->Label = Labels[Slot].Label;
          Entry->Action = LiveBoot;
          Entry->Help = Entry->Label[0] == L'>' ? L"Choose a network method for this boot only." :
                        L"Boot this entry once. Saved priorities stay unchanged.";
          ExitPage.Count++;
        }
      } else if (Targets != NULL) {
        if (Labels != NULL) { FreePool (Labels); Labels = NULL; }
        EfiBootManagerFreeLoadOptions (Targets, TargetCount);
        Targets = NULL;
      }
      Rows[5] = MIN (Rows[5], ExitPage.Count - 1);
    }
    if (Tab != 5 && ExitRows != NULL) {
      if (Labels != NULL) { FreePool (Labels); Labels = NULL; }
      FreePool (ExitRows);
      ExitRows = NULL;
      ExitPage = mPages[5];
      if (Targets != NULL) {
        EfiBootManagerFreeLoadOptions (Targets, TargetCount);
        Targets = NULL;
      }
    }
    Page = Subpage != NULL ? Subpage : Tab == 5 ? &ExitPage : &mPages[Tab];
    Row = Subpage != NULL ? &Subrow : &Rows[Tab];
    DrawPage (&Setup, Tab, *Row, Page);
    Key = ReadKey (&Setup.Console);
    Action = Page->Rows[*Row].Action;
    if (Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
      if (Action >= CpuPage && Action <= TreePage) {
        Subpage = &mAdvancedPages[Action - CpuPage];
        Subrow = 0;
      } else if (Action == LiveBoot) {
        OneTimeBoot (&Setup, Targets, TargetCount, Labels[*Row - ARRAY_SIZE (mExit)].Target);
      } else if (Tab == 0 && Action == NoAction) {
        CHAR16 Values[MAIN_VALUE_COUNT][100];

        MainValues (&Setup, Values);
        Message (&Setup.Console, Page->Rows[*Row].Label, Values[*Row]);
      } else {
        RunAction (&Setup, Action);
      }

      continue;
    }

    if (Key.UnicodeChar == L'+' || Key.UnicodeChar == L'-') {
      Adjust (&Setup, Action, Key.UnicodeChar == L'+');
      continue;
    }
    switch (Key.ScanCode) {
      case SCAN_LEFT:
        Subpage = NULL;
        Tab = (Tab + ARRAY_SIZE (mPages) - 1) % ARRAY_SIZE (mPages);
        break;
      case SCAN_RIGHT:
        Subpage = NULL;
        Tab = (Tab + 1) % ARRAY_SIZE (mPages);
        break;
      case SCAN_UP:
        if (*Row != 0) {
          (*Row)--;
        }
        break;
      case SCAN_DOWN:
        if (*Row + 1 < Page->Count) {
          (*Row)++;
        }
        break;
      case SCAN_F1:
        Message (&Setup.Console, Page->Rows[*Row].Label, Page->Rows[*Row].Help);
        break;
      case SCAN_F5:
      case SCAN_F6:
        Adjust (&Setup, Action, Key.ScanCode == SCAN_F6);
        break;
      case SCAN_F7:
        ToggleConsoleMode (&Setup.Console);
        break;
      case SCAN_F9:
        RunAction (&Setup, Defaults);
        break;
      case SCAN_F10:
        RunAction (&Setup, SaveExit);
        break;
      case SCAN_ESC:
        if (Subpage != NULL) {
          Subpage = NULL;
        } else {
          RunAction (&Setup, DiscardExit);
        }
        break;
      default:
        break;
    }
  }

  if (Labels != NULL) { FreePool (Labels); }
  if (ExitRows != NULL) {
    FreePool (ExitRows);
  }
  if (Targets != NULL) {
    EfiBootManagerFreeLoadOptions (Targets, TargetCount);
  }
  if (gST->ConOut->Mode->Mode != Setup.Console.OriginalMode) {
    gST->ConOut->SetMode (gST->ConOut, (UINTN)Setup.Console.OriginalMode);
  }

  gST->ConOut->SetAttribute (gST->ConOut, Attribute);
  gST->ConOut->ClearScreen (gST->ConOut);
  gST->ConOut->EnableCursor (gST->ConOut, Cursor);
  SettingsClose (&Setup);
  CloseDisplay (&Setup.Console);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
SetupEntry (
  IN EFI_HANDLE ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  M6DismissBootLogo ();
  return RunSetup (FALSE);
}

EFI_STATUS
EFIAPI
PickerEntry (
  IN EFI_HANDLE ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  M6DismissBootLogo ();
  return RunSetup (TRUE);
}

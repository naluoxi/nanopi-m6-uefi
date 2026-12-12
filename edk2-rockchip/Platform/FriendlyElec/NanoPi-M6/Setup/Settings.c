/** @file
  Transactional staging of standard EFI variables and existing Rockchip settings.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "Setup.h"
#include "NetworkPolicy.h"
#include <Guid/NetworkStackConfigFormSet.h>

// Existing RK3588 HII variable store, also used by ConfigTable.c.
STATIC CONST EFI_GUID mRockchipSetupGuid =
  { 0x10f41c33, 0xa468, 0x42cd, { 0x85, 0xee, 0x70, 0x43, 0x21, 0x3f, 0x73, 0xa3 } };

STATIC CONST CHAR16 *mNames[] = { L"Timeout", L"FdtCompatMode", L"ConfigTableMode", L"BootOrder", L"BootNext", M6_CPU_POLICY_NAME, M6_DEVICE_POLICY_NAME, M6_LOGO_VARIABLE, M6_NETWORK_VARIABLE, NETWORK_STACK_CONFIG_DATA_VAR_NAME, M6_POLICY_NAME, L"M6BootCompatibility" };

STATIC
VOID
Release (
  IN VOID *Buffer
  )
{
  if (Buffer != NULL) {
    FreePool (Buffer);
  }
}

EFI_STATUS
PendingSet (
  IN OUT SETTING *Item,
  IN UINTN Size,
  IN CONST VOID *Value OPTIONAL
  )
{
  VOID *Copy = NULL;

  if (Size != 0) {
    Copy = AllocateCopyPool (Size, Value);
    if (Copy == NULL) {
      return EFI_OUT_OF_RESOURCES;
    }
  }

  Release (Item->Pending);
  Item->Pending = Copy;
  Item->PendingSize = Size;
  return EFI_SUCCESS;
}

EFI_STATUS
SettingsOpen (
  IN OUT SETUP *Setup
  )
{
  EFI_STATUS Status;
  UINTN Index;
  SETTING *Item;

  ZeroMem (Setup->Settings, sizeof (Setup->Settings));
  for (Index = 0; Index < SettingCount; Index++) {
    Item = &Setup->Settings[Index];
    Item->Name = mNames[Index];
    Item->Guid = Index == SettingNativeNetwork ? &gNetworkStackConfigFormSetGuid :
                 Index >= SettingCpu ? &gM6SettingsGuid :
                 (Index == SettingFdt || Index == SettingTable) ? &mRockchipSetupGuid : &gEfiGlobalVariableGuid;
    Status = GetVariable3 (Item->Name, Item->Guid, &Item->Original, &Item->Size, &Item->Attributes);
    if (Status == EFI_NOT_FOUND) {
      Item->Attributes = Index >= SettingCpu ?
                         EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS : SETUP_ATTR;
    } else if (EFI_ERROR (Status)) {
      SettingsClose (Setup);
      return Status;
    }

    Status = PendingSet (Item, Item->Size, Item->Original);
    if (EFI_ERROR (Status)) {
      SettingsClose (Setup);
      return Status;
    }
  }

  return EFI_SUCCESS;
}

VOID
SettingsClose (
  IN OUT SETUP *Setup
  )
{
  UINTN Index;

  for (Index = 0; Index < SettingCount; Index++) {
    Release (Setup->Settings[Index].Original);
    Release (Setup->Settings[Index].Pending);
  }

  ZeroMem (Setup->Settings, sizeof (Setup->Settings));
}

UINT32
SettingNumber (
  IN SETUP *Setup,
  IN SETTING_ID Id
  )
{
  CONST SETTING *Item = &Setup->Settings[Id];

  if (Id == SettingFdt || Id == SettingTable) {
    return Item->PendingSize == sizeof (UINT32) ? ReadUnaligned32 (Item->Pending) : 2;
  }

  if (Id == SettingDevices || Id == SettingLogo) {
    return Item->PendingSize == sizeof (UINT32) ? ReadUnaligned32 (Item->Pending) : 0;
  }

  return Item->PendingSize == sizeof (UINT16) ? ReadUnaligned16 (Item->Pending) :
         (Id == SettingTimeout ? 5 : MAX_UINT32);
}

BOOLEAN
SettingChanged (
  IN CONST SETTING *Item
  )
{
  return Item->Size != Item->PendingSize ||
         (Item->Size != 0 && CompareMem (Item->Original, Item->Pending, Item->Size) != 0);
}

BOOLEAN
SettingsChanged (
  IN SETUP *Setup
  )
{
  UINTN Index;

  for (Index = 0; Index < SettingCount; Index++) {
    if (SettingChanged (&Setup->Settings[Index])) {
      return TRUE;
    }
  }

  return Setup->RtcEdits != 0;
}

STATIC
EFI_STATUS
WriteSetting (
  IN CONST SETTING *Item,
  IN BOOLEAN Restore
  )
{
  EFI_STATUS Status;
  UINTN Size;

  Size = Restore ? Item->Size : Item->PendingSize;
  Status = gRT->SetVariable ((CHAR16 *)Item->Name, (EFI_GUID *)Item->Guid,
                            Size != 0 ? Item->Attributes : 0, Size,
                            Restore ? Item->Original : Item->Pending);
  return Size == 0 && Status == EFI_NOT_FOUND ? EFI_SUCCESS : Status;
}

STATIC
BOOLEAN
MatchesVariable (
  IN CONST SETTING *Item,
  IN BOOLEAN Pending
  )
{
  VOID *Value = NULL;
  UINTN Size = 0;
  UINT32 Attributes;
  UINTN Expected = Pending ? Item->PendingSize : Item->Size;
  EFI_STATUS Status;
  BOOLEAN Matches;

  Status = GetVariable3 (Item->Name, Item->Guid, &Value, &Size, &Attributes);
  Matches = Expected == 0 ? Status == EFI_NOT_FOUND :
            (!EFI_ERROR (Status) && Size == Expected && Attributes == Item->Attributes &&
             CompareMem (Value, Pending ? Item->Pending : Item->Original, Size) == 0);
  Release (Value);
  return Matches;
}

EFI_STATUS
SettingsSave (
  IN OUT SETUP *Setup
  )
{
  UINTN Index;
  UINTN Previous;
  EFI_STATUS Status;
  BOOLEAN Written[SettingCount] = { FALSE };
  VOID *Snapshots[SettingCount] = { NULL };
  BOOLEAN Dirty[SettingCount];
  SETTING *Item;

  Item = &Setup->Settings[SettingNetwork];
  if (SettingChanged (Item)) {
    M6_NETWORK_POLICY Network;
    if (!M6NetworkDecode (Item->Pending, Item->PendingSize, &Network) ||
        (Network.Enabled && !M6NetworkConfigured (&Network))) {
      return EFI_INVALID_PARAMETER;
    }
  }

  for (Index = 0; Index < SettingCount; Index++) {
    Item = &Setup->Settings[Index];
    Dirty[Index] = SettingChanged (Item);
    if (!Dirty[Index]) {
      continue;
    }

    // Returning EFI applications or another config interface may have changed NVRAM.
    if (!MatchesVariable (Item, FALSE)) {
      Status = EFI_MEDIA_CHANGED;
      goto Exit;
    }

    if (Item->PendingSize != 0) {
      Snapshots[Index] = AllocateCopyPool (Item->PendingSize, Item->Pending);
      if (Snapshots[Index] == NULL) {
        Status = EFI_OUT_OF_RESOURCES;
        goto Exit;
      }
    }
  }

  Status = EFI_SUCCESS;
  for (Index = 0; Index < SettingCount; Index++) {
    if (!Dirty[Index]) {
      continue;
    }

    Status = WriteSetting (&Setup->Settings[Index], FALSE);
    if (EFI_ERROR (Status)) {
      goto Rollback;
    }
    Written[Index] = TRUE;
    if (!MatchesVariable (&Setup->Settings[Index], TRUE)) {
      Status = EFI_DEVICE_ERROR;
      goto Rollback;
    }
  }

  Status = SaveSetupTime (Setup);
  if (EFI_ERROR (Status)) {
    goto Rollback;
  }

  for (Index = 0; Index < SettingCount; Index++) {
    if (Dirty[Index]) {
      Item = &Setup->Settings[Index];
      Release (Item->Original);
      Item->Original = Snapshots[Index];
      Item->Size = Item->PendingSize;
      Snapshots[Index] = NULL;
    }
  }

  goto Exit;

Rollback:
  // The RTC is not a variable. A failed SetTime/readback can leave its state uncertain.
  for (Previous = SettingCount; Previous > 0; Previous--) {
    if (Written[Previous - 1] &&
        (EFI_ERROR (WriteSetting (&Setup->Settings[Previous - 1], TRUE)) ||
         !MatchesVariable (&Setup->Settings[Previous - 1], FALSE))) {
      Status = EFI_ABORTED;
    }
  }

Exit:
  for (Index = 0; Index < SettingCount; Index++) {
    Release (Snapshots[Index]);
  }

  return Status;
}

EFI_STATUS
SettingsDiscard (
  IN OUT SETUP *Setup
  )
{
  SETUP Fresh;
  EFI_STATUS Status;

  Status = SettingsOpen (&Fresh);
  if (!EFI_ERROR (Status)) {
    SettingsClose (Setup);
    CopyMem (Setup->Settings, Fresh.Settings, sizeof (Setup->Settings));
    Setup->RtcEdits = 0;
  }

  return Status;
}

EFI_STATUS
SettingsDefaults (
  IN OUT SETUP *Setup
  )
{
  UINT16 Timeout = 5;
  UINT32 Mainline = 2;
  VOID *Values[3];
  UINTN Index;

  Values[0] = AllocateCopyPool (sizeof (Timeout), &Timeout);
  Values[1] = AllocateCopyPool (sizeof (Mainline), &Mainline);
  Values[2] = AllocateCopyPool (sizeof (Mainline), &Mainline); // FDT-only table mode.
  for (Index = 0; Index < ARRAY_SIZE (Values); Index++) {
    if (Values[Index] == NULL) {
      for (Index = 0; Index < ARRAY_SIZE (Values); Index++) {
        Release (Values[Index]);
      }

      return EFI_OUT_OF_RESOURCES;
    }
  }

  for (Index = 0; Index < ARRAY_SIZE (Values); Index++) {
    SETTING *Item = &Setup->Settings[Index];
    Release (Item->Pending);
    Item->Pending = Values[Index];
    Item->PendingSize = Index == 0 ? sizeof (Timeout) : sizeof (Mainline);
  }

  PendingSet (&Setup->Settings[SettingCpu], 0, NULL);
  PendingSet (&Setup->Settings[SettingDevices], 0, NULL);
  PendingSet (&Setup->Settings[SettingLogo], 0, NULL);
  PendingSet (&Setup->Settings[SettingNetwork], 0, NULL);
  PendingSet (&Setup->Settings[SettingNativeNetwork], 0, NULL);
  PendingSet (&Setup->Settings[SettingPriority], 0, NULL);
  PendingSet (&Setup->Settings[SettingCompatibility], 0, NULL);
  Setup->RtcEdits = 0;
  return EFI_SUCCESS;
}

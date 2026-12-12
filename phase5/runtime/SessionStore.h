// SPDX-License-Identifier: BSD-2-Clause-Patent
// Included in the board's staged Variable.c after FindVariable.
#include "BootCompat.h"

STATIC BOOLEAN
M6CompatibilityEnabled (VOID)
{
  VARIABLE_POINTER_TRACK Setting;
  EFI_STATUS Status;
  BOOLEAN Auth;

  // BS-only Setup preference. Do not expose a Runtime switch to the OS.
  Status = FindVariable (L"M6BootCompatibility", &gM6SettingsGuid, &Setting,
                         &mVariableModuleGlobal->VariableGlobal, TRUE);
  if (Status == EFI_NOT_FOUND) {
    return TRUE;
  }
  if (EFI_ERROR (Status) || Setting.CurrPtr == NULL ||
      Setting.CurrPtr->Attributes != (EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_NON_VOLATILE)) {
    return FALSE;
  }
  Auth = mVariableModuleGlobal->VariableGlobal.AuthFormat;
  return DataSizeOfVariable (Setting.CurrPtr, Auth) == sizeof (UINT8) &&
         *GetVariableDataPtr (Setting.CurrPtr, Auth) == 1;
}

STATIC EFI_STATUS
M6Store (
  BOOLEAN Session,
  VARIABLE_GLOBAL *Global,
  BOOLEAN Volatile,
  BOOLEAN SetByIndex,
  EFI_FIRMWARE_VOLUME_BLOCK_PROTOCOL *Fvb,
  UINTN Location,
  UINT32 Size,
  UINT8 *Data
  )
{
  UINTN Offset;
  UINTN Limit;

  if (!Session) {
    return UpdateVariableStore (Global, Volatile, SetByIndex, Fvb, Location, Size, Data);
  }
  // The original cache participates in EDK2 VA conversion. State changes
  // use cache pointers, while new records use store-relative offsets.
  if (Volatile || !AtRuntime () || mNvVariableCache == NULL) {
    return EFI_WRITE_PROTECTED;
  }
  Limit = mNvVariableCache->Size;
  Offset = SetByIndex ? Location : Location - (UINTN)mNvVariableCache;
  if (Offset < sizeof (*mNvVariableCache) || Offset > Limit || Size > Limit - Offset) {
    return EFI_OUT_OF_RESOURCES;
  }
  CopyMem ((UINT8 *)mNvVariableCache + Offset, Data, Size);
  return EFI_SUCCESS;
}

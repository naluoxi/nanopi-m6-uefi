// SPDX-License-Identifier: BSD-2-Clause-Patent
// No service calls or mutable authorization state in this predicate.
STATIC BOOLEAN
M6BootName (CONST CHAR16 *Name)
{
  UINTN Index;

  if (StrCmp (Name, L"BootOrder") == 0) {
    return TRUE;
  }
  if (StrnCmp (Name, L"Boot", 4) != 0) {
    return FALSE;
  }
  for (Index = 4; Index < 8; Index++) {
    if (!((Name[Index] >= L'0' && Name[Index] <= L'9') ||
          (Name[Index] >= L'A' && Name[Index] <= L'F'))) {
      return FALSE;
    }
  }
  return Name[8] == 0;
}

STATIC BOOLEAN
M6SessionAllowed (
  CONST CHAR16 *Name,
  CONST EFI_GUID *Guid,
  UINT32 Attributes,
  UINT32 Existing,
  BOOLEAN Present,
  UINTN Size
  )
{
  CONST UINT32 BootAttributes = EFI_VARIABLE_BOOTSERVICE_ACCESS |
                                EFI_VARIABLE_RUNTIME_ACCESS |
                                EFI_VARIABLE_NON_VOLATILE;

  if (!CompareGuid (Guid, &gEfiGlobalVariableGuid) || !M6BootName (Name) ||
      (Present && Existing != BootAttributes)) {
    return FALSE;
  }
  // A delete may omit all attributes. Never infer permission from zero.
  if (Attributes == 0) {
    return Present && Size == 0;
  }
  return (Attributes & ~EFI_VARIABLE_APPEND_WRITE) == BootAttributes;
}

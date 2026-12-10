/** @file
  Bound the persisted network settings and the text passed to iPXE.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "NetworkPolicy.h"
#include <M6Settings.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>

VOID
M6NetworkDefaults (
  OUT M6_NETWORK_POLICY *Policy
  )
{
  ZeroMem (Policy, sizeof (*Policy));
  Policy->Version = M6_NETWORK_VERSION;
  Policy->Timeout = M6_DEFAULT_TIMEOUT;
}

BOOLEAN
M6ValidUrl (
  IN CONST CHAR16 *Url
  )
{
  UINTN Prefix;

  if (Url[0] == 0) {
    return TRUE;
  }

  if (StrnCmp (Url, L"https://", 8) == 0) {
    Prefix = 8;
  } else if (StrnCmp (Url, L"http://", 7) == 0 || StrnCmp (Url, L"tftp://", 7) == 0) {
    Prefix = 7;
  } else {
    return FALSE;
  }

  if (Url[Prefix] == 0 || Url[Prefix] == L'/') {
    return FALSE;
  }

  // Do not allow iPXE shell metacharacters, expansion, credentials or whitespace.
  for (; *Url != 0; Url++) {
    if (!((*Url >= L'a' && *Url <= L'z') || (*Url >= L'A' && *Url <= L'Z') ||
          (*Url >= L'0' && *Url <= L'9') || StrStr (L":/?.=_%+-~", (CHAR16[]){ *Url, 0 }) != NULL)) {
      return FALSE;
    }
  }
  return TRUE;
}

BOOLEAN
M6NetworkDecode (
  IN CONST VOID *Data,
  IN UINTN Size,
  OUT M6_NETWORK_POLICY *Policy
  )
{
  M6NetworkDefaults (Policy);
  if (Size == 0) {
    return TRUE;
  }
  if (Data == NULL || (Size != sizeof (*Policy) && Size != sizeof (*Policy) - sizeof (UINT16))) {
    return FALSE;
  }

  M6_NETWORK_POLICY Value = { 0 };
  CopyMem (&Value, Data, Size);
  if (Size == sizeof (Value) - sizeof (UINT16) && Value.Version == 1) {
    Value.Version = M6_NETWORK_VERSION;
    Value.BootMode = Value.Url[0] ? M6_NET_CUSTOM : (Value.StaticIpv4 ? M6_NET_SHELL : M6_NET_AUTO);
  } else if (Size != sizeof (Value) || Value.Version != M6_NETWORK_VERSION) {
    return FALSE;
  }

  if (Value.Enabled > 1 || Value.StaticIpv4 > 1 || Value.BootMode > M6_NET_SHELL ||
      Value.Timeout < 1 || Value.Timeout > 30 || Value.Url[M6_URL_CAPACITY - 1] != 0 ||
      !M6ValidUrl (Value.Url)) {
    return FALSE;
  }

  CopyMem (Policy, &Value, sizeof (*Policy));
  return TRUE;
}

EFI_STATUS
M6GetNetworkPolicy (
  OUT M6_NETWORK_POLICY *Policy
  )
{
  M6_NETWORK_POLICY Buffer;
  UINTN Size = sizeof (Buffer);
  EFI_STATUS Status = gRT->GetVariable (M6_NETWORK_VARIABLE, &gM6SettingsGuid, NULL, &Size, &Buffer);
  if (Status == EFI_NOT_FOUND) {
    M6NetworkDefaults (Policy);
    return EFI_SUCCESS;
  }
  if (EFI_ERROR (Status)) {
    return Status;
  }
  return M6NetworkDecode (&Buffer, Size, Policy) ? EFI_SUCCESS : EFI_COMPROMISED_DATA;
}

BOOLEAN
M6ParseIpv4 (
  IN CONST CHAR16 *Text,
  OUT UINT8 Address[4]
  )
{
  UINT8 Value[4];

  for (UINTN Index = 0; Index < 4; Index++) {
    UINTN Number = 0;
    UINTN Digits = 0;
    while (*Text >= L'0' && *Text <= L'9') {
      Number = Number * 10 + (*Text++ - L'0');
      if (++Digits > 3 || Number > 255) {
        return FALSE;
      }
    }
    if (Digits == 0 || *Text != (Index == 3 ? 0 : L'.')) {
      return FALSE;
    }
    Value[Index] = (UINT8)Number;
    Text++;
  }
  CopyMem (Address, Value, sizeof (Value));
  return TRUE;
}

STATIC UINT32
Ipv4Value (
  IN CONST UINT8 Address[4]
  )
{
  return LShiftU64 (Address[0], 24) | (Address[1] << 16) | (Address[2] << 8) | Address[3];
}

BOOLEAN
M6NetworkConfigured (
  IN CONST M6_NETWORK_POLICY *Policy
  )
{
  if (Policy->BootMode == M6_NET_AUTO) {
    return TRUE;
  }
  if (Policy->BootMode == M6_NET_CUSTOM && Policy->Url[0] == 0) {
    return FALSE;
  }
  if (!Policy->StaticIpv4) {
    return TRUE;
  }

  UINT32 Address = Ipv4Value (Policy->Address);
  UINT32 Mask = Ipv4Value (Policy->Mask);
  UINT32 Gateway = Ipv4Value (Policy->Gateway);
  UINT32 Host = ~Mask;
  return Policy->Address[0] > 0 && Policy->Address[0] < 224 &&
         Mask != 0 && Host >= 3 && (Host & (Host + 1)) == 0 &&
         (Address & Host) != 0 && (Address & Host) != Host &&
         (Gateway == 0 || ((Gateway & Mask) == (Address & Mask) &&
                           (Gateway & Host) != 0 && (Gateway & Host) != Host && Gateway != Address));
}

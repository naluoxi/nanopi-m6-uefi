/** @file
  NanoPi M6 network setup and read-only SNP inventory.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Setup.h"
#include "NetworkPolicy.h"
#include <Guid/NetworkStackConfigFormSet.h>
#include <Pi/PiFirmwareFile.h>
#include <Library/DxeServicesLib.h>
#include <Library/PcdLib.h>
#include <Protocol/SimpleNetwork.h>

VOID
NetworkInventory (
  IN OUT SETUP *Setup
  )
{
  EFI_STATUS Status;
  EFI_HANDLE *Handles;
  UINTN Count;
  EFI_SIMPLE_NETWORK_PROTOCOL *Seen[32];
  UINTN Used = 0;
  UINTN Length = 0;
  CHAR16 *Summary;
  UINTN Size;

  EfiBootManagerConnectAll ();
  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleNetworkProtocolGuid, NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"No firmware Ethernet interface", Status);
    return;
  }

  // IP children can publish the same SNP as their physical controller.
  Size = MIN (Count, ARRAY_SIZE (Seen)) * 320 * sizeof (CHAR16);
  Summary = AllocateZeroPool (Size);
  if (Summary == NULL) {
    FreePool (Handles);
    StatusMessage (&Setup->Console, L"Network inventory", EFI_OUT_OF_RESOURCES);
    return;
  }

  for (UINTN Index = 0; Index < Count && Used < ARRAY_SIZE (Seen); Index++) {
    EFI_SIMPLE_NETWORK_PROTOCOL *Snp;
    EFI_SIMPLE_NETWORK_MODE *Mode;
    UINTN Previous;
    CHAR16 *Path;
    UINT8 *Mac;
    CONST CHAR16 *Link;

    Status = gBS->HandleProtocol (Handles[Index], &gEfiSimpleNetworkProtocolGuid, (VOID **)&Snp);
    if (EFI_ERROR (Status) || Snp->Mode == NULL || Snp->Mode->HwAddressSize != 6) {
      continue;
    }

    for (Previous = 0; Previous < Used; Previous++) {
      if (Seen[Previous] == Snp) {
        break;
      }
    }
    if (Previous < Used) {
      continue;
    }
    Mode = Snp->Mode;
    Mac = Mode->CurrentAddress.Addr;
    Link = !Mode->MediaPresentSupported || Mode->State != EfiSimpleNetworkInitialized ? L"Unknown before initialization" :
           Mode->MediaPresent ? L"Up" : L"Down";
    Path = ConvertDevicePathToText (DevicePathFromHandle (Handles[Index]), TRUE, TRUE);
    Seen[Used++] = Snp;
    Length += UnicodeSPrint (Summary + Length, Size - Length * sizeof (CHAR16),
                   L"%sEthernet %u\r\nMAC %02x:%02x:%02x:%02x:%02x:%02x\r\nLink: %s\r\n%s",
                   Used > 1 ? L"\r\n\r\n" : L"", Used, Mac[0], Mac[1], Mac[2], Mac[3], Mac[4], Mac[5], Link,
                   Path == NULL ? L"Device path unavailable" : Path);

    if (Path != NULL) {
      FreePool (Path);
    }
  }
  FreePool (Handles);
  Message (&Setup->Console, L"Ethernet controller status",
           Used > 0 ? Summary : L"No Ethernet interface reported a valid address.");
  FreePool (Summary);
}

VOID
NetworkMenu (
  IN OUT SETUP *Setup
  )
{
  UINTN Cursor = 0;
  SETTING *Item = &Setup->Settings[SettingNetwork];
  M6_NETWORK_POLICY Policy;
  EFI_STATUS Status;
  CHAR16 Mode[50], Method[45], Timeout[60], Url[M6_URL_CAPACITY + 20];
  CHAR16 Ip[4][44];
  CHAR16 NativeMode[70];
  CHAR16 BootMode[70];
  CONST CHAR16 *BootModes[] = { L"Auto (DHCP/PXE)", L"Custom URL", L"Interactive Shell" };
  SETTING *NativeSetting = &Setup->Settings[SettingNativeNetwork];
  CONST CHAR16 *Titles[] = { L"IP Address", L"Subnet Mask", L"Gateway", L"DNS Server" };

  for (;;) {
    M6NetworkDecode (Item->Pending, Item->PendingSize, &Policy);
    UINT8 *Addresses[] = { Policy.Address, Policy.Mask, Policy.Gateway, Policy.Dns };
    NETWORK_STACK_CONFIG_VARSTORE_DATA Native = {
      FixedPcdGetBool (PcdNetworkStackEnabledDefault),
      FixedPcdGetBool (PcdNetworkStackIpv4EnabledDefault),
      FixedPcdGetBool (PcdNetworkStackIpv6EnabledDefault),
      FixedPcdGetBool (PcdNetworkStackPxeBootEnabledDefault),
      FixedPcdGetBool (PcdNetworkStackHttpBootEnabledDefault)
    };
    if (NativeSetting->PendingSize == sizeof (Native)) {
      CopyMem (&Native, NativeSetting->Pending, sizeof (Native));
    }
    UnicodeSPrint (NativeMode, sizeof (NativeMode), L"EDK2 Network Stack (next boot): %s",
                   Native.Enabled ? L"Enabled" : L"Disabled");
    CONST CHAR16 *Items[] = { L"Ethernet controller status", Mode, Method, Ip[0], Ip[1],
                             Ip[2], Ip[3], Timeout, Url, L"Clear iPXE script URL", NativeMode, BootMode };

    UnicodeSPrint (Mode, sizeof (Mode), L"iPXE Network Boot: %s", Policy.Enabled ? L"Enabled" : L"Disabled");
    UnicodeSPrint (BootMode, sizeof (BootMode), L"iPXE boot method: %s", BootModes[Policy.BootMode]);
    UnicodeSPrint (Method, sizeof (Method), L"IPv4 configuration: %s",
                   Policy.BootMode == M6_NET_AUTO ? L"DHCP (Auto)" : Policy.StaticIpv4 ? L"Static" : L"DHCP");
    UnicodeSPrint (Timeout, sizeof (Timeout), L"Initialization timeout: %u seconds", Policy.Timeout);
    UnicodeSPrint (Url, sizeof (Url), L"iPXE script URL: %s", Policy.Url[0] ? Policy.Url : L"Not set");
    for (UINTN Index = 0; Index < ARRAY_SIZE (Addresses); Index++) {
      CONST UINT8 *A = Addresses[Index];
      UnicodeSPrint (Ip[Index], sizeof (Ip[Index]), L"%s: %u.%u.%u.%u",
                     Titles[Index], A[0], A[1], A[2], A[3]);
    }

    UINTN Choice = PickListAt (&Setup->Console, L"Network Configuration",
                               L"iPXE and EDK2 use separate preboot stacks. Linux settings are unchanged.",
                               Items, ARRAY_SIZE (Items), &Cursor);
    if (Choice == MAX_UINTN) {
      return;
    }
    if (Choice == 0) {
      NetworkInventory (Setup);
      continue;
    }
    if (Choice == 10) {
      Native.Enabled = !Native.Enabled;
      Status = PendingSet (NativeSetting, sizeof (Native), &Native);
      if (EFI_ERROR (Status)) {
        StatusMessage (&Setup->Console, L"Cannot stage EDK2 stack setting", Status);
      }
      continue;
    }
    if (Choice == 11) {
      UINTN Selected = Choose (&Setup->Console, L"iPXE boot method", NULL, BootModes, ARRAY_SIZE (BootModes), Policy.BootMode);
      if (Selected == MAX_UINTN) {
        continue;
      }
      Policy.BootMode = (UINT16)Selected;
    } else if (Choice == 1) {
      Policy.Enabled = !Policy.Enabled;
    } else if (Choice == 2) {
      if (Policy.BootMode == M6_NET_AUTO) {
        Message (&Setup->Console, L"IPv4 configuration", L"Auto uses DHCP to obtain the boot target.");
        continue;
      }
      Policy.StaticIpv4 = !Policy.StaticIpv4;
    } else if (Choice >= 3 && Choice <= 6) {
      CHAR16 Text[16];
      UINT8 *A = Addresses[Choice - 3];
      UnicodeSPrint (Text, sizeof (Text), L"%u.%u.%u.%u", A[0], A[1], A[2], A[3]);
      if (!EditText (&Setup->Console, Titles[Choice - 3], Text, ARRAY_SIZE (Text))) {
        continue;
      }
      if (!M6ParseIpv4 (Text, A)) {
        Message (&Setup->Console, L"Invalid IPv4 address", L"Use four decimal octets from 0 to 255.");
        continue;
      }
    } else if (Choice == 7) {
      CHAR16 Text[3];
      UnicodeSPrint (Text, sizeof (Text), L"%u", Policy.Timeout);
      if (!EditText (&Setup->Console, L"Initialization timeout (1-30 seconds)", Text, ARRAY_SIZE (Text))) {
        continue;
      }
      UINTN Value = StrDecimalToUintn (Text);
      if (Value < 1 || Value > 30 || Text[0] < L'0' || Text[0] > L'9' ||
          (Text[1] != 0 && (Text[1] < L'0' || Text[1] > L'9'))) {
        Message (&Setup->Console, L"Invalid timeout", L"Use a number from 1 to 30 seconds.");
        continue;
      }
      Policy.Timeout = (UINT8)Value;
    } else if (Choice == 8) {
      if (!EditText (&Setup->Console, L"iPXE script URL (http, https or tftp)", Policy.Url, ARRAY_SIZE (Policy.Url))) {
        continue;
      }
      if (!M6ValidUrl (Policy.Url)) {
        Message (&Setup->Console, L"Invalid URL", L"Use a URL without credentials, spaces or shell characters.");
        continue;
      }
    } else {
      ZeroMem (Policy.Url, sizeof (Policy.Url));
      if (Policy.BootMode == M6_NET_CUSTOM) {
        Policy.BootMode = M6_NET_AUTO;
      }
    }

    Status = PendingSet (Item, sizeof (Policy), &Policy);
    if (EFI_ERROR (Status)) {
      StatusMessage (&Setup->Console, L"Cannot stage network settings", Status);
    }
  }
}

VOID
StartNetworkBoot (
  IN OUT SETUP *Setup
  )
{
  EFI_DEVICE_PATH_PROTOCOL *Path;
  EFI_STATUS Status;

  if (!NetworkBootEnabled ()) {
    Message (&Setup->Console, L"iPXE Network Boot", L"Enable and save iPXE Network Boot first.");
    return;
  }

  Status = GetFileDevicePathFromAnyFv (&gM6NetworkBootGuid, EFI_SECTION_PE32, 0, &Path);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Embedded iPXE launcher unavailable", Status);
    return;
  }
  BootPath (Setup, Path, L"iPXE Network Boot", FALSE);
  FreePool (Path);
}

BOOLEAN
NetworkBootEnabled (VOID)
{
  M6_NETWORK_POLICY Policy;
  return !EFI_ERROR (M6GetNetworkPolicy (&Policy)) && Policy.Enabled;
}

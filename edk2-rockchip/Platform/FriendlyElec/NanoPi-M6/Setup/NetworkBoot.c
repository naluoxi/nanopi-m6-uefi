/** @file
  Start the embedded iPXE application with saved preboot network settings.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "NetworkPolicy.h"
#include <Library/BaseLib.h>
#include <Pi/PiFirmwareFile.h>
#include <Library/DxeServicesLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootManagerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleNetwork.h>

#define IP_FMT  L"%u.%u.%u.%u"
#define IP_ARGS(a) (a)[0], (a)[1], (a)[2], (a)[3]

EFI_STATUS
EFIAPI
NetworkBootEntry (
  IN EFI_HANDLE Image,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  M6_NETWORK_POLICY Policy;
  EFI_STATUS Status = M6GetNetworkPolicy (&Policy);
  EFI_DEVICE_PATH_PROTOCOL *Path;
  EFI_HANDLE Child;
  EFI_LOADED_IMAGE_PROTOCOL *Loaded;
  VOID *Snp;
  CHAR16 Script[640];
  CHAR16 Interface[320];

  if (EFI_ERROR (Status)) {
    return Status;
  }
  if (!Policy.Enabled) {
    return EFI_UNSUPPORTED;
  }
  if (!M6NetworkConfigured (&Policy)) {
    Print (L"iPXE: complete the static IPv4 settings in Setup.\n");
    return EFI_INVALID_PARAMETER;
  }
  Status = GetFileDevicePathFromAnyFv (&gM6IpxePayloadGuid, EFI_SECTION_PE32, 0, &Path);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // Driver binding only happens here or in explicit status discovery. No DHCP in BDS.
  EfiBootManagerConnectAll ();
  Status = gBS->LocateProtocol (&gEfiSimpleNetworkProtocolGuid, NULL, &Snp);
  if (EFI_ERROR (Status)) {
    FreePool (Path);
    Print (L"iPXE: no firmware network interface. Returning to Boot Manager.\n");
    return Status;
  }

  Status = gBS->LoadImage (FALSE, Image, Path, NULL, 0, &Child);
  FreePool (Path);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = gBS->HandleProtocol (Child, &gEfiLoadedImageProtocolGuid, (VOID **)&Loaded);
  if (!EFI_ERROR (Status)) {
    if (Policy.StaticIpv4) {
      UnicodeSPrint (Interface, sizeof (Interface),
                     L"ifopen net0 || goto failed\niflinkwait --timeout %u net0 || goto failed\n"
                     L"set net0/ip " IP_FMT L"\nset net0/netmask " IP_FMT L"\nset net0/gateway " IP_FMT
                     L"\nset dns " IP_FMT L"\n",
                     Policy.Timeout * 1000, IP_ARGS (Policy.Address), IP_ARGS (Policy.Mask),
                     IP_ARGS (Policy.Gateway), IP_ARGS (Policy.Dns));
    } else {
      UnicodeSPrint (Interface, sizeof (Interface), L"dhcp --timeout %u net0 || goto failed\n",
                     Policy.Timeout * 1000);
    }

    UnicodeSPrint (Script, sizeof (Script),
                   L"ipxe.efi #!ipxe\n%s%s%s%s\nexit\n"
                   L":failed\necho NanoPi iPXE network boot failed. Returning to Boot Manager.\nexit\n",
                   Interface,
                   Policy.Url[0] == 0 ? L"shell" : L"chain --timeout 15000 ",
                   Policy.Url, Policy.Url[0] == 0 ? L"" : L" || goto failed");
    Loaded->LoadOptions = Script;
    Loaded->LoadOptionsSize = (UINT32)StrSize (Script);
    Status = gBS->StartImage (Child, NULL, NULL);
    // The EFI core unloads applications which return. An application that never
    // returned cannot leave a borrowed stack buffer in use here.
    return EFI_ERROR (Status) ? Status : EFI_ABORTED;
  }

  gBS->UnloadImage (Child);
  return Status;
}

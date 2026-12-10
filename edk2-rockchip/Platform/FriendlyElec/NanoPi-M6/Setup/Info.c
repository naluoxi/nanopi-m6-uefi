/** @file
  Read-only firmware, SMBIOS and EFI runtime inventory.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "Setup.h"
#include <IndustryStandard/SmBios.h>
#include <Guid/Fdt.h>
#include <libfdt.h>
#include <Library/PcdLib.h>
#include <Protocol/Smbios.h>

STATIC
VOID
SmbiosString (
  IN EFI_SMBIOS_TABLE_HEADER *Header,
  IN UINT8 Index,
  OUT CHAR16 *Value
  )
{
  CONST CHAR8 *Text;

  if (Index == 0) {
    return;
  }

  Text = (CONST CHAR8 *)Header + Header->Length;
  while (Index > 1 && *Text != '\0') {
    Text += AsciiStrSize (Text);
    Index--;
  }

  if (*Text != '\0') {
    UnicodeSPrint (Value, 100 * sizeof (CHAR16), L"%a", Text);
  }
}

VOID
MainValues (
  IN SETUP *Setup,
  OUT CHAR16 Values[][100]
  )
{
  EFI_SMBIOS_PROTOCOL *Smbios;
  EFI_SMBIOS_HANDLE Handle;
  EFI_SMBIOS_TABLE_HEADER *Header;
  SMBIOS_TABLE_TYPE1 *System;
  SMBIOS_TABLE_TYPE4 *Processor;
  SMBIOS_TABLE_TYPE17 *Memory;
  EFI_TIME Time;
  EFI_STATUS Status;
  UINTN Cores;
  UINT64 MemoryKiB;
  CONST CHAR16 *Build;

  for (UINTN Index = 0; Index < MAIN_VALUE_COUNT; Index++) {
    StrCpyS (Values[Index], 100, L"Unknown");
  }

  if (gST->FirmwareVendor != NULL) {
    UnicodeSPrint (Values[2], sizeof (Values[2]), L"%s 0x%08x", gST->FirmwareVendor, gST->FirmwareRevision);
  }

  Build = PcdGetPtr (PcdFirmwareVersionString);
  if (Build != NULL && Build[0] != 0) {
    UnicodeSPrint (Values[3], sizeof (Values[3]), L"%s", Build);
  }

  VOID *Platform;
  BOOLEAN M6 = !EFI_ERROR (gBS->LocateProtocol (&gM6CpuInfoProtocolGuid, NULL, &Platform));
  StrCpyS (Values[4], 100, M6 ? L"ARM64 / RK3588S" : L"ARM64");
  Cores = 0;
  MemoryKiB = 0;
  Status = gBS->LocateProtocol (&gEfiSmbiosProtocolGuid, NULL, (VOID **)&Smbios);
  if (!EFI_ERROR (Status)) {
    Handle = SMBIOS_HANDLE_PI_RESERVED;
    while (!EFI_ERROR (Smbios->GetNext (Smbios, &Handle, NULL, &Header, NULL))) {
      if (Header->Type == SMBIOS_TYPE_SYSTEM_INFORMATION &&
          Header->Length > OFFSET_OF (SMBIOS_TABLE_TYPE1, Version)) {
        System = (SMBIOS_TABLE_TYPE1 *)Header;
        SmbiosString (Header, System->ProductName, Values[0]);
        SmbiosString (Header, System->Version, Values[1]);
      } else if (Header->Type == SMBIOS_TYPE_PROCESSOR_INFORMATION &&
                 Header->Length > OFFSET_OF (SMBIOS_TABLE_TYPE4, CoreCount)) {
        Processor = (SMBIOS_TABLE_TYPE4 *)Header;
        if (Processor->CoreCount == 0xff &&
            Header->Length >= OFFSET_OF (SMBIOS_TABLE_TYPE4, CoreCount2) + sizeof (UINT16)) {
          Cores += Processor->CoreCount2;
        } else if (Processor->CoreCount != 0xff) {
          Cores += Processor->CoreCount;
        }
      } else if (Header->Type == SMBIOS_TYPE_MEMORY_DEVICE &&
                 Header->Length >= OFFSET_OF (SMBIOS_TABLE_TYPE17, Size) + sizeof (UINT16)) {
        Memory = (SMBIOS_TABLE_TYPE17 *)Header;
        if (Memory->Size == 0x7fff &&
            Header->Length >= OFFSET_OF (SMBIOS_TABLE_TYPE17, ExtendedSize) + sizeof (UINT32)) {
          MemoryKiB += LShiftU64 (Memory->ExtendedSize, 10);
        } else if ((Memory->Size != 0xffff) && (Memory->Size != 0x7fff)) {
          MemoryKiB += Memory->Size & BIT15 ? Memory->Size & ~BIT15 : LShiftU64 (Memory->Size, 10);
        }
      }
    }
  }

  if (Cores != 0) {
    UnicodeSPrint (Values[5], sizeof (Values[5]), L"%u (SMBIOS)", Cores);
  }

  if (MemoryKiB != 0) {
    UnicodeSPrint (Values[6], sizeof (Values[6]), L"%Lu MiB (SMBIOS)", RShiftU64 (MemoryKiB, 10));
  }

  // Report actual published table separately from edited settings.
  VOID *Fdt;
  if (!EFI_ERROR (EfiGetSystemConfigurationTable (&gFdtTableGuid, &Fdt)) && Fdt != NULL) {
    if (fdt_check_header (Fdt) == 0 && fdt_node_check_compatible (Fdt, 0, "friendlyarm,nanopi-m6") == 0) {
      StrCpyS (Values[7], 100, L"Mainline FDT active");
    } else if (fdt_check_header (Fdt) == 0 && fdt_node_check_compatible (Fdt, 0, "friendlyelec,nanopi-m6") == 0) {
      StrCpyS (Values[7], 100, L"Vendor FDT active");
    } else {
      StrCpyS (Values[7], 100, L"Other FDT active");
    }
  } else {
    StrCpyS (Values[7], 100, L"Not published");
  }

  BOOLEAN BoardRtc = !EFI_ERROR (gBS->LocateProtocol (&gPcf8563RealTimeClockLibI2cMasterProtocolGuid,
                                                       NULL, &Platform));
  Status = ReadSetupTime (&Time);
  if ((Setup->RtcEdits & RTC_EDIT_DATE) != 0) {
    UnicodeSPrint (Values[8], sizeof (Values[8]), L"%04u-%02u-%02u *",
                   Setup->RtcPending.Year, Setup->RtcPending.Month, Setup->RtcPending.Day);
  } else if (!EFI_ERROR (Status)) {
    UnicodeSPrint (Values[8], sizeof (Values[8]), L"%04u-%02u-%02u", Time.Year, Time.Month, Time.Day);
  }

  if ((Setup->RtcEdits & RTC_EDIT_TIME) != 0) {
    UnicodeSPrint (Values[9], sizeof (Values[9]), L"%02u:%02u:%02u *",
                   Setup->RtcPending.Hour, Setup->RtcPending.Minute, Setup->RtcPending.Second);
  } else if (!EFI_ERROR (Status)) {
    UnicodeSPrint (Values[9], sizeof (Values[9]), L"%02u:%02u:%02u", Time.Hour, Time.Minute, Time.Second);
  }
  if (EFI_ERROR (Status)) {
    if (Status == EFI_NOT_READY) {
      StrCpyS (Values[10], 100, L"Invalid time; set both fields");
    } else {
      UnicodeSPrint (Values[10], sizeof (Values[10]), L"%r", Status);
    }
  } else {
    StrCpyS (Values[10], 100, L"EFI time readable");
  }
  StrCpyS (Values[11], 100, BoardRtc ? L"HYM8563, I2C6 / 0x51" : L"Platform EFI time service");
}

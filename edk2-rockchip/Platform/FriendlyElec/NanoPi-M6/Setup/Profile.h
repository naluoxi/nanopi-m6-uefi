/** @file NanoPi M6 V1 Setup profiles.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef M6_PROFILE_H
#define M6_PROFILE_H
#include "Setup.h"
#include "NetworkPolicy.h"

#define PROFILE_LIMIT 1024
#define PROFILE_ATTR (EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS)
#define PROFILE_RESERVE 8192

// Stable numeric field IDs. Never serialize EFI variables or C structures.
enum {
  Seconds = 1, Fdt, Tables, CpuL, CpuB0, CpuB1, Usb, GpuOff, NpuOff, Visible,
  NativeKms, Splash, Compat, Stack, Ipxe, Method, WaitSeconds, DiskRank,
  UsbRank, NetRank, FieldEnd
};
typedef struct {
  CHAR16 Name[25];
  CHAR16 Build[65];
  UINT32 Value[FieldEnd];
  BOOLEAN Private;
  M6_NETWORK_POLICY Net;
} PROFILE;

EFI_STATUS ProfileEncode (PROFILE *P, UINT8 *Bytes, UINTN *Size);
EFI_STATUS ProfileDecode (UINT8 *Bytes, UINTN Size, PROFILE *P);
EFI_STATUS ProfileCapture (SETUP *S, PROFILE *P);
EFI_STATUS ProfileApply (SETUP *S, PROFILE *P);
#endif

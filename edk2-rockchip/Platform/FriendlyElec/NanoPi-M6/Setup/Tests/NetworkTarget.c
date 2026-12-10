/** @file
  Return a visible marker after an actual EFI network chainload.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Uefi.h>
#include <Library/UefiLib.h>

EFI_STATUS
EFIAPI
NetworkTargetEntry (
  IN EFI_HANDLE Image,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  Print (L"FIXTURE NETWORK EFI TARGET EXECUTED\r\n");
  return EFI_SUCCESS;
}

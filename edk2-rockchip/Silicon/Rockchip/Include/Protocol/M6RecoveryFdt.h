/** @file
  Select the board's Mainline FDT for the lifetime of a Recovery EFI application.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef M6_RECOVERY_FDT_H_
#define M6_RECOVERY_FDT_H_

typedef EFI_STATUS (EFIAPI *M6_RECOVERY_FDT_CHANGE)(VOID);
typedef struct {
  M6_RECOVERY_FDT_CHANGE Begin;
  M6_RECOVERY_FDT_CHANGE End;
} M6_RECOVERY_FDT_PROTOCOL;

extern EFI_GUID gM6RecoveryFdtProtocolGuid;

#endif

/** @file
  Locate the dedicated Recovery EFI System Partition.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef M6_RECOVERY_PATH_H_
#define M6_RECOVERY_PATH_H_

#include <Uefi.h>
#include <Protocol/DevicePath.h>

EFI_STATUS FindRecoveryPath (OUT EFI_DEVICE_PATH_PROTOCOL **Path, IN BOOLEAN Dispatch);

#endif

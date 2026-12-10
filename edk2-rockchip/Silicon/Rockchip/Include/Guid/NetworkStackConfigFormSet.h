/** @file

  Copyright (c) 2025, Mario Bălănică <mariobalanica02@gmail.com>

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef NETWORK_STACK_CONFIG_FORMSET_H_
#define NETWORK_STACK_CONFIG_FORMSET_H_

#define NETWORK_STACK_CONFIG_FORMSET_GUID \
  { 0x663413e7, 0xed00, 0x41f6, { 0xa8, 0x24, 0xa9, 0x88, 0xd0, 0x45, 0x9d, 0xc8 } }

extern EFI_GUID  gNetworkStackConfigFormSetGuid;

#define NETWORK_STACK_CONFIG_DATA_VAR_NAME  L"NetworkStackConfigData"

#pragma pack (1)

typedef struct {
  BOOLEAN    Enabled;
  BOOLEAN    Ipv4Enabled;
  BOOLEAN    Ipv6Enabled;
  BOOLEAN    PxeBootEnabled;
  BOOLEAN    HttpBootEnabled;
} NETWORK_STACK_CONFIG_VARSTORE_DATA;

#pragma pack ()

#endif // __NETWORK_STACK_CONFIG_FORMSET_H__

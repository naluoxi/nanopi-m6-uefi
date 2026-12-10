/** @file

  Copyright (c) 2025, Mario Bălănică <mariobalanica02@gmail.com>

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef NETWORK_STACK_CONFIG_DXE_H_
#define NETWORK_STACK_CONFIG_DXE_H_

#include <Guid/NetworkStackConfigFormSet.h>

#define NETWORK_STACK_ENABLED_DEFAULT            FixedPcdGetBool(PcdNetworkStackEnabledDefault)
#define NETWORK_STACK_IPV4_ENABLED_DEFAULT       FixedPcdGetBool(PcdNetworkStackIpv4EnabledDefault)
#define NETWORK_STACK_IPV6_ENABLED_DEFAULT       FixedPcdGetBool(PcdNetworkStackIpv6EnabledDefault)
#define NETWORK_STACK_PXE_BOOT_ENABLED_DEFAULT   FixedPcdGetBool(PcdNetworkStackPxeBootEnabledDefault)
#define NETWORK_STACK_HTTP_BOOT_ENABLED_DEFAULT  FixedPcdGetBool(PcdNetworkStackHttpBootEnabledDefault)

#endif // __NETWORK_STACK_CONFIG_DXE_H__

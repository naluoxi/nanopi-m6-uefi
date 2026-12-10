/** @file
  NanoPi M6 preboot network policy.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef M6_NETWORK_POLICY_H_
#define M6_NETWORK_POLICY_H_

#include <Uefi.h>

#define M6_NETWORK_VARIABLE L"M6NetworkPolicy"
#define M6_NETWORK_VERSION  2

#define M6_NET_AUTO         0
#define M6_NET_CUSTOM       1
#define M6_NET_SHELL        2
#define M6_URL_CAPACITY     192
#define M6_DEFAULT_TIMEOUT  6

typedef struct {
  UINT8 Version;
  UINT8 Enabled;
  UINT8 StaticIpv4;
  UINT8 Timeout;
  UINT8 Address[4];
  UINT8 Mask[4];
  UINT8 Gateway[4];
  UINT8 Dns[4];
  CHAR16 Url[M6_URL_CAPACITY];
  UINT16 BootMode;
} M6_NETWORK_POLICY;

VOID M6NetworkDefaults (OUT M6_NETWORK_POLICY *Policy);
BOOLEAN M6NetworkDecode (IN CONST VOID *Data, IN UINTN Size, OUT M6_NETWORK_POLICY *Policy);
EFI_STATUS M6GetNetworkPolicy (OUT M6_NETWORK_POLICY *Policy);
BOOLEAN M6ValidUrl (IN CONST CHAR16 *Url);
BOOLEAN M6ParseIpv4 (IN CONST CHAR16 *Text, OUT UINT8 Address[4]);
BOOLEAN M6NetworkConfigured (IN CONST M6_NETWORK_POLICY *Policy);

#endif

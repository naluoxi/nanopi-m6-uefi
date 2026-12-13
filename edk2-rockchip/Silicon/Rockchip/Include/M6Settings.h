/** @file
  NanoPi M6 V1 platform settings shared by Setup and DXE.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef M6_SETTINGS_H_
#define M6_SETTINGS_H_

#define M6_CPU_POLICY_NAME  L"M6CpuPolicy"
#define M6_DEVICE_POLICY_NAME L"M6DevicePolicy"
#define M6_CLUSTER_COUNT 3
#define M6_CPU_DEFAULT 0
#define M6_CPU_MINIMUM 1
#define M6_CPU_MAXIMUM 2
#define M6_USB_HOST BIT0
#define M6_USB_OTG BIT1
#define M6_GPU_DISABLED BIT2
#define M6_NPU_DISABLED BIT3
#define M6_EMMC_VISIBLE BIT4
#define M6_NATIVE_KMS BIT5
#define M6_DEVICE_MASK (M6_USB_HOST | M6_USB_OTG | M6_GPU_DISABLED | M6_NPU_DISABLED | M6_EMMC_VISIBLE | M6_NATIVE_KMS)

typedef struct {
  UINT32 Mhz[M6_CLUSTER_COUNT];
} M6_CPU_POLICY;

typedef struct {
  UINT64      CurrentHz;
  UINT32      Microvolts; // Regulator setpoint, zero if unavailable.
  UINTN       Count;
  UINT32      Rates[14]; // MHz, limited to the measured firmware ceiling.
  EFI_STATUS  ApplyStatus;
} M6_CLUSTER;

typedef
EFI_STATUS
(EFIAPI *M6_READ_CLUSTER) (
  IN UINTN Index,
  OUT M6_CLUSTER *Info
  );

typedef struct {
  M6_READ_CLUSTER ReadCluster;
} M6_CPU_INFO_PROTOCOL;

extern EFI_GUID gM6SettingsGuid;
extern EFI_GUID gM6CpuInfoProtocolGuid;

#endif

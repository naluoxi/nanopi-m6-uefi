/** @file
  Boot-time M6 sensor provider. No samples are written to variables.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef M6_MONITOR_H_
#define M6_MONITOR_H_

#define M6_TS_COUNT  7

typedef struct {
  UINT32  Valid; // One bit per TSADC channel.
  INT32   MilliC[M6_TS_COUNT];
  UINT64  GpuHz;
  UINT64  NpuHz;
  UINT32  LittleUv;
  UINT32  GpuUv;
  UINT32  LogicUv;
  UINT32  DdrUv;
} M6_SENSORS;

typedef struct {
  VOID (EFIAPI *Sample)(OUT M6_SENSORS *Sensors);
} M6_MONITOR_PROTOCOL;

extern EFI_GUID gM6MonitorProtocolGuid;
#endif

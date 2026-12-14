/** @file M6 Setup sensor cache.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef M6_SETUP_MONITOR_H_
#define M6_SETUP_MONITOR_H_

typedef enum {
  PackageTemp, LittleTemp, Big0Temp, Big1Temp, CenterTemp, GpuTemp, NpuTemp, DiskTemp,
  LittleClock, Big0Clock, Big1Clock, GpuClock, NpuClock,
  LittleRail, Big0Rail, Big1Rail, GpuRail, LogicRail, DdrRail,
  DiskAlert, DiskSpare, DiskThreshold, DiskWear, DiskHours, DiskCycles, DiskUnsafe,
  DiskErrors, DiskErrorLog, SensorCount
} SENSOR_ID;

VOID RefreshSensors (IN BOOLEAN PollDisk);
VOID SensorValue (IN SENSOR_ID Id, OUT CHAR16 *Value);
BOOLEAN SensorAlert (IN SENSOR_ID Id);
#endif

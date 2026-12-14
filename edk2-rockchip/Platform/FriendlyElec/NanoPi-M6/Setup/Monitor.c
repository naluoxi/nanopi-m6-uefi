/** @file Firmware health inventory. Only issue read-only controller commands.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Setup.h"
#include "Monitor.h"
#include <M6Monitor.h>
#include <Protocol/NvmExpressPassthru.h>

STATIC M6_SENSORS mBoard;
STATIC M6_CLUSTER mCpu[M6_CLUSTER_COUNT];
STATIC UINT8      mSmart[512];
STATIC BOOLEAN    mDiskValid;

STATIC
BOOLEAN
ReadHealth (
  VOID
  )
{
  EFI_NVM_EXPRESS_PASS_THRU_PROTOCOL *Nvme;
  EFI_NVM_EXPRESS_PASS_THRU_COMMAND_PACKET Packet;
  EFI_NVM_EXPRESS_COMMAND Cmd;
  EFI_NVM_EXPRESS_COMPLETION Completion;
  EFI_STATUS Status;
  UINTN Align;
  BOOLEAN Valid;
  VOID *Buffer;

  // One onboard NVMe slot. Report controller-wide health, not namespace data.
  Status = gBS->LocateProtocol (&gEfiNvmExpressPassThruProtocolGuid, NULL, (VOID **)&Nvme);
  if (EFI_ERROR (Status) || Nvme->Mode == NULL) {
    return FALSE;
  }

  Align = MAX (Nvme->Mode->IoAlign, EFI_PAGE_SIZE);
  if (Align > SIZE_1MB || (Align & (Align - 1)) != 0) {
    return FALSE;
  }

  Buffer = AllocateAlignedPages (1, Align);
  if (Buffer == NULL) {
    return FALSE;
  }

  ZeroMem (Buffer, sizeof (mSmart));
  ZeroMem (&Cmd, sizeof (Cmd));
  ZeroMem (&Completion, sizeof (Completion));
  ZeroMem (&Packet, sizeof (Packet));
  Cmd.Cdw0.Opcode = 2; // Get Log Page
  Cmd.Nsid = MAX_UINT32;
  Cmd.Flags = CDW10_VALID;
  // Log 02h, retain asynchronous events, 128 DWORDs (zero-based).
  Cmd.Cdw10 = (127U << 16) | BIT15 | 2;
  Packet.CommandTimeout = 20000000;
  Packet.TransferBuffer = Buffer;
  Packet.TransferLength = sizeof (mSmart);
  Packet.QueueType = NVME_ADMIN_QUEUE;
  Packet.NvmeCmd = &Cmd;
  Packet.NvmeCompletion = &Completion;
  Status = Nvme->PassThru (Nvme, Cmd.Nsid, &Packet, NULL);
  Valid = !EFI_ERROR (Status) && Packet.TransferLength == sizeof (mSmart) &&
          (Completion.DW3 & 0xFFFE0000U) == 0 && !IsZeroBuffer (Buffer, sizeof (mSmart));
  if (Valid) {
    CopyMem (mSmart, Buffer, sizeof (mSmart));
  }

  FreeAlignedPages (Buffer, 1);
  return Valid;
}

VOID
RefreshSensors (
  IN BOOLEAN PollDisk
  )
{
  M6_MONITOR_PROTOCOL *Monitor;
  M6_CPU_INFO_PROTOCOL *Cpu;

  ZeroMem (&mBoard, sizeof (mBoard));
  ZeroMem (mCpu, sizeof (mCpu));
  if (!EFI_ERROR (gBS->LocateProtocol (&gM6MonitorProtocolGuid, NULL, (VOID **)&Monitor))) {
    Monitor->Sample (&mBoard);
  }
  if (!EFI_ERROR (gBS->LocateProtocol (&gM6CpuInfoProtocolGuid, NULL, (VOID **)&Cpu))) {
    for (UINTN I = 0; I < ARRAY_SIZE (mCpu); I++) {
      if (EFI_ERROR (Cpu->ReadCluster (I, &mCpu[I]))) {
        ZeroMem (&mCpu[I], sizeof (mCpu[I]));
      }
    }
  }

  if (PollDisk) {
    mDiskValid = ReadHealth ();
  }
}

STATIC CONST UINT8 mChannel[] = { 0, 3, 1, 2, 4, 5, 6 };

BOOLEAN
SensorAlert (
  IN SENSOR_ID Id
  )
{
  if (Id <= NpuTemp) {
    return (mBoard.Valid & (1U << mChannel[Id])) && mBoard.MilliC[mChannel[Id]] >= 85000;
  }

  return mDiskValid && ((Id == DiskAlert && mSmart[0] != 0) ||
                       (Id == DiskTemp && (mSmart[0] & BIT1) != 0) ||
                       (Id == DiskWear && mSmart[5] >= 100) ||
                       (Id == DiskSpare && mSmart[3] < mSmart[4]));
}

VOID
SensorValue (
  IN SENSOR_ID Id,
  OUT CHAR16 *Value
  )
{
  STATIC CONST UINT8 Counters[] = { 128, 112, 144, 160, 176 };
  INT32 Temp;
  UINT32 Uv;
  UINT64 Hz;
  UINTN Offset;
  UINTN Size = 100 * sizeof (CHAR16);

  StrCpyS (Value, 100, L"N/A");
  if (Id <= NpuTemp) {
    if ((mBoard.Valid & (1U << mChannel[Id])) != 0) {
      Temp = mBoard.MilliC[mChannel[Id]];
      UnicodeSPrint (Value, Size, L"%s%d C", Temp < 0 ? L"-" : L"", (ABS (Temp) + 500) / 1000);
    }
  } else if (Id >= LittleClock && Id <= NpuClock) {
    Hz = Id == GpuClock ? mBoard.GpuHz : Id == NpuClock ? mBoard.NpuHz : mCpu[Id - LittleClock].CurrentHz;
    if (Hz >= 1000000 && Hz < 10000000000ULL) {
      UnicodeSPrint (Value, Size, L"%u MHz", (UINT32)(Hz / 1000000));
    }
  } else if (Id >= LittleRail && Id <= DdrRail) {
    switch (Id) {
      case LittleRail: Uv = mBoard.LittleUv; break;
      case Big0Rail:   Uv = mCpu[1].Microvolts; break;
      case Big1Rail:   Uv = mCpu[2].Microvolts; break;
      case GpuRail:    Uv = mBoard.GpuUv; break;
      case LogicRail:  Uv = mBoard.LogicUv; break;
      default:         Uv = mBoard.DdrUv; break;
    }
    if (Uv >= 400000 && Uv <= 1500000) {
      UnicodeSPrint (Value, Size, L"%u.%05u V", Uv / 1000000, (Uv % 1000000) / 10);
    }
  } else if (mDiskValid) {
    if (Id == DiskTemp) {
      Temp = ReadUnaligned16 ((UINT16 *)&mSmart[1]);
      if (Temp >= 233 && Temp <= 423) {
        UnicodeSPrint (Value, Size, L"%d C", Temp - 273);
      }
    } else if (Id == DiskAlert) {
      UnicodeSPrint (Value, Size, L"0x%02x", (UINT32)mSmart[0]);
    } else if (Id >= DiskSpare && Id <= DiskWear) {
      UINT8 Percent = mSmart[3 + Id - DiskSpare];
      if (Percent <= 100 || Id == DiskWear) {
        UnicodeSPrint (Value, Size, L"%u%%", (UINT32)Percent);
      }
    } else if (Id >= DiskHours && Id < SensorCount) {
      Offset = Counters[Id - DiskHours];
      if (IsZeroBuffer (&mSmart[Offset + 8], 8)) {
        UnicodeSPrint (Value, Size, L"%lu", ReadUnaligned64 ((UINT64 *)&mSmart[Offset]));
      }
    }
  }
}

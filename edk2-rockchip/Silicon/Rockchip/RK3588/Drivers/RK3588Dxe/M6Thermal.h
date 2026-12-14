/** @file
  RK3588 TSADC polling for M6 Setup. Included by the DXE provider and host tests.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef M6_THERMAL_H_
#define M6_THERMAL_H_

#define M6_TS_BASE    0xFEC00000U
#define M6_TS_AUTO    (M6_TS_BASE + 0x04)
#define M6_TS_SOURCE  (M6_TS_BASE + 0x0C)
#define M6_TS_PERIOD  (M6_TS_BASE + 0x154)
#define M6_TS_MASK    0x7FU

STATIC
BOOLEAN
M6ConvertTemp (
  IN UINT32 Code,
  OUT INT32 *MilliC
  )
{
  // RK3588 transfer curve, also used in Linux rockchip_thermal.c.
  // Reject open-ended saturation values rather than showing plausible data.
  if (Code < 215 || Code > 395) {
    return FALSE;
  }

  if (Code <= 285) {
    *MilliC = -40000 + ((INT32)Code - 215) * 65000 / 70;
  } else if (Code <= 350) {
    *MilliC = 25000 + ((INT32)Code - 285) * 60000 / 65;
  } else {
    *MilliC = 85000 + ((INT32)Code - 350) * 40000 / 45;
  }

  return TRUE;
}

STATIC
VOID
M6ReadTemperatures (
  OUT M6_SENSORS *Data
  )
{
  UINT32 Sources;
  UINT32 Period = 0;
  BOOLEAN Start;

  Data->Valid = 0;
  // Gate and reset bits for PCLK_TSADC and CLK_TSADC in CRU bank 12.
  if (((MmioRead32 (0xFD7C0830) | MmioRead32 (0xFD7C0A30)) & 3) != 0) {
    return;
  }

  Sources = MmioRead32 (M6_TS_SOURCE) & M6_TS_MASK;
  Start = (MmioRead32 (M6_TS_AUTO) & BIT0) == 0;
  if (Start) {
    // Only borrow an idle ADC with the verified 24 MHz / 12 clock.
    // Never start an armed alarm, alter TSHUT or reprogram the CRU.
    if (Sources != 0 || (MmioRead32 (0xFD7C03A4) & 0x1FF) != 0x10B ||
        ((MmioRead32 (M6_TS_BASE + 0x14) | MmioRead32 (M6_TS_BASE + 0x18) |
          MmioRead32 (M6_TS_BASE + 0x1C)) & M6_TS_MASK) != 0) {
      return;
    }

    Period = MmioRead32 (M6_TS_PERIOD);
    MmioWrite32 (M6_TS_PERIOD, 5000);
    MmioWrite32 (M6_TS_SOURCE, (M6_TS_MASK << 16) | M6_TS_MASK);
    MmioWrite32 (M6_TS_AUTO, BIT16 | BIT0);
    gBS->Stall (25000);
    Sources = MmioRead32 (M6_TS_SOURCE) & M6_TS_MASK;
  }

  if ((MmioRead32 (M6_TS_AUTO) & BIT0) != 0) {
    for (UINTN Index = 0; Index < M6_TS_COUNT; Index++) {
      if ((Sources & (1U << Index)) != 0 &&
          M6ConvertTemp (MmioRead32 (M6_TS_BASE + 0x2C + Index * 4) & 0x1FF, &Data->MilliC[Index])) {
        Data->Valid |= 1U << Index;
      }
    }
  }

  if (Start) {
    MmioWrite32 (M6_TS_AUTO, BIT16);
    MmioWrite32 (M6_TS_SOURCE, M6_TS_MASK << 16);
    MmioWrite32 (M6_TS_PERIOD, Period);
  }
}
#endif

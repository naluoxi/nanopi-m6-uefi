/** @file
 *
 *  Copyright (c) 2022, Jared McNeill <jmcneill@invisible.ca>
 *  Copyright (c) 2023, Mario Bălănică <mariobalanica02@gmail.com>
 *
 *  SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 **/

#include <Base.h>
#include <Library/DebugLib.h>
#include <Library/TimerLib.h>
#include <Library/PcdLib.h>

#include "EthernetPhy.h"

/* Realtek RTL8211F PHY registers */
#define PAGSR      0x1F
#define LCR        0x10
#define LCR_VALUE  0x6940

//
// RGMII-RXID on GMAC1: the SoC delays TX, the RTL8211F delays RX.
// Use the board MDIO address rather than relying on address zero aliasing.
//
STATIC
EFI_STATUS
ConfigureRxId (
  IN EFI_PHYSICAL_ADDRESS  GmacBase
  )
{
  UINT16  Tx;
  UINT16  Rx;
  UINT16  Control;
  UINTN   Retry;

  Tx = Rx = Control = MAX_UINT16;
  PhyWrite (GmacBase, 1, PAGSR, 0xD08);
  PhyRead (GmacBase, 1, PAGSR, &Control);
  if (Control != 0xD08) {
    goto Restore;
  }

  PhyRead (GmacBase, 1, 0x11, &Tx);
  PhyRead (GmacBase, 1, 0x15, &Rx);
  if ((Tx == MAX_UINT16) || (Rx == MAX_UINT16)) {
    goto Restore;
  }

  PhyWrite (GmacBase, 1, 0x11, Tx & ~BIT8);
  PhyWrite (GmacBase, 1, 0x15, Rx | BIT3);
  PhyWrite (GmacBase, 1, PAGSR, 0);
  Control = MAX_UINT16;
  PhyRead (GmacBase, 1, PAGSR, &Control);
  if (Control != 0) {
    return EFI_DEVICE_ERROR;
  }

  Control = MAX_UINT16;
  PhyRead (GmacBase, 1, 0, &Control);
  if (Control == MAX_UINT16) {
    return EFI_DEVICE_ERROR;
  }

  PhyWrite (GmacBase, 1, 0, Control | BIT15);
  for (Retry = 0; Retry < 50; Retry++) {
    Control = MAX_UINT16;
    PhyRead (GmacBase, 1, 0, &Control);
    if ((Control & BIT15) == 0) {
      return EFI_SUCCESS;
    }
  }

  return EFI_TIMEOUT;

Restore:
  PhyWrite (GmacBase, 1, PAGSR, 0);
  return EFI_DEVICE_ERROR;
}

STATIC
VOID
RTL8211FPhyInit (
  IN EFI_PHYSICAL_ADDRESS  GmacBase
  )
{
  PhyWrite (GmacBase, 0, PAGSR, 0xD04);
  MicroSecondDelay (10000);
  PhyWrite (GmacBase, 0, LCR, LCR_VALUE);
  MicroSecondDelay (10000);
  PhyWrite (GmacBase, 0, PAGSR, 0);
}

EFI_STATUS
EFIAPI
RealtekPhyInit (
  IN EFI_PHYSICAL_ADDRESS  GmacBase,
  IN UINT32                PhyId
  )
{
  switch (PhyId) {
    case 0x001CC916:
      DEBUG ((DEBUG_INFO, "%a: Found Realtek RTL8211F GbE PHY\n", __func__));
      RTL8211FPhyInit (GmacBase);
      if (FixedPcdGetBool (PcdGmac1Rtl8211FRxId) && (GmacBase == 0xFE1C0000)) {
        return ConfigureRxId (GmacBase);
      }

      break;
    case 0x001CC878:
      DEBUG ((DEBUG_INFO, "%a: Found Realtek RTL8211F-VD GbE PHY\n", __func__));
      RTL8211FPhyInit (GmacBase);
      break;
    default:
      return EFI_UNSUPPORTED;
  }

  return EFI_SUCCESS;
}

/** @file
 *
 *  Copyright (c) 2022, Jared McNeill <jmcneill@invisible.ca>
 *
 *  SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 **/

#ifndef SDRAMLIB_H__
#define SDRAMLIB_H__

typedef enum {
  SDRAM_DDR4    = 0,
  SDRAM_DDR2    = 2,
  SDRAM_DDR3    = 3,
  SDRAM_LPDDR2  = 5,
  SDRAM_LPDDR3  = 6,
  SDRAM_LPDDR4  = 7,
  SDRAM_LPDDR4X = 8,
  SDRAM_LPDDR5  = 9,
  SDRAM_DDR5    = 10
} SDRAM_DDRTYPE;

SDRAM_DDRTYPE
SdramGetMemoryType (
  VOID
  );

UINT64
SdramGetMemorySize (
  VOID
  );

#endif /* SDRAMLIB_H__ */

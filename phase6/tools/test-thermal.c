// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#define IN
#define OUT
#define STATIC static
#define EFIAPI
#define VOID void
#define BIT0 1u
#define BIT16 65536u
typedef uint32_t UINT32;
typedef uint64_t UINT64;
typedef int32_t INT32;
typedef size_t UINTN;
typedef bool BOOLEAN;
#define TRUE true
#define FALSE false
typedef int EFI_GUID;
#include <M6Monitor.h>

static UINT32 reg[128], gate, writes;
static UINT32 MmioRead32(UINT32 addr) {
  if (addr == 0xfd7c0830) return gate;
  if (addr == 0xfd7c0a30) return 0;
  if (addr == 0xfd7c03a4) return 0x30b;
  assert(addr >= 0xfec00000 && addr < 0xfec00200);
  return reg[(addr & 511) / 4];
}
static void MmioWrite32(UINT32 addr, UINT32 data) {
  assert(addr == 0xfec00004 || addr == 0xfec0000c || addr == 0xfec00154);
  ++writes;
  UINT32 *v = reg + (addr & 511) / 4;
  *v = addr == 0xfec00154 ? data : (*v & ~(data >> 16)) | (data & (data >> 16));
}
static void wait_sample(UINTN us) {
  assert(us > 2500 && reg[1] == 257 && reg[3] == 127);
}
static struct { void (*Stall)(UINTN); } bs = {wait_sample}, *gBS = &bs;
#include "M6Thermal.h"
int main(void) {
  M6_SENSORS s = {0};
  INT32 t;
  assert(!M6ConvertTemp(0,&t) && !M6ConvertTemp(511,&t));
  assert(M6ConvertTemp(215,&t) && t == -40000);
  assert(M6ConvertTemp(285,&t) && t == 25000);
  assert(M6ConvertTemp(288,&t) && t == 27769);
  assert(M6ConvertTemp(350,&t) && t == 85000);
  assert(M6ConvertTemp(395,&t) && t == 125000);
  for (unsigned i=0; i<7; ++i) reg[11+i] = 285+i;
  reg[1]=257; reg[3]=3;
  M6ReadTemperatures(&s);
  assert(!writes && s.Valid==3);
  reg[1]=256;reg[3]=0;reg[6]=1;
  M6ReadTemperatures(&s);
  assert(!writes && !s.Valid);
  reg[6]=0;gate=2;
  M6ReadTemperatures(&s);
  assert(!writes && !s.Valid);
  gate=0; reg[0x154/4]=65536; reg[13]=0;
  M6ReadTemperatures(&s);
  assert(writes==6 && s.Valid==123 && reg[1]==256 && !reg[3] && reg[0x154/4]==65536);
  puts("PASS TSADC curve, invalid sample, live, armed, gated and idle restoration");
}

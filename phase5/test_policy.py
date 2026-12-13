#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise the actual M6 automatic policy with synthetic inventory boundaries."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/Setup"
impl = (src / "Policy.c").read_text()
header = (src / "Policy.h").read_text()


def function(name):
    start = impl.index("\n" + name + " (")
    return impl[start:impl.index("\n}", start) + 2]


program = r"""
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#define STATIC static
#define CONST const
#define VOID void
#define BIT63 (1ULL << 63)
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define OFFSET_OF offsetof
#define ReadUnaligned32(p) (*(p))
#define CopyMem memcpy
#define MAX_UINTN SIZE_MAX
#define AllocatePool malloc
#define FreePool free
typedef size_t UINTN;
typedef uint64_t UINT64;
typedef uint32_t UINT32;
typedef uint16_t UINT16;
typedef uint8_t UINT8;
typedef struct { UINT64 FilePath; } OPTION;
static UINT64 M6TargetKey(UINT64 key) { return key; }
static size_t freed;
static void EfiBootManagerFreeLoadOption(OPTION *p) { assert(p->FilePath); freed++; }
static void EfiBootManagerFreeLoadOptions(OPTION *p, size_t n) { freed+=n; free(p); }
static OPTION *M6Inventory(void *p, size_t filter, UINT16 *order, size_t len,
                           size_t *n, size_t *ends) {
  assert(filter == 4);
  // Disk A, B then USB C then network D. 'len' selects omitted groups.
  OPTION *items = malloc(4*sizeof(*items));
  *n = 0;
  for (size_t i=0; i<4; i++) {
    if (len & (1u << i)) items[(*n)++].FilePath = BIT63 | ('A'+i);
    if (i) ends[i] = *n;
  }
  if (!*n) { free(items); return NULL; }
  return items;
}
"""
program += header[header.index("enum {"):header.index("} M6_POLICY;")+len("} M6_POLICY;")]
program += "void" + function("M6Decode") + "UINTN" + function("M6Owner")
program += "OPTION *" + function("M6Candidates")
program += r"""
static void check(M6_POLICY *p, unsigned mask, const char *expected) {
  UINTN count;
  freed = 0;
  OPTION *result = M6Candidates(p, 0, NULL, mask, &count);
  assert(count == strlen(expected));
  assert((!count) == (!result));
  for (UINTN i=0;i<count;i++) assert(result[i].FilePath == (BIT63 | expected[i]));
  free(result);
  assert(freed + count == (size_t)__builtin_popcount(mask));
}
int main(void) {
  M6_POLICY p, copy;
  M6Decode(&p, NULL, 0);
  check(&p,15,"ABCD");
  check(&p,12,"CD");
  check(&p,0,"");
  M6_POLICY old = {1, {NetGroup,DiskGroup,0,0}, {{31,7,DiskGroup}}, {0}};
  assert(offsetof(M6_POLICY, Slot) == 520);
  M6Decode(&p,&old,520);
  assert(p.Positions[0].Rank == 7 && p.Version == 2);
  check(&p,15,"DAB");
  p.Slot[2] = BIT63 | 'A';
  check(&p,15,"DBA");
  check(&p,14,"DB");
  p.Slot[0] = BIT63 | 'B';
  M6Decode(&copy,&p,sizeof(p));
  check(&copy,15,"BA");
  copy.Slot[3] = copy.Slot[0];
  M6Decode(&p,&copy,sizeof(copy));
  check(&p,15,"ABCD");
  memset(p.Slot,0,sizeof(p.Slot));
  check(&p,15,"");
  p.Slot[31] = BIT63 | 'B';
  check(&p,15,"B");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp)/"policy"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Werror", "-x", "c", "-", "-o", binary],
                   input=program, text=True, check=True)
    subprocess.run([binary], check=True)
print("PASS automatic priority, reserved pins, missing media, disabled, v1 migration, v2 validation")

#!/usr/bin/env python3
"""Host exercise of M6 GOP handoff against both firmware DTBs (cc + libfdt)."""
# SPDX-License-Identifier: BSD-2-Clause-Patent
from pathlib import Path
import subprocess
import sys
import tempfile

driver = Path(__file__).resolve().parents[1] / "edk2-rockchip/Silicon/Rockchip/RK3588/Drivers/FdtPlatformDxe"
source = r"""
#include <stdio.h>
#include <assert.h>
#include <libfdt.h>
#define IN
#define OUT
#define STATIC static
#define CONST const
#define VOID void
#define CHAR8 char
#define UINT32 uint32_t
#define UINT64 uint64_t
#define UINTN size_t
#define MAX_UINT32 UINT32_MAX
#define MAX_UINT64 UINT64_MAX
#define ARRAY_SIZE(a) (sizeof(a)/sizeof(a[0]))
#define PixelBlueGreenRedReserved8BitPerColor 1
#define AsciiSPrint(p,s,f,v) snprintf(p,s,"/chosen/framebuffer@%llx",(unsigned long long)(v))
typedef struct {UINT32 PixelFormat, HorizontalResolution, VerticalResolution, PixelsPerScanLine;} EFI_GRAPHICS_OUTPUT_MODE_INFORMATION;
typedef struct {EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *Info; UINT64 FrameBufferBase,FrameBufferSize;} EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE;
"""
source += "\n".join(line for line in (driver / "M6Display.c").read_text().splitlines()
                    if not line.startswith("#include"))
source += r"""
static unsigned char tree[1024*1024] __attribute__((aligned(8)));
static void load(char *name) {
  FILE *f = fopen(name,"rb");
  assert(f && fread(tree,1,sizeof(tree),f)>0);
  fclose(f);
  assert(!fdt_open_into(tree,tree,fdt_totalsize(tree)+4096));
}
int main(int argc, char **argv) {
  EFI_GRAPHICS_OUTPUT_MODE_INFORMATION info = {1,1920,1080,2048};
  EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE m = {&info,0xed000000,2048*4*1080};
  assert(argc==3);
  load(argv[2]);
  assert(M6DescribeDisplay(tree,&m)<0);
  load(argv[1]);
  assert(M6DescribeDisplay(tree,NULL)<0);
  m.FrameBufferSize--;
  assert(M6DescribeDisplay(tree,&m)<0);
  m.FrameBufferSize++;
  assert(!M6DescribeDisplay(tree,&m));
  assert(M6DescribeDisplay(tree,&m)<0);
  int n=fdt_path_offset(tree,"/chosen/framebuffer@ed000000"),len;
  assert(n>0);
  assert(fdt32_to_cpu(*(const fdt32_t *)fdt_getprop(tree,n,"stride",NULL))==8192);
  assert(fdt_getprop(tree,n,"power-domains",&len) && len==16);
  assert(fdt_getprop(tree,n,"clocks",&len) && len==80);
  assert(fdt_getprop(tree,n,"reg",&len) && len==16);
  assert(!fdt_check_full(tree,fdt_totalsize(tree)));
  puts("PASS: mainline GOP, pitch, limits, resources, duplicate, vendor");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "display"
    subprocess.run(["cc", "-x", "c", "-", "-lfdt", "-o", exe], input=source, text=True, check=True)
    subprocess.run([exe, *sys.argv[1:]], check=True)

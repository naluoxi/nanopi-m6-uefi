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
#include <string.h>
#include <assert.h>
#include <libfdt.h>
#define IN
#define OUT
#define STATIC static
#define CONST const
#define VOID void
#define BOOLEAN int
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
static unsigned char orig[sizeof(tree)] __attribute__((aligned(8)));
static void load(char *name) {
  FILE *f = fopen(name,"rb");
  assert(f && fread(tree,1,sizeof(tree),f)>0);
  fclose(f);
  assert(!fdt_open_into(tree,tree,fdt_totalsize(tree)+4096));
  memcpy(orig,tree,sizeof(tree));
}
int main(int argc, char **argv) {
  EFI_GRAPHICS_OUTPUT_MODE_INFORMATION info = {1,1920,1080,2048};
  EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE m = {&info,0xed000000,2048*4*1080};
  assert(argc==3);
  load(argv[2]);
  assert(M6DescribeDisplay(orig,tree,&m,0)<0);
  load(argv[1]);
  assert(M6DescribeDisplay(orig,tree,NULL,0)<0);
  m.FrameBufferSize--;
  assert(M6DescribeDisplay(orig,tree,&m,0)<0);
  m.FrameBufferSize++;
  int vop=fdt_path_offset(tree,"/vop@fdd90000");
  assert(vop>0 && fdt_getprop(orig,vop,"iommus",NULL));
  assert(!M6DescribeDisplay(orig,tree,&m,0));
  int dev=-1;
  while ((dev=fdt_next_node(orig,dev,NULL))>=0) {
    int size,after;
    const void *iom=fdt_getprop(orig,dev,"iommus",&size);
    if (!iom) continue;
    char path[512];
    assert(!fdt_get_path(orig,dev,path,sizeof(path)));
    int dst=fdt_path_offset(tree,path);
    assert(dst>=0);
    const void *prop=fdt_getprop(tree,dst,"iommus",&after);
    assert(prop && size==after && !memcmp(iom,prop,size));
  }
  assert(M6DescribeDisplay(orig,tree,&m,0)<0);
  int n=fdt_path_offset(tree,"/chosen/framebuffer@ed000000"),len;
  assert(n>0);
  assert(fdt32_to_cpu(*(const fdt32_t *)fdt_getprop(tree,n,"stride",NULL))==8192);
  const fdt32_t *pd=fdt_getprop(tree,n,"power-domains",&len);
  assert(pd && len==8 && fdt32_to_cpu(pd[1])==26);
  int pm=fdt_node_offset_by_phandle(tree,fdt32_to_cpu(pd[0]));
  int vo=fdt_subnode_offset(orig,pm,"power-domain@26");
  int vp=fdt_subnode_offset(tree,pm,"power-domain@24");
  int nested=fdt_subnode_offset(tree,vp,"power-domain@26");
  assert(vo>0 && nested>0 && fdt_subnode_offset(tree,pm,"power-domain@26")<0);
  assert(fdt_subnode_offset(tree,vp,"power-domain@25")>0);
  int off;
  fdt_for_each_property_offset(off,orig,vo) {
    const char *key;
    int size;
    const void *a=fdt_getprop_by_offset(orig,off,&key,&size);
    const void *b=fdt_getprop(tree,nested,key,&len);
    assert(a && b && size==len && !memcmp(a,b,len));
  }
  assert(fdt_getprop(tree,n,"clocks",&len) && len==80);
  assert(fdt_getprop(tree,n,"reg",&len) && len==16);
  assert(!fdt_check_full(tree,fdt_totalsize(tree)));
  int master=fdt_path_offset(tree,"/display-subsystem");
  const char *status=fdt_getprop(tree,master,"status",NULL);
  assert(master>0 && (!status || !strcmp(status,"okay")));
  int producer=fdt_path_offset(tree,"/vop@fdd90000");
  status=fdt_getprop(tree,producer,"status",NULL);
  assert(producer>0 && (!status || !strcmp(status,"okay")));
  memcpy(tree,orig,sizeof(tree));
  assert(!M6DescribeDisplay(orig,tree,&m,1));
  producer=fdt_path_offset(tree,"/vop@fdd90000");
  assert(!strcmp(fdt_getprop(tree,producer,"status",NULL),"disabled"));
  assert(fdt_getprop(tree,producer,"iommus",NULL));
  master=fdt_path_offset(tree,"/display-subsystem");
  assert(master>0 && !strcmp(fdt_getprop(tree,master,"status",NULL),"disabled"));
  assert(fdt_path_offset(tree,"/chosen/framebuffer@ed000000")>0);
  assert(!fdt_check_full(tree,fdt_totalsize(tree)));
  puts("PASS: mainline GOP, pitch, limits, resources, duplicate, vendor");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "display"
    subprocess.run(["cc", "-x", "c", "-", "-lfdt", "-o", exe], input=source, text=True, check=True)
    subprocess.run([exe, *sys.argv[1:]], check=True)

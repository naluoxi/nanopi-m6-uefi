/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>

#define IN
#define OUT
#define OPTIONAL
#define STATIC static
#define CONST const
#define VOID void
#define EFI_ERROR(status) ((status) != 0)
#define EFI_SUCCESS 0
#define EFI_NOT_FOUND 1
#define EFI_CRC_ERROR 2
#define EFI_INCOMPATIBLE_VERSION 3
#define EFI_COMPROMISED_DATA 4
#define EFI_OUT_OF_RESOURCES 5
#define EFI_INVALID_PARAMETER 6
#define EFI_WRITE_PROTECTED 7
#define EFI_VOLUME_FULL 8
#define EFI_BAD_BUFFER_SIZE 9
#define EFI_UNSUPPORTED 10
#define EFI_DEVICE_ERROR 11
#define M6_LOGO_MAX_FILE (960 * 1024U)
#define M6_LOGO_SLOT_BYTES (1024 * 1024U)
#define MAX_UINT64 UINT64_MAX
#define AllocatePool malloc
#define AllocateZeroPool(size) calloc(1, size)
#define FreePool free
#define CompareMem memcmp
#define CopyMem memcpy

typedef uint8_t UINT8;
typedef uint16_t UINT16;
typedef uint32_t UINT32;
typedef uint64_t UINT64;
typedef size_t UINTN;
typedef int EFI_STATUS;
typedef struct {
  EFI_STATUS (*ReadDisk)(void *, UINT32, UINT64, UINTN, void *);
  EFI_STATUS (*WriteDisk)(void *, UINT32, UINT64, UINTN, void *);
} EFI_DISK_IO_PROTOCOL;
typedef struct { int ReadOnly; } MEDIA;
typedef struct {
  MEDIA *Media;
  EFI_STATUS (*FlushBlocks)(void *);
} EFI_BLOCK_IO_PROTOCOL;

static UINT16 ReadUnaligned16(const void *source)
{
  UINT16 word;
  memcpy(&word, source, sizeof(word));
  return word;
}

static UINT32 ReadUnaligned32(const void *source)
{
  UINT32 word;
  memcpy(&word, source, sizeof(word));
  return word;
}

/* TYPES */
static UINT8 storage[M6_LOGO_SLOT_BYTES * 2];
static size_t writes, break_at, flushes, flush_at;
static MEDIA media;

static EFI_STATUS disk_read(void *self, UINT32 media_id, UINT64 offset, UINTN size, void *bytes)
{
  assert(offset + size <= sizeof(storage));
  memcpy(bytes, storage + offset, size);
  return 0;
}

static EFI_STATUS disk_write(void *self, UINT32 media_id, UINT64 offset, UINTN size, void *bytes)
{
  assert(offset + size <= sizeof(storage));
  if (++writes == break_at) {
    memcpy(storage + offset, bytes, size / 32);
    return EFI_DEVICE_ERROR;
  }
  memcpy(storage + offset, bytes, size);
  return 0;
}

static EFI_STATUS flush(void *self)
{
  return ++flushes == flush_at ? EFI_DEVICE_ERROR : 0;
}

static EFI_STATUS crc(void *buffer, UINTN size, UINT32 *result)
{
  *result = crc32(0, buffer, (unsigned)size);
  return 0;
}

static struct { EFI_STATUS (*CalculateCrc32)(void *, UINTN, UINT32 *); } bs = {crc}, *gBS = &bs;
static EFI_DISK_IO_PROTOCOL disk = {disk_read, disk_write};
static EFI_BLOCK_IO_PROTOCOL block = {&media, flush};

static EFI_STATUS OpenStore(RESOURCE_STORE *store)
{
  *store=(RESOURCE_STORE){&disk,&block,0,512};
  return 0;
}

static EFI_STATUS Header(RESOURCE_STORE *store, UINTN slot, RESOURCE_HEADER *item);
static EFI_STATUS Latest(RESOURCE_STORE *store, RESOURCE_HEADER *item, UINTN *slot);
static EFI_STATUS ReadPayload(RESOURCE_STORE *store, const RESOURCE_HEADER *item, UINTN slot, void **data);
static EFI_STATUS WriteAndFlush(RESOURCE_STORE *store, UINT64 offset, UINTN size, const void *data);

/* IMPLEMENTATION */

static void bitmap(UINT8 *bmp, UINT8 color)
{
  memset(bmp, 0, 58);
  bmp[0]='B'; bmp[1]='M'; bmp[2]=58; bmp[10]=54; bmp[14]=40;
  bmp[18]=1; bmp[22]=1; bmp[26]=1; bmp[28]=24; bmp[54]=color;
}

static void active(UINT8 color)
{
  void *buffer;
  UINTN size;
  assert(M6ReadLogo(&buffer, &size) == EFI_SUCCESS && size == 58);
  assert(((UINT8 *)buffer)[54] == color);
  free(buffer);
}

int main(void)
{
  UINT8 first[58], second[58];
  UINTN width,height;
  bitmap(first, 1);
  bitmap(second, 2);
  assert(M6InspectBmp(first, 57, &width, &height) == EFI_COMPROMISED_DATA);
  second[24] = 0xff;
  assert(M6InspectBmp(second, 58, &width, &height) == EFI_BAD_BUFFER_SIZE);
  bitmap(second, 2);
  assert(M6WriteLogo(first, 58) == EFI_SUCCESS);
  active(1);
  for (size_t step = 1; step <= 3; step++) {
    writes = 0;
    break_at = step;
    assert(M6WriteLogo(second, 58) == EFI_DEVICE_ERROR);
    active(1);
  }
  break_at = 0;
  flushes = 0;
  flush_at = 2;
  assert(M6WriteLogo(second, 58) == EFI_DEVICE_ERROR);
  active(1);
  flush_at = 0;
  media.ReadOnly = 1;
  assert(M6WriteLogo(second, 58) == EFI_WRITE_PROTECTED);
  media.ReadOnly = 0;
  assert(M6WriteLogo(second, 58) == EFI_SUCCESS);
  active(2);
  storage[M6_LOGO_SLOT_BYTES + 512 + 54] ^= 0x70;
  void *buffer;
  UINTN size;
  assert(M6ReadLogo(&buffer, &size) == EFI_CRC_ERROR);
  assert(M6WriteLogo(NULL, 0) == EFI_SUCCESS);
  assert(M6ReadLogo(&buffer, &size) == EFI_NOT_FOUND);
  puts("PASS: BMP validation, writable-media guard, torn headers, write/flush failures, CRC and deletion.");
}

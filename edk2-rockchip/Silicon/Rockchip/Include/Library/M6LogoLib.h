/** @file
  NanoPi M6 boot logo image and separate GPT resource store.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef M6_LOGO_LIB_H_
#define M6_LOGO_LIB_H_

#include <Uefi.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/HiiImage.h>

#define M6_LOGO_VARIABLE L"M6LogoMode"
#define M6_LOGO_DEFAULT  0
#define M6_LOGO_CUSTOM   1
#define M6_LOGO_OFF      2
#define M6_LOGO_MAX_FILE (960 * 1024U)
#define M6_LOGO_SLOT_BYTES (1024 * 1024U)

extern EFI_GUID gM6ResourcePartitionGuid;
extern EFI_GUID gM6DefaultLogoProtocolGuid;

UINT32 M6LogoMode (VOID);
EFI_STATUS M6LogoStoreStatus (VOID);
EFI_STATUS M6ReadLogo (OUT VOID **Data, OUT UINTN *Size);
EFI_STATUS M6WriteLogo (IN CONST VOID *Data OPTIONAL, IN UINTN Size);
EFI_STATUS M6InspectBmp (IN CONST VOID *Data, IN UINTN Size, OUT UINTN *Width, OUT UINTN *Height);
EFI_STATUS M6DecodeLogo (IN VOID *Data, IN UINTN Size, OUT EFI_IMAGE_INPUT *Image);
EFI_STATUS M6FitLogo (IN EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop, IN OUT EFI_IMAGE_INPUT *Image);
EFI_GRAPHICS_OUTPUT_PROTOCOL *M6ConsoleGop (VOID);
EFI_STATUS M6ShowBootLogo (VOID);
VOID M6DismissBootLogo (VOID);

#endif

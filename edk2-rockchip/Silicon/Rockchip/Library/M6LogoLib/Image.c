/** @file
  Bounded BMP validation, GOP scaling and standard boot logo integration.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Library/M6LogoLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/BootLogoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/BmpSupportLib.h>
#include <Protocol/BootLogo2.h>

EFI_STATUS
M6InspectBmp (
  IN CONST VOID *Data,
  IN UINTN Size,
  OUT UINTN *Width,
  OUT UINTN *Height
  )
{
  CONST UINT8 *Bmp = Data;
  UINT32 W;
  UINT32 H;
  UINTN Stride;

  if (Bmp == NULL || Size < 54 || Size > M6_LOGO_MAX_FILE) {
    return EFI_BAD_BUFFER_SIZE;
  }
  if (Bmp[0] != 'B' || Bmp[1] != 'M' || ReadUnaligned32 ((CONST UINT32 *)(Bmp + 14)) != 40 ||
      ReadUnaligned32 ((CONST UINT32 *)(Bmp + 10)) != 54 ||
      ReadUnaligned16 ((CONST UINT16 *)(Bmp + 26)) != 1 ||
      ReadUnaligned16 ((CONST UINT16 *)(Bmp + 28)) != 24 ||
      ReadUnaligned32 ((CONST UINT32 *)(Bmp + 30)) != 0) {
    return EFI_UNSUPPORTED;
  }

  W = ReadUnaligned32 ((CONST UINT32 *)(Bmp + 18));
  H = ReadUnaligned32 ((CONST UINT32 *)(Bmp + 22));
  if (W == 0 || H == 0 || W > 2048 || H > 2048) {
    return EFI_BAD_BUFFER_SIZE;
  }
  Stride = ((UINTN)W * 3 + 3) & ~(UINTN)3;
  // Bounds above make these operations safe on both 32 and 64 bit firmware.
  if (Stride * H + 54 != Size || ReadUnaligned32 ((CONST UINT32 *)(Bmp + 2)) != Size) {
    return EFI_COMPROMISED_DATA;
  }
  *Width = W;
  *Height = H;
  return EFI_SUCCESS;
}

EFI_STATUS
M6DecodeLogo (
  IN VOID *Data,
  IN UINTN Size,
  OUT EFI_IMAGE_INPUT *Image
  )
{
  UINTN Width;
  UINTN Height;
  UINTN BltBytes = 0;
  EFI_STATUS Status = M6InspectBmp (Data, Size, &Width, &Height);

  ZeroMem (Image, sizeof (*Image));
  if (!EFI_ERROR (Status)) {
    Status = TranslateBmpToGopBlt (Data, Size, &Image->Bitmap, &BltBytes, &Height, &Width);
  }
  if (!EFI_ERROR (Status)) {
    Image->Width = (UINT16)Width;
    Image->Height = (UINT16)Height;
  }
  return Status;
}

EFI_GRAPHICS_OUTPUT_PROTOCOL *
M6ConsoleGop (VOID)
{
  EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop;
  if (gST->ConsoleOutHandle == NULL ||
      EFI_ERROR (gBS->HandleProtocol (gST->ConsoleOutHandle, &gEfiGraphicsOutputProtocolGuid, (VOID **)&Gop)) ||
      Gop->Mode == NULL || Gop->Mode->Info == NULL) {
    return NULL;
  }
  return Gop;
}

EFI_STATUS
M6FitLogo (
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop,
  IN OUT EFI_IMAGE_INPUT *Image
  )
{
  UINTN W = Image->Width;
  UINTN H = Image->Height;
  UINTN MaxW = Gop->Mode->Info->HorizontalResolution;
  UINTN MaxH = Gop->Mode->Info->VerticalResolution;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Scaled;

  if (W == 0 || H == 0 || MaxW == 0 || MaxH == 0 || Image->Bitmap == NULL) {
    return EFI_UNSUPPORTED;
  }
  if (W <= MaxW && H <= MaxH) {
    return EFI_SUCCESS;
  }

  if ((UINT64)W * MaxH > (UINT64)H * MaxW) {
    W = MaxW;
    H = MAX (1, (UINTN)Image->Height * W / Image->Width);
  } else {
    H = MaxH;
    W = MAX (1, (UINTN)Image->Width * H / Image->Height);
  }
  if (W > MAX_UINTN / H / sizeof (*Scaled)) {
    return EFI_BAD_BUFFER_SIZE;
  }
  Scaled = AllocatePool (W * H * sizeof (*Scaled));
  if (Scaled == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }
  for (UINTN Y = 0; Y < H; Y++) {
    for (UINTN X = 0; X < W; X++) {
      Scaled[Y * W + X] = Image->Bitmap[(Y * Image->Height / H) * Image->Width + X * Image->Width / W];
    }
  }
  FreePool (Image->Bitmap);
  Image->Bitmap = Scaled;
  Image->Width = (UINT16)W;
  Image->Height = (UINT16)H;
  return EFI_SUCCESS;
}

EFI_STATUS
M6ShowBootLogo (VOID)
{
  EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop = M6ConsoleGop ();
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL Black = { 0 };

  if (Gop == NULL || M6LogoMode () == M6_LOGO_OFF) {
    return EFI_UNSUPPORTED;
  }

  Gop->Blt (Gop, &Black, EfiBltVideoFill, 0, 0, 0, 0,
            Gop->Mode->Info->HorizontalResolution, Gop->Mode->Info->VerticalResolution, 0);
  return BootLogoEnableLogo ();
}

VOID
M6DismissBootLogo (VOID)
{
  EDKII_BOOT_LOGO2_PROTOCOL *BootLogo;

  if (!EFI_ERROR (gBS->LocateProtocol (&gEdkiiBootLogo2ProtocolGuid, NULL, (VOID **)&BootLogo))) {
    BootLogo->SetBootLogo (BootLogo, NULL, 0, 0, 0, 0);
  }

  BootLogoDisableLogo ();
}

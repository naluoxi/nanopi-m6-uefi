/** @file
  Text-based boot logo manager with optional GOP preview.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Setup.h"
#include <Guid/FileInfo.h>
#include <Protocol/PlatformLogo.h>
#include <Protocol/SimpleFileSystem.h>

typedef struct {
  VOID *Data;
  UINTN Size;
  UINTN Width;
  UINTN Height;
} LOGO_SELECTION;

STATIC CONST CHAR16 *CONST mModes[] = { L"Built-in", L"Custom", L"Disabled" };

STATIC
CONST CHAR16 *
ModeName (
  IN UINT32 Mode
  )
{
  return Mode < ARRAY_SIZE (mModes) ? mModes[Mode] : mModes[0];
}

STATIC
VOID
SetMode (
  IN OUT SETUP *Setup,
  IN UINT32 Mode
  )
{
  EFI_STATUS Status = PendingSet (&Setup->Settings[SettingLogo], sizeof (Mode), &Mode);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Cannot stage logo mode", Status);
  }
}

STATIC
BOOLEAN
PickBmp (
  IN OUT SETUP *Setup,
  IN EFI_HANDLE Handle,
  IN EFI_FILE_PROTOCOL *Root,
  IN CHAR16 *Path,
  IN VOID *Context
  )
{
  EFI_FILE_PROTOCOL *File;
  EFI_FILE_INFO *Info;
  LOGO_SELECTION *Selection = Context;
  LOGO_SELECTION Image = { 0 };
  UINTN InfoSize = 0;
  EFI_STATUS Status;

  Status = Root->Open (Root, &File, Path, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Cannot open BMP", Status);
    return FALSE;
  }
  Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, NULL);
  if (Status != EFI_BUFFER_TOO_SMALL || InfoSize < SIZE_OF_EFI_FILE_INFO || InfoSize > 4096) {
    File->Close (File);
    StatusMessage (&Setup->Console, L"Cannot read BMP metadata", EFI_VOLUME_CORRUPTED);
    return FALSE;
  }
  Info = AllocatePool (InfoSize);
  if (Info == NULL) {
    File->Close (File);
    StatusMessage (&Setup->Console, L"Cannot allocate BMP metadata", EFI_OUT_OF_RESOURCES);
    return FALSE;
  }
  Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, Info);
  if (!EFI_ERROR (Status)) {
    if (Info->FileSize < 54 || Info->FileSize > M6_LOGO_MAX_FILE || (Info->Attribute & EFI_FILE_DIRECTORY) != 0) {
      Status = EFI_BAD_BUFFER_SIZE;
    } else {
      Image.Size = (UINTN)Info->FileSize;
      Image.Data = AllocatePool (Image.Size);
      if (Image.Data == NULL) {
        Status = EFI_OUT_OF_RESOURCES;
      } else {
        Status = File->Read (File, &Image.Size, Image.Data);
        if (!EFI_ERROR (Status) && Image.Size != Info->FileSize) {
          Status = EFI_END_OF_FILE;
        }
      }
    }
  }
  FreePool (Info);
  File->Close (File);

  if (!EFI_ERROR (Status)) {
    Status = M6InspectBmp (Image.Data, Image.Size, &Image.Width, &Image.Height);
  }
  if (EFI_ERROR (Status)) {
    if (Image.Data != NULL) {
      FreePool (Image.Data);
    }
    StatusMessage (&Setup->Console, L"BMP rejected", Status);
    return FALSE;
  }
  if (Selection->Data != NULL) {
    FreePool (Selection->Data);
  }
  *Selection = Image;
  return TRUE;
}

STATIC
EFI_STATUS
DefaultImage (
  OUT EFI_IMAGE_INPUT *Image
  )
{
  EDKII_PLATFORM_LOGO_PROTOCOL *Logo;
  UINT32 Instance = 0;
  EDKII_PLATFORM_LOGO_DISPLAY_ATTRIBUTE Attribute;
  INTN X;
  INTN Y;
  EFI_STATUS Status;

  Status = gBS->LocateProtocol (&gM6DefaultLogoProtocolGuid, NULL, (VOID **)&Logo);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  return Logo->GetImage (Logo, &Instance, Image, &Attribute, &X, &Y);
}

STATIC
VOID
Preview (
  IN OUT SETUP *Setup,
  IN VOID *Data OPTIONAL,
  IN UINTN Size
  )
{
  EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop = M6ConsoleGop ();
  EFI_IMAGE_INPUT Image;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL Black = { 0 };
  EFI_STATUS Status;
  UINTN ScreenWidth;
  UINTN ScreenHeight;

  if (Gop == NULL) {
    Message (&Setup->Console, L"Preview unavailable", L"No GOP on the active console. Metadata and import remain available.");
    return;
  }
  Status = Data == NULL ? DefaultImage (&Image) : M6DecodeLogo (Data, Size, &Image);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Cannot load preview", Status);
    return;
  }

  ScreenWidth = Gop->Mode->Info->HorizontalResolution;
  ScreenHeight = Gop->Mode->Info->VerticalResolution;
  Status = M6FitLogo (Gop, &Image);
  if (!EFI_ERROR (Status)) {
    gST->ConOut->SetAttribute (gST->ConOut, EFI_TEXT_ATTR (EFI_LIGHTGRAY, EFI_BLACK));
    gST->ConOut->ClearScreen (gST->ConOut);
    Status = Gop->Blt (Gop, &Black, EfiBltVideoFill, 0, 0, 0, 0, ScreenWidth, ScreenHeight, 0);
    if (!EFI_ERROR (Status)) {
      Status = Gop->Blt (Gop, Image.Bitmap, EfiBltBufferToVideo, 0, 0,
                         (ScreenWidth - Image.Width) / 2, (ScreenHeight - Image.Height) / 2,
                         Image.Width, Image.Height, Image.Width * sizeof (*Image.Bitmap));
    }
  }
  FreePool (Image.Bitmap);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Cannot display preview", Status);
  } else {
    Print (L"Logo preview - press any key to return\n");
    ReadKey (&Setup->Console);
    gST->ConOut->ClearScreen (gST->ConOut);
  }
  Invalidate (&Setup->Console);
}

VOID
LogoManager (
  IN OUT SETUP *Setup
  )
{
  LOGO_SELECTION Staged = { 0 };
  EFI_STATUS Status;
  EFI_STATUS Stored;
  UINTN Cursor = 0;
  UINTN Choice;
  VOID *Data;
  UINTN Size;
  UINTN Width;
  UINTN Height;
  UINT32 Saved;
  CHAR16 State[160];
  CHAR16 StoredText[82];
  CHAR16 SelectedText[82];
  EFI_IMAGE_INPUT Default;

  do {
    CONST CHAR16 *Items[] = { StoredText, SelectedText, L"Choose boot logo mode", L"Browse for BMP",
                             L"Preview current logo", L"Preview selected BMP", L"Import selected BMP",
                             L"Use built-in default", L"Delete custom logo", L"Preview built-in logo" };

    Saved = M6LogoMode ();
    Stored = M6ReadLogo (&Data, &Size);
    if (!EFI_ERROR (Stored)) {
      Stored = M6InspectBmp (Data, Size, &Width, &Height);
    }
    if (!EFI_ERROR (Stored)) {
      UnicodeSPrint (StoredText, sizeof (StoredText), L"Stored BMP: %u x %u, %u bytes", Width, Height, Size);
    } else if (Stored == EFI_NOT_FOUND && !EFI_ERROR (M6LogoStoreStatus ())) {
      StrCpyS (StoredText, ARRAY_SIZE (StoredText), L"Stored BMP: none");
    } else {
      UnicodeSPrint (StoredText, sizeof (StoredText), L"Custom storage/image: %r", Stored);
    }
    if (Staged.Data != NULL) {
      UnicodeSPrint (SelectedText, sizeof (SelectedText), L"Selected BMP: %u x %u, %u bytes",
                     Staged.Width, Staged.Height, Staged.Size);
    } else {
      StrCpyS (SelectedText, ARRAY_SIZE (SelectedText), L"Selected BMP: none");
    }
    UnicodeSPrint (State, sizeof (State), L"Saved: %s  Pending: %s%s",
                   ModeName (Saved), ModeName (SettingNumber (Setup, SettingLogo)),
                   Saved == M6_LOGO_CUSTOM && EFI_ERROR (Stored) ? L"  (built-in fallback)" : L"");
    Choice = PickListAt (&Setup->Console, L"Logo Manager", State, Items, ARRAY_SIZE (Items), &Cursor);
    switch (Choice) {
      case 0:
        if ((Saved == M6_LOGO_DEFAULT || EFI_ERROR (Stored)) && !EFI_ERROR (DefaultImage (&Default))) {
          UnicodeSPrint (State, sizeof (State), L"Built-in HII logo: %u x %u; no separate file.",
                         Default.Width, Default.Height);
          FreePool (Default.Bitmap);
        } else {
          StrCpyS (State, ARRAY_SIZE (State), StoredText);
        }
        Message (&Setup->Console, L"Logo metadata", State);
        break;
      case 2:
        Choice = Choose (&Setup->Console, L"Boot logo mode", NULL, mModes, ARRAY_SIZE (mModes), SettingNumber (Setup, SettingLogo));
        if (Choice != MAX_UINTN) {
          SetMode (Setup, (UINT32)Choice);
        }
        Choice = 2;
        break;
      case 3:
        BrowseFiles (Setup, L".bmp", L"BMP File Browser", FALSE, PickBmp, &Staged);
        break;
      case 4:
        if (Saved == M6_LOGO_OFF) {
          Message (&Setup->Console, L"Boot logo disabled", L"Enable a logo mode and save it to use it at boot.");
        } else {
          Preview (Setup, Saved == M6_LOGO_CUSTOM && !EFI_ERROR (Stored) ? Data : NULL, Size);
        }
        break;
      case 5:
        if (Staged.Data == NULL) {
          Message (&Setup->Console, L"Select a BMP first", L"Browse for a 24-bit uncompressed BMP.");
        } else {
          Preview (Setup, Staged.Data, Staged.Size);
        }
        break;
      case 6:
        if (Staged.Data == NULL) {
          Message (&Setup->Console, L"Select a BMP first", L"Browse for the image to import.");
        } else if (Confirm (&Setup->Console, L"Import boot logo",
                            L"Commit the selected BMP to the resource partition now? Save Setup to apply a new logo mode.")) {
          Status = M6WriteLogo (Staged.Data, Staged.Size);
          if (!EFI_ERROR (Status)) {
            SetMode (Setup, M6_LOGO_CUSTOM);
            FreePool (Staged.Data);
            ZeroMem (&Staged, sizeof (Staged));
          }
          StatusMessage (&Setup->Console, L"Logo import result", Status);
        }
        break;
      case 7:
        SetMode (Setup, M6_LOGO_DEFAULT);
        break;
      case 8:
        if (Confirm (&Setup->Console, L"Delete custom logo",
                     L"Commit deletion of the stored image now? The built-in logo remains available.")) {
          Status = M6WriteLogo (NULL, 0);
          StatusMessage (&Setup->Console, L"Logo deletion result", Status);
        }
        break;
      case 9:
        Preview (Setup, NULL, 0);
        break;
    }
    if (Data != NULL) {
      FreePool (Data);
    }
  } while (Choice != MAX_UINTN);

  if (Staged.Data != NULL) {
    FreePool (Staged.Data);
  }
}

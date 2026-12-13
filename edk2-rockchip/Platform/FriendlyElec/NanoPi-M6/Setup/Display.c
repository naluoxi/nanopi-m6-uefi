/** @file
  Compose Setup off screen. A key transition needs at most one GOP transfer.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Setup.h"
#include <Guid/ConsoleOutDevice.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/HiiFont.h>

typedef EFI_GRAPHICS_OUTPUT_BLT_PIXEL PIXEL;

typedef struct {
  EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop;
  PIXEL                        *Pixels;
  UINTN                        Width;
  UINTN                        Height;
  UINTN                        Dx;
  UINTN                        Dy;
  UINTN                        X;
  UINTN                        Y;
  UINT8                        Glyph[95][19];
} DISPLAY;

// GOP BLT colors are BGR, independent of the hardware pixel format.
STATIC CONST PIXEL mPalette[16] = {
  {0,0,0,0}, {145,0,0,0}, {0,128,0,0}, {144,128,0,0},
  {0,0,160,0}, {128,0,128,0}, {0,96,144,0}, {192,192,192,0},
  {80,80,80,0}, {255,96,96,0}, {96,240,96,0}, {255,255,96,0},
  {80,80,255,0}, {255,96,255,0}, {64,255,255,0}, {255,255,255,0}
};

STATIC BOOLEAN
LoadFont (DISPLAY *D)
{
  EFI_HII_FONT_PROTOCOL *Font;
  EFI_IMAGE_OUTPUT      *Image;
  PIXEL                 Background = {0};
  UINTN                 Ch;
  UINTN                 X;
  UINTN                 Y;

  if (EFI_ERROR (gBS->LocateProtocol (&gEfiHiiFontProtocolGuid, NULL, (VOID **)&Font))) {
    return FALSE;
  }
  for (Ch = 32; Ch < 127; Ch++) {
    Image = NULL;
    if (EFI_ERROR (Font->GetGlyph (Font, (CHAR16)Ch, NULL, &Image, NULL)) || Image == NULL) {
      return FALSE;
    }
    if (Image->Image.Bitmap == NULL || Image->Width != 8 || Image->Height != 19) {
      if (Image->Image.Bitmap != NULL) {
        FreePool (Image->Image.Bitmap);
      }
      FreePool (Image);
      return FALSE;
    }
    if (Ch == 32) {
      Background = Image->Image.Bitmap[0];
    }
    for (Y = 0; Y < 19; Y++) {
      for (X = 0; X < 8; X++) {
        if (CompareMem (&Image->Image.Bitmap[Y * 8 + X], &Background, 3) != 0) {
          D->Glyph[Ch - 32][Y] |= (UINT8)(1U << X);
        }
      }
    }
    FreePool (Image->Image.Bitmap);
    FreePool (Image);
  }
  return TRUE;
}

VOID
Invalidate (SETUP_CONSOLE *Console)
{
  SetMem (Console->Previous, Console->Rows * Console->Columns * sizeof (UINT32), 0xff);
}

STATIC EFI_STATUS
Grid (SETUP_CONSOLE *Console, UINTN Columns, UINTN Rows)
{
  CHAR16 *Line;
  UINT32 *Frame;

  if (Columns < 50 || Rows < 15 || Columns > 512 || Rows > 256) {
    return EFI_UNSUPPORTED;
  }
  Frame = AllocateZeroPool (2 * Columns * Rows * sizeof (UINT32));
  if (Frame == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }
  Line = AllocatePool ((Columns + 1) * sizeof (CHAR16));
  if (Line == NULL) {
    FreePool (Frame);
    return EFI_OUT_OF_RESOURCES;
  }
  if (Console->Frame != NULL) {
    FreePool (Console->Frame);
    FreePool (Console->Line);
  }
  Console->Frame = Frame;
  Console->Previous = Frame + Columns * Rows;
  Console->Columns = Columns;
  Console->Rows = Rows;
  Console->Line = Line;
  Invalidate (Console);
  return EFI_SUCCESS;
}

VOID
Zoom (SETUP_CONSOLE *Console)
{
  DISPLAY *D = Console->Display;
  UINTN   Scale;
  UINTN   Dx;
  UINTN   Dy;

  // Half steps on smaller panels. Prefer exact integer glyphs at 1080p.
  Scale = MIN (D->Width / 320, (D->Height * 2) / (25 * 19));
  Scale = MIN (Scale, 8);
  if (D->Dx == Scale * 4 && Scale > 2) {
    Scale = MAX (2, Scale - 1);
  }
  Dx = MAX (2, Scale) * 4;
  Dy = MAX (2, Scale) * 19 / 2;
  if (!EFI_ERROR (Grid (Console, MIN (240, D->Width / Dx), MIN (100, D->Height / Dy)))) {
    D->Dx = Dx;
    D->Dy = Dy;
    D->X = (D->Width - (Console->Columns - 1) * Dx) / 2;
    D->Y = (D->Height - Console->Rows * Dy) / 2;
    SetMem32 (D->Pixels, D->Width * D->Height * sizeof (PIXEL), 0x91);
  }
}

EFI_STATUS
InitDisplay (SETUP_CONSOLE *Console)
{
  DISPLAY *D = AllocateZeroPool (sizeof (*D));

  if (D != NULL) {
    if (!EFI_ERROR (gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&D->Gop)) &&
        D->Gop->Mode != NULL && D->Gop->Mode->Info != NULL) {
      D->Width = D->Gop->Mode->Info->HorizontalResolution;
      D->Height = D->Gop->Mode->Info->VerticalResolution;
      if (D->Width >= 640 && D->Height >= 480 && D->Width <= 4096 && D->Height <= 2160 && LoadFont (D)) {
        D->Pixels = AllocatePool (D->Width * D->Height * sizeof (PIXEL));
        if (D->Pixels != NULL) {
          Console->Display = D;
          Zoom (Console);
          if (Console->Frame != NULL) {
            return EFI_SUCCESS;
          }
          FreePool (D->Pixels);
          Console->Display = NULL;
        }
      }
    }
    FreePool (D);
  }
  return Grid (Console, Console->Columns, Console->Rows);
}

VOID
CloseDisplay (SETUP_CONSOLE *Console)
{
  DISPLAY *D = Console->Display;
  if (D != NULL) {
    FreePool (D->Pixels);
    FreePool (D);
  }
  FreePool (Console->Frame);
  FreePool (Console->Line);
}

STATIC VOID
Paint (DISPLAY *D, UINTN X, UINTN Y, UINT32 Cell)
{
  UINTN U;
  UINTN V;
  UINTN Ch = Cell & 0xffff;
  UINTN Attr = Cell >> 16;
  UINTN MidX = D->Dx / 2;
  UINTN MidY = D->Dy / 2;
  UINTN Gap = MAX (1, D->Dx / 8);
  PIXEL *Line;
  BOOLEAN Ink;

  for (V = 0; V < D->Dy; V++) {
    Line = D->Pixels + (Y + V) * D->Width + X;
    for (U = 0; U < D->Dx; U++) {
      if (Ch >= 32 && Ch <= 126) {
        Ink = (D->Glyph[Ch - 32][V * 19 / D->Dy] & (1U << (U * 8 / D->Dx))) != 0;
      } else {
        // Internal line cells. Bits indicate left, right, up and down.
        Ink = ((V == MidY - Gap || V == MidY + Gap) &&
               ((U <= MidX + Gap && (Ch & 1)) || (U >= MidX - Gap && (Ch & 2)))) ||
              ((U == MidX - Gap || U == MidX + Gap) &&
               ((V <= MidY + Gap && (Ch & 4)) || (V >= MidY - Gap && (Ch & 8))));
      }
      if ((Cell & BIT31) && V > MidY + Gap) {
      Line[U] = mPalette[0];
        continue;
      }
      Line[U] = mPalette[Ink ? Attr & 15 : (Attr >> 4) & 7];
    }
  }
}

// Redraw complete changed rows on terminals so ANSI cursor escapes never
// split a label. Do not route the mirror through the GOP console splitter.
STATIC VOID
TextFrame (SETUP_CONSOLE *C, EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *Out)
{
  UINTN W;
  UINTN H;
  UINTN Row;
  UINTN X;
  UINTN Start;
  UINTN Offset;
  UINT32 Attr;
  CHAR16 Ch;

  if (EFI_ERROR (Out->QueryMode (Out, Out->Mode->Mode, &W, &H)) || W < 2) {
    return;
  }
  W = MIN (W, C->Columns) - 1;
  for (Row = 0; Row < MIN (H, C->Rows); Row++) {
    Offset = Row * C->Columns;
    if (CompareMem (C->Frame + Offset, C->Previous + Offset, W * sizeof (UINT32)) == 0) {
      continue;
    }
    for (X = 0; X < W;) {
      Start = X;
      Attr = (C->Frame[Offset + X] >> 16) & 0x7f;
      while (X < W && ((C->Frame[Offset + X] >> 16) & 0x7f) == Attr) {
        Ch = (CHAR16)C->Frame[Offset + X];
        C->Line[X - Start] = Ch >= 32 ? Ch : (Ch == 3 ? L'-' : (Ch == 12 ? L'|' : L'+'));
        X++;
      }
      C->Line[X - Start] = 0;
      Out->SetAttribute (Out, Attr);
      Out->SetCursorPosition (Out, Start, Row);
      Out->OutputString (Out, C->Line);
    }
  }
}

STATIC VOID
Mirror (SETUP_CONSOLE *C)
{
  EFI_HANDLE *Handles;
  UINTN Count;
  UINTN I;
  EFI_DEVICE_PATH_PROTOCOL *Node;
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *Out;

  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiConsoleOutDeviceGuid, NULL, &Count, &Handles))) {
    return;
  }
  for (I = 0; I < Count; I++) {
    Node = DevicePathFromHandle (Handles[I]);
    for (; Node != NULL && !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) {
      if (DevicePathType (Node) == MESSAGING_DEVICE_PATH && DevicePathSubType (Node) == MSG_UART_DP) {
        if (!EFI_ERROR (gBS->HandleProtocol (Handles[I], &gEfiSimpleTextOutProtocolGuid, (VOID **)&Out))) {
          TextFrame (C, Out);
        }
        break;
      }
    }
  }
  FreePool (Handles);
}

VOID
Present (SETUP_CONSOLE *Console)
{
  DISPLAY *D = Console->Display;
  UINTN Row;
  UINTN Col;
  UINTN Offset;
  UINTN X;
  UINTN Y;
  UINTN Left = MAX_UINTN;
  UINTN Top = MAX_UINTN;
  UINTN Right = 0;
  UINTN Bottom = 0;
  UINT32 Cell;
  EFI_STATUS Status;

  if (D == NULL) {
    TextFrame (Console, gST->ConOut);
  }
  for (Row = 0; D != NULL && Row < Console->Rows; Row++) {
    for (Col = 0; Col + 1 < Console->Columns;) {
      Offset = Row * Console->Columns + Col;
      Cell = Console->Frame[Offset];
      if (Cell == Console->Previous[Offset]) {
        Col++;
        continue;
      }
      X = D->X + Col++ * D->Dx;
      Y = D->Y + Row * D->Dy;
      Paint (D, X, Y, Cell);
      Left = MIN (Left, X);
      Top = MIN (Top, Y);
      Right = MAX (Right, X + D->Dx);
      Bottom = MAX (Bottom, Y + D->Dy);
    }
  }
  if (D != NULL && Right != 0) {
    if (Console->Previous[0] == MAX_UINT32) {
      Left = Top = 0;
      Right = D->Width;
      Bottom = D->Height;
    }
    Status = D->Gop->Blt (D->Gop, D->Pixels, EfiBltBufferToVideo, Left, Top, Left, Top,
                 Right - Left, Bottom - Top, D->Width * sizeof (PIXEL));
    if (EFI_ERROR (Status)) {
      Invalidate (Console);
      TextFrame (Console, gST->ConOut);
      return;
    }
  }
  if (D != NULL && Right != 0) {
    Mirror (Console);
  }
  CopyMem (Console->Previous, Console->Frame, Console->Rows * Console->Columns * sizeof (UINT32));
}

EFI_STATUS
ResizeText (SETUP_CONSOLE *Console, UINTN Columns, UINTN Rows, UINTN Mode)
{
  SETUP_CONSOLE Next = *Console;
  EFI_STATUS Status;

  Next.Frame = NULL;
  Status = Grid (&Next, Columns, Rows);
  if (!EFI_ERROR (Status)) {
    Status = gST->ConOut->SetMode (gST->ConOut, Mode);
    if (EFI_ERROR (Status)) {
      CloseDisplay (&Next);
    } else {
      CloseDisplay (Console);
      *Console = Next;
    }
  }
  return Status;
}

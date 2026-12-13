/** @file
  Shared layout, modal dialogs and keyboard controls.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "Setup.h"

#define BACKGROUND EFI_TEXT_ATTR (EFI_LIGHTGRAY, EFI_BLUE)
#define CONTENT    EFI_TEXT_ATTR (EFI_BLACK, EFI_LIGHTGRAY)
#define SELECTED   EFI_TEXT_ATTR (EFI_WHITE, EFI_BLUE)

EFI_STATUS
ConsoleOpen (
  OUT SETUP_CONSOLE *Console
  )
{
  EFI_STATUS Status;

  ZeroMem (Console, sizeof (*Console));
  if ((gST->ConIn == NULL) || (gST->ConOut == NULL)) {
    return EFI_UNSUPPORTED;
  }

  Console->OriginalMode = gST->ConOut->Mode->Mode;
  Status = gST->ConOut->QueryMode (
                          gST->ConOut,
                          gST->ConOut->Mode->Mode,
                          &Console->Columns,
                          &Console->Rows
                          );
  if (EFI_ERROR (Status) || (Console->Columns < 50) || (Console->Rows < 15)) {
    return EFI_UNSUPPORTED;
  }

  Status = InitDisplay (Console);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  gBS->HandleProtocol (
         gST->ConsoleInHandle,
         &gEfiSimpleTextInputExProtocolGuid,
         (VOID **)&Console->InputEx
         );
  return EFI_SUCCESS;
}

VOID
ToggleConsoleMode (
  IN OUT SETUP_CONSOLE *Console
  )
{
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *Out = gST->ConOut;
  UINTN Best = (UINTN)Console->OriginalMode;
  UINTN BestColumns;
  UINTN BestRows;
  UINTN Columns;
  UINTN Rows;
  if (Console->Display != NULL) {
    Zoom (Console);
    return;
  }

  if (EFI_ERROR (Out->QueryMode (Out, Best, &BestColumns, &BestRows))) {
    return;
  }

  if (Out->Mode->Mode == Console->OriginalMode) {
    for (INT32 Mode = 0; Mode < Out->Mode->MaxMode; Mode++) {
      if (!EFI_ERROR (Out->QueryMode (Out, (UINTN)Mode, &Columns, &Rows)) &&
          Columns >= 50 && Rows >= 15 && Columns * Rows > BestColumns * BestRows) {
        Best = (UINTN)Mode;
        BestColumns = Columns;
        BestRows = Rows;
      }
    }
  }

  if (Best == (UINTN)Out->Mode->Mode) {
    Message (Console, L"Console mode", L"No larger mode is shared by the active text consoles.");
    return;
  }

  if (EFI_ERROR (ResizeText (Console, BestColumns, BestRows, Best))) {
    Message (Console, L"Console mode", L"The text console could not switch mode.");
  }
}

VOID
DrawLine (
  IN SETUP_CONSOLE *Console,
  IN UINTN Row,
  IN UINTN Col,
  IN UINTN Width,
  IN UINTN Attr,
  IN CONST CHAR16 *Text
  )
{
  UINTN Index;
  UINTN Length;

  if ((Row >= Console->Rows) || (Col >= Console->Columns - 1)) {
    return;
  }

  Width  = MIN (Width, Console->Columns - Col - 1);
  Length = MIN (Width, StrLen (Text));
  for (Index = 0; Index < Width; Index++) {
    // Keep device names and file paths from injecting console control codes.
    Console->Line[Index] = Index >= Length ? L' ' :
                           (Text[Index] >= 32 && Text[Index] <= 126 ? Text[Index] : L'?');
  }

  if (Width > 3 && Text[Length] != 0) {
    CopyMem (Console->Line + Width - 3, L"...", 3 * sizeof (CHAR16));
  }

  for (Index = 0; Index < Width; Index++) {
    Console->Frame[Row * Console->Columns + Col + Index] = (UINT32)(Attr << 16) |
      ((Width == 1 && Text[0] == L'|') ? 12 : Console->Line[Index]);
  }
}

STATIC VOID
Rule (SETUP_CONSOLE *Console, UINTN Row, UINTN Left, UINTN Right, UINTN Divider, UINTN Links)
{
  UINTN X;
  for (X = Left; X <= Right; X++) {
    Console->Frame[Row * Console->Columns + X] = (CONTENT << 16) |
      (X == Left ? 2 | Links : X == Right ? 1 | Links : X == Divider ? 3 | Links : 3);
  }
}

VOID
DrawFrame (
  IN SETUP_CONSOLE *Console,
  IN CONST CHAR16 *Title,
  IN CONST CHAR16 *Footer
  )
{
  UINTN Row;
  UINTN Left;


  DrawLine (Console, 0, 0, Console->Columns, BACKGROUND, L"");
  Left = (Console->Columns - 1 - StrLen (SETUP_NAME)) / 2;
  DrawLine (Console, 0, Left, StrLen (SETUP_NAME), BACKGROUND, SETUP_NAME);
  DrawLine (Console, 1, 0, Console->Columns, BACKGROUND, Title);
  DrawRule (Console, 2, 0);
  for (Row = 3; Row + 3 < Console->Rows; Row++) {
    DrawLine (Console, Row, 0, Console->Columns, CONTENT, L"");
    DrawLine (Console, Row, 0, 1, CONTENT, L"|");
    DrawLine (Console, Row, Console->Columns - 2, 1, CONTENT, L"|");
  }

  DrawRule (Console, Console->Rows - 3, 0);
  DrawLine (Console, Console->Rows - 2, 0, Console->Columns, BACKGROUND, Footer);
  DrawLine (Console, Console->Rows - 1, 0, Console->Columns, BACKGROUND, L"");
}

VOID
DrawRule (
  IN SETUP_CONSOLE *Console,
  IN UINTN Row,
  IN UINTN Divider
  )
{
  Rule (Console, Row, 0, Console->Columns - 2, Divider, Row == 2 ? 8 : (Row == Console->Rows - 3 ? 4 : 12));
}

UINTN
DrawWrapped (
  IN SETUP_CONSOLE *Console,
  IN UINTN Row,
  IN UINTN Col,
  IN UINTN Width,
  IN UINTN Rows,
  IN CONST CHAR16 *Text,
  IN UINTN Skip
  )
{
  CHAR16 Line[256];
  UINTN Lines = 0;
  UINTN Count;
  UINTN Split;

  Width = MIN (Width, ARRAY_SIZE (Line) - 1);
  while (*Text != 0) {
    Count = 0;
    while (Count < Width && Text[Count] != 0 && Text[Count] != L'\n' && Text[Count] != L'\r') {
      Count++;
    }

    if (Count == Width && Text[Count] > L' ' && Text[Count] != 0) {
      Split = Count;
      while (Split != 0 && Text[Split] != L' ') {
        Split--;
      }

      if (Split != 0) {
        Count = Split;
      }
    }

    if (Lines >= Skip && Lines - Skip < Rows) {
      CopyMem (Line, Text, Count * sizeof (CHAR16));
      Line[Count] = 0;
      DrawLine (Console, Row + Lines - Skip, Col, Width, CONTENT, Line);
    }

    Lines++;
    Text += Count;
    while (*Text == L' ') {
      Text++;
    }

    if (*Text == L'\r') {
      Text++;
    }
    if (*Text == L'\n') {
      Text++;
    }
  }

  return Lines;
}

EFI_INPUT_KEY
ReadKey (
  IN SETUP_CONSOLE *Console
  )
{
  EFI_INPUT_KEY Key;
  EFI_KEY_DATA  Data;
  EFI_EVENT     Event;
  EFI_STATUS    Status;
  UINTN         Index;

  Present (Console);
  ZeroMem (&Key, sizeof (Key));
  Event = Console->InputEx != NULL ? Console->InputEx->WaitForKeyEx : gST->ConIn->WaitForKey;
  do {
    Status = gBS->WaitForEvent (1, &Event, &Index);
    if (EFI_ERROR (Status)) {
      break;
    }

    if (Console->InputEx != NULL) {
      Status = Console->InputEx->ReadKeyStrokeEx (Console->InputEx, &Data);
      if (!EFI_ERROR (Status)) {
        Key = Data.Key;
      }
    } else {
      Status = gST->ConIn->ReadKeyStroke (gST->ConIn, &Key);
    }
  } while ((Status == EFI_NOT_READY) ||
           (!EFI_ERROR (Status) && (Key.ScanCode == SCAN_NULL) && (Key.UnicodeChar == CHAR_NULL)));

  if (EFI_ERROR (Status)) {
    Key.ScanCode = SCAN_ESC;
  }

  return Key;
}

typedef struct {
  UINT32 *Saved;
  UINTN  Left;
  UINTN  Top;
  UINTN  Width;
} DIALOG;

STATIC VOID
DialogOpen (SETUP_CONSOLE *C, DIALOG *Box, CONST CHAR16 *Title, UINTN Width, UINTN Height)
{
  UINTN X = (C->Columns - Width) / 2;
  UINTN Y = (C->Rows - Height) / 2;
  UINTN I;
  UINTN N = MIN (Width - 2, StrLen (Title));

  Box->Saved = AllocateCopyPool (C->Columns * C->Rows * sizeof (UINT32), C->Frame);
  Box->Left = X + 2;
  Box->Top = Y + 2;
  Box->Width = Width - 4;
  for (I = 1; I < Height; I++) {
    DrawLine (C, Y + I, X + 1, Width, EFI_TEXT_ATTR (EFI_BLACK, EFI_BLACK), L"");
    if (I + 1 < Height) {
      DrawLine (C, Y + I, X, Width, CONTENT, L"");
      DrawLine (C, Y + I, X, 1, CONTENT, L"|");
      DrawLine (C, Y + I, X + Width - 1, 1, CONTENT, L"|");
    }
  }
  Rule (C, Y, X, X + Width - 1, 0, 8);
  Rule (C, Y + Height - 1, X, X + Width - 1, 0, 4);
  for (I = 1; I < Width; I++) {
    C->Frame[(Y + Height - 1) * C->Columns + X + I] |= BIT31;
  }
  DrawLine (C, Y, X + (Width - N) / 2, N, SELECTED, Title);
}

STATIC VOID
DialogClose (SETUP_CONSOLE *C, DIALOG *Box)
{
  if (Box->Saved != NULL) {
    CopyMem (C->Frame, Box->Saved, C->Columns * C->Rows * sizeof (UINT32));
    FreePool (Box->Saved);
  }
}

STATIC BOOLEAN
Notice (SETUP_CONSOLE *C, CONST CHAR16 *Title, CONST CHAR16 *Text, BOOLEAN Question)
{
  EFI_INPUT_KEY Key;
  DIALOG Box;
  BOOLEAN Yes = FALSE;
  UINTN First = 0;
  UINTN Width = MIN (C->Columns - 6, Question ? 56 : 74);
  UINTN Lines = DrawWrapped (C, 0, 0, Width - 4, 0, Text, 0);
  UINTN Rows = MIN (Lines, C->Rows - 9);
  UINTN I;
  UINTN Y;

  DialogOpen (C, &Box, Title, Width, Rows + 6);
  Y = Box.Top + Rows + 1;
  for (;;) {
    for (I = 0; I < Rows; I++) {
      DrawLine (C, Box.Top + I, Box.Left, Box.Width, CONTENT, L"");
    }
    DrawWrapped (C, Box.Top, Box.Left, Box.Width, Rows, Text, First);
    if (Lines > Rows) {
      DrawLine (C, Y + 2, Box.Left, 11, CONTENT, L" PgUp/PgDn ");
    }
    if (Question) {
      DrawLine (C, Y, Box.Left + Box.Width / 2 - 10, 8, Yes ? SELECTED : CONTENT, L"  Yes");
      DrawLine (C, Y, Box.Left + Box.Width / 2 + 2, 8, Yes ? CONTENT : SELECTED, L"   No");
    } else {
      DrawLine (C, Y, Box.Left + Box.Width / 2 - 4, 8, SELECTED, L"   OK");
    }
    Key = ReadKey (C);
    if (Key.ScanCode == SCAN_ESC || Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
      DialogClose (C, &Box);
      return Key.ScanCode != SCAN_ESC && Yes;
    }
    if (Key.ScanCode == SCAN_LEFT || Key.ScanCode == SCAN_RIGHT) {
      Yes = !Yes;
    } else if (Key.ScanCode == SCAN_PAGE_DOWN && First + Rows < Lines) {
      First += Rows;
    } else if (Key.ScanCode == SCAN_PAGE_UP) {
      First = First >= Rows ? First - Rows : 0;
    }
  }
}

BOOLEAN
Confirm (SETUP_CONSOLE *Console, CONST CHAR16 *Title, CONST CHAR16 *Text)
{
  return Notice (Console, Title, Text, TRUE);
}

VOID
Message (SETUP_CONSOLE *Console, CONST CHAR16 *Title, CONST CHAR16 *Text)
{
  Notice (Console, Title, Text, FALSE);
}

UINTN
Choose (SETUP_CONSOLE *C, CONST CHAR16 *Title, CONST CHAR16 *Hint,
        CONST CHAR16 *CONST *Items, UINTN Count, UINTN Current)
{
  DIALOG Box;
  EFI_INPUT_KEY Key;
  UINTN Pick = Current < Count ? Current : 0;
  UINTN First = 0;
  UINTN Width = MAX (32, StrLen (Title) + 8);
  UINTN Lines;
  UINTN Rows;
  UINTN I;

  if (Count == 0) {
    return MAX_UINTN;
  }
  for (I = 0; I < Count; I++) {
    Width = MAX (Width, StrLen (Items[I]) + 8);
  }
  Width = MIN (C->Columns - 6, Hint == NULL ? Width : MAX (Width, 48));
  Lines = Hint == NULL ? 0 : MIN (3, DrawWrapped (C, 0, 0, Width - 4, 0, Hint, 0)) + 1;
  Rows = MIN (Count, C->Rows - Lines - 7);
  DialogOpen (C, &Box, Title, Width, Rows + Lines + 4);
  if (Hint != NULL) {
    DrawWrapped (C, Box.Top, Box.Left, Box.Width, Lines - 1, Hint, 0);
  }
  MoveSelection (&Pick, &First, Count, Rows, SCAN_NULL);
  for (;;) {
    for (I = 0; I < Rows; I++) {
      DrawLine (C, Box.Top + Lines + I, Box.Left, Box.Width,
                First + I == Pick ? SELECTED : CONTENT, Items[First + I]);
    }
    Key = ReadKey (C);
    if (Key.ScanCode == SCAN_ESC || Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
      DialogClose (C, &Box);
      return Key.ScanCode == SCAN_ESC ? MAX_UINTN : Pick;
    }
    MoveSelection (&Pick, &First, Count, Rows, Key.ScanCode);
  }
}

VOID
StatusMessage (
  IN SETUP_CONSOLE *Console,
  IN CONST CHAR16 *Title,
  IN EFI_STATUS Status
  )
{
  CHAR16 Text[96];

  UnicodeSPrint (Text, sizeof (Text), L"%r", Status);
  Message (Console, Title, Text);
}

BOOLEAN
EditText (
  IN SETUP_CONSOLE *Console,
  IN CONST CHAR16 *Title,
  IN OUT CHAR16 *Text,
  IN UINTN Capacity
  )
{
  EFI_INPUT_KEY Key;
  UINTN Length;
  UINTN Start;

  DIALOG Box;
  DialogOpen (Console, &Box, Title, MIN (Console->Columns - 6, 68), 7);
  Length = StrLen (Text);
  for (;;) {
    Start = Length >= Box.Width ? Length - Box.Width + 1 : 0;
    DrawLine (Console, Box.Top, Box.Left, Box.Width, SELECTED, Text + Start);
    DrawLine (Console, Box.Top, Box.Left + Length - Start, 1, SELECTED, L"_");
    DrawLine (Console, Box.Top + 2, Box.Left, Box.Width, CONTENT, L"Enter Accept    Esc Cancel");
    Key = ReadKey (Console);
    if (Key.ScanCode == SCAN_ESC || Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
      DialogClose (Console, &Box);
      return Key.ScanCode != SCAN_ESC && Length != 0;
    }

    if ((Key.UnicodeChar == CHAR_BACKSPACE) && (Length != 0)) {
      Text[--Length] = 0;
    } else if ((Key.UnicodeChar >= 32) && (Key.UnicodeChar <= 126) && (Length + 1 < Capacity)) {
      Text[Length++] = Key.UnicodeChar;
      Text[Length] = 0;
    }
  }
}

VOID
MoveSelection (
  IN OUT UINTN *Selected,
  IN OUT UINTN *First,
  IN UINTN Count,
  IN UINTN Visible,
  IN UINT16 ScanCode
  )
{
  switch (ScanCode) {
    case SCAN_UP:
      if (*Selected > 0) {
        (*Selected)--;
      }
      break;
    case SCAN_DOWN:
      *Selected = MIN (*Selected + 1, Count - 1);
      break;
    case SCAN_PAGE_UP:
      *Selected = *Selected >= Visible ? *Selected - Visible : 0;
      break;
    case SCAN_PAGE_DOWN:
      *Selected = MIN (*Selected + Visible, Count - 1);
      break;
    case SCAN_HOME:
      *Selected = 0;
      break;
    case SCAN_END:
      *Selected = Count - 1;
      break;
  }

  if (*Selected < *First) {
    *First = *Selected;
  } else if (*Selected >= *First + Visible) {
    *First = *Selected - Visible + 1;
  }
}

UINTN
PickListAt (
  IN SETUP_CONSOLE *Console,
  IN CONST CHAR16 *Title,
  IN CONST CHAR16 *Context OPTIONAL,
  IN CONST CHAR16 *CONST *Items,
  IN UINTN Count,
  IN UINTN *Cursor OPTIONAL
  )
{
  UINTN Pick;
  UINTN First;
  UINTN Row;
  UINTN Top = Context == NULL ? 3 : 5;
  UINTN Visible = Console->Rows - Top - 4;
  CHAR16 Position[48];
  UINTN Width;
  EFI_INPUT_KEY Key;

  if (Count == 0) {
    Message (Console, Title, L"No items are available.");
    return MAX_UINTN;
  }

  Pick = Cursor == NULL ? 0 : MIN (*Cursor, Count - 1);
  First = Pick >= Visible ? Pick - Visible + 1 : 0;
  for (;;) {
    DrawFrame (Console, Title, Cursor != NULL ?
               L"Up/Down Select  F1 Details  Enter Open  Esc Back" : Context != NULL ?
               L"Up/Down Select  PgUp/PgDn Page  F1 Name  F2 Path  Enter Open  Esc Back" :
               L"Up/Down Select  PgUp/PgDn Page  F1 Details  Enter Open  Esc Back");
    if (Context != NULL) {
      Width = Console->Columns - 4;
      DrawLine (Console, 3, 2, Width, CONTENT, Context);
    }

    do {
      for (Row = 0; Row < Visible; Row++) {
        DrawLine (Console, Row + Top, 2, Console->Columns - 4,
                  First + Row == Pick ? SELECTED : CONTENT,
                  First + Row < Count ? Items[First + Row] : L"");
      }

      UnicodeSPrint (Position, sizeof (Position), L"%u / %u", Pick + 1, Count);
      DrawLine (Console, Console->Rows - 4, 2, Console->Columns - 4, CONTENT, Position);
      Key = ReadKey (Console);
      if (Key.ScanCode == SCAN_ESC) {
        return MAX_UINTN;
      }

      if (Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
        if (Cursor != NULL) {
          *Cursor = Pick;
        }
        return Pick;
      }

      MoveSelection (&Pick, &First, Count, Visible, Key.ScanCode);
    } while (Key.ScanCode != SCAN_F1 && (Context == NULL || Cursor != NULL || Key.ScanCode != SCAN_F2));

    if (Key.ScanCode == SCAN_F2) {
      Message (Console, L"Current location", Context);
    } else {
      Message (Console, L"Item details", Items[Pick]);
    }
  }
}

UINTN
PickList (
  IN SETUP_CONSOLE *Console,
  IN CONST CHAR16 *Title,
  IN CONST CHAR16 *CONST *Items,
  IN UINTN Count
  )
{
  return PickListAt (Console, Title, NULL, Items, Count, NULL);
}

/** @file
  Simple Text console renderer and keyboard controls.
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

  Console->Line = AllocatePool ((Console->Columns + 1) * sizeof (CHAR16));
  if (Console->Line == NULL) {
    return EFI_OUT_OF_RESOURCES;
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
  CHAR16 *Line;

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

  Line = AllocatePool ((BestColumns + 1) * sizeof (CHAR16));
  if (Line == NULL) {
    return;
  }

  if (EFI_ERROR (Out->SetMode (Out, Best))) {
    FreePool (Line);
    Message (Console, L"Console mode", L"The active text consoles could not switch mode.");
    return;
  }

  FreePool (Console->Line);
  Console->Line = Line;
  Console->Columns = BestColumns;
  Console->Rows = BestRows;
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

  Console->Line[Width] = L'\0';
  gST->ConOut->SetAttribute (gST->ConOut, Attr);
  gST->ConOut->SetCursorPosition (gST->ConOut, Col, Row);
  gST->ConOut->OutputString (gST->ConOut, Console->Line);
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

  gST->ConOut->EnableCursor (gST->ConOut, FALSE);
  DrawLine (Console, 0, 0, Console->Columns, BACKGROUND, L"");
  Left = (Console->Columns - 1 - StrLen (SETUP_NAME)) / 2;
  DrawLine (Console, 0, Left, StrLen (SETUP_NAME), BACKGROUND, SETUP_NAME);
  DrawLine (Console, 1, 0, Console->Columns, BACKGROUND, Title);
  DrawRule (Console, 2, 0);
  for (Row = 3; Row + 3 < Console->Rows; Row++) {
    DrawLine (Console, Row, 0, Console->Columns, CONTENT, L"|");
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
  UINTN Right = Console->Columns - 2;

  for (UINTN Index = 0; Index <= Right; Index++) {
    Console->Line[Index] = (Index == 0 || Index == Divider || Index == Right) ? L'+' : L'-';
  }

  Console->Line[Right + 1] = 0;
  gST->ConOut->SetAttribute (gST->ConOut, CONTENT);
  gST->ConOut->SetCursorPosition (gST->ConOut, 0, Row);
  gST->ConOut->OutputString (gST->ConOut, Console->Line);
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
    while (Count < Width && Text[Count] != 0 && Text[Count] != L'\n') {
      Count++;
    }

    if (Count == Width && Text[Count] != L' ' && Text[Count] != 0) {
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

BOOLEAN
Confirm (
  IN SETUP_CONSOLE *Console,
  IN CONST CHAR16 *Title,
  IN CONST CHAR16 *Text
  )
{
  EFI_INPUT_KEY Key;
  BOOLEAN Yes = FALSE;
  UINTN First = 0;
  UINTN Rows = Console->Rows - 10;
  UINTN Lines;

  for (;;) {
    DrawFrame (Console, Title, L"Left/Right Select  PgUp/PgDn Scroll  Enter Confirm  Esc Cancel");
    Lines = DrawWrapped (Console, 4, 2, Console->Columns - 4, Rows, Text, First);
    DrawLine (Console, Console->Rows - 5, 4, 9, Yes ? SELECTED : CONTENT, L" Yes ");
    DrawLine (Console, Console->Rows - 5, 15, 9, Yes ? CONTENT : SELECTED, L" No ");
    Key = ReadKey (Console);
    if (Key.ScanCode == SCAN_ESC) {
      return FALSE;
    }

    if (Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
      return Yes;
    }

    if ((Key.ScanCode == SCAN_LEFT) || (Key.ScanCode == SCAN_RIGHT)) {
      Yes = !Yes;
    } else if (Key.ScanCode == SCAN_PAGE_DOWN && First + Rows < Lines) {
      First += Rows;
    } else if (Key.ScanCode == SCAN_PAGE_UP) {
      First = First >= Rows ? First - Rows : 0;
    }
  }
}

VOID
Message (
  IN SETUP_CONSOLE *Console,
  IN CONST CHAR16 *Title,
  IN CONST CHAR16 *Text
  )
{
  EFI_INPUT_KEY Key;
  UINTN First = 0;
  UINTN Rows = Console->Rows - 8;
  UINTN Lines;

  do {
    DrawFrame (Console, Title, L"PgUp/PgDn Scroll   Enter/Esc Back");
    Lines = DrawWrapped (Console, 4, 2, Console->Columns - 4, Rows, Text, First);
    Key = ReadKey (Console);
    if (Key.ScanCode == SCAN_PAGE_DOWN && First + Rows < Lines) {
      First += Rows;
    } else if (Key.ScanCode == SCAN_PAGE_UP) {
      First = First >= Rows ? First - Rows : 0;
    }
  } while ((Key.ScanCode != SCAN_ESC) && (Key.UnicodeChar != CHAR_CARRIAGE_RETURN));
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

  DrawFrame (Console, Title, L"Type text    Backspace Remove    Enter Confirm    Esc Cancel");
  Length = StrLen (Text);
  for (;;) {
    Start = Length > Console->Columns - 6 ? Length - (Console->Columns - 6) : 0;
    DrawLine (Console, 5, 2, Console->Columns - 4, EFI_TEXT_ATTR (EFI_WHITE, EFI_BLUE), Text + Start);
    Key = ReadKey (Console);
    if (Key.ScanCode == SCAN_ESC) {
      return FALSE;
    }

    if (Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
      return Length != 0;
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
  IN UINTN Count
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

  Pick = 0;
  First = 0;
  for (;;) {
    DrawFrame (Console, Title, Context != NULL ?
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
        return Pick;
      }

      MoveSelection (&Pick, &First, Count, Visible, Key.ScanCode);
    } while (Key.ScanCode != SCAN_F1 && (Context == NULL || Key.ScanCode != SCAN_F2));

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
  return PickListAt (Console, Title, NULL, Items, Count);
}

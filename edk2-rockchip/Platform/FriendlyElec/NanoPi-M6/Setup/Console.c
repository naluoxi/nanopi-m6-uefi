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

  gST->ConOut->EnableCursor (gST->ConOut, FALSE);
  DrawLine (Console, 0, 0, Console->Columns, BACKGROUND, SETUP_NAME);
  DrawLine (Console, 1, 0, Console->Columns, BACKGROUND, Title);
  for (Row = 2; Row + 2 < Console->Rows; Row++) {
    DrawLine (Console, Row, 0, Console->Columns, CONTENT, L"");
  }

  DrawLine (Console, Console->Rows - 2, 0, Console->Columns, BACKGROUND, Footer);
  DrawLine (Console, Console->Rows - 1, 0, Console->Columns, BACKGROUND, L"");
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

STATIC
VOID
ShowDialog (
  IN SETUP_CONSOLE *Console,
  IN CONST CHAR16 *Title,
  IN CONST CHAR16 *Text,
  IN CONST CHAR16 *Footer
  )
{
  UINTN Row;
  UINTN Width;
  UINTN Offset;
  UINTN Length;
  CHAR16 Line[128];

  DrawFrame (Console, Title, Footer);
  Width = MIN (ARRAY_SIZE (Line) - 1, Console->Columns - 4);
  Offset = 0;
  Length = StrLen (Text);
  for (Row = 4; (Row + 3 < Console->Rows) && (Offset < Length); Row++) {
    UINTN Count = MIN (Width, Length - Offset);
    CopyMem (Line, Text + Offset, Count * sizeof (CHAR16));
    Line[Count] = L'\0';
    DrawLine (Console, Row, 2, Width, CONTENT, Line);
    Offset += Count;
  }
}

BOOLEAN
Confirm (
  IN SETUP_CONSOLE *Console,
  IN CONST CHAR16 *Title,
  IN CONST CHAR16 *Text
  )
{
  EFI_INPUT_KEY Key;
  BOOLEAN Yes;

  Yes = FALSE;
  ShowDialog (Console, Title, Text, L"Left/Right Select    Enter Confirm    Esc Cancel");
  for (;;) {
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

  ShowDialog (Console, Title, Text, L"Enter / Esc Back");
  do {
    Key = ReadKey (Console);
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

UINTN
PickList (
  IN SETUP_CONSOLE *Console,
  IN CONST CHAR16 *Title,
  IN CONST CHAR16 *CONST *Items,
  IN UINTN Count
  )
{
  UINTN Pick;
  UINTN First;
  UINTN Row;
  UINTN Visible;
  EFI_INPUT_KEY Key;

  if (Count == 0) {
    Message (Console, Title, L"No items are available.");
    return MAX_UINTN;
  }

  DrawFrame (Console, Title, L"Up/Down Select    Enter Open    Esc Back");
  Pick = 0;
  First = 0;
  Visible = Console->Rows - 6;
  for (;;) {
    for (Row = 0; Row < Visible; Row++) {
      DrawLine (Console, Row + 3, 2, Console->Columns - 4,
                First + Row == Pick ? SELECTED : CONTENT,
                First + Row < Count ? Items[First + Row] : L"");
    }

    Key = ReadKey (Console);
    if (Key.ScanCode == SCAN_ESC) {
      return MAX_UINTN;
    }

    if (Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
      return Pick;
    }

    if ((Key.ScanCode == SCAN_DOWN) && (Pick + 1 < Count)) {
      Pick++;
    } else if ((Key.ScanCode == SCAN_UP) && (Pick > 0)) {
      Pick--;
    }

    if (Pick < First) {
      First = Pick;
    } else if (Pick >= First + Visible) {
      First = Pick - Visible + 1;
    }
  }
}

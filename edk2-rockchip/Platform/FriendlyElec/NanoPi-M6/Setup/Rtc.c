/** @file
  Stage and verify civil time through standard EFI runtime services.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Setup.h"

STATIC
UINT8
DaysInMonth (
  IN UINT16 Year,
  IN UINT8 Month
  )
{
  STATIC CONST UINT8 Days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  return Days[Month - 1] + (Month == 2 && Year % 4 == 0 && (Year % 100 != 0 || Year % 400 == 0));
}

STATIC
BOOLEAN
ValidDate (
  IN CONST EFI_TIME *Time
  )
{
  return Time->Year >= 2000 && Time->Year <= 2099 && Time->Month >= 1 && Time->Month <= 12 &&
         Time->Day >= 1 && Time->Day <= DaysInMonth (Time->Year, Time->Month);
}

STATIC
BOOLEAN
ValidClock (
  IN CONST EFI_TIME *Time
  )
{
  return Time->Hour < 24 && Time->Minute < 60 && Time->Second < 60;
}

EFI_STATUS
ReadSetupTime (
  OUT EFI_TIME *Time
  )
{
  EFI_STATUS Status;

  ZeroMem (Time, sizeof (*Time));
  Time->TimeZone = EFI_UNSPECIFIED_TIMEZONE;
  Status = gRT->GetTime (Time, NULL);
  if (!EFI_ERROR (Status) && (!ValidDate (Time) || !ValidClock (Time))) {
    return EFI_NOT_READY;
  }
  return Status;
}

STATIC
BOOLEAN
ParseFields (
  IN CONST CHAR16 *Text,
  IN BOOLEAN Date,
  IN OUT EFI_TIME *Time
  )
{
  UINTN Values[3] = { 0 };
  UINTN Width;
  CHAR16 Separator = Date ? L'-' : L':';

  for (UINTN Field = 0; Field < ARRAY_SIZE (Values); Field++) {
    Width = Date && Field == 0 ? 4 : 2;
    while (Width-- != 0) {
      if (*Text < L'0' || *Text > L'9') {
        return FALSE;
      }
      Values[Field] = Values[Field] * 10 + *Text++ - L'0';
    }
    if (*Text++ != (Field == 2 ? 0 : Separator)) {
      return FALSE;
    }
  }

  if (Date) {
    Time->Year = (UINT16)Values[0];
    Time->Month = (UINT8)Values[1];
    Time->Day = (UINT8)Values[2];
    return ValidDate (Time);
  }
  Time->Hour = (UINT8)Values[0];
  Time->Minute = (UINT8)Values[1];
  Time->Second = (UINT8)Values[2];
  return ValidClock (Time);
}

STATIC
VOID
CopyFields (
  IN OUT EFI_TIME *Time,
  IN CONST EFI_TIME *From,
  IN BOOLEAN Date
  )
{
  if (Date) {
    Time->Year = From->Year;
    Time->Month = From->Month;
    Time->Day = From->Day;
  } else {
    Time->Hour = From->Hour;
    Time->Minute = From->Minute;
    Time->Second = From->Second;
  }
}

VOID
EditSetupTime (
  IN OUT SETUP *Setup,
  IN BOOLEAN Date
  )
{
  EFI_TIME Edited;
  EFI_STATUS Status;
  CHAR16 Text[16] = L"";
  UINT8 Field = Date ? RTC_EDIT_DATE : RTC_EDIT_TIME;

  Status = ReadSetupTime (&Edited);
  if (EFI_ERROR (Status) && Status != EFI_NOT_READY) {
    StatusMessage (&Setup->Console, L"RTC time service unavailable", Status);
    return;
  }
  if ((Setup->RtcEdits & Field) != 0) {
    CopyFields (&Edited, &Setup->RtcPending, Date);
    Status = EFI_SUCCESS;
  }
  if (!EFI_ERROR (Status)) {
    if (Date) {
      UnicodeSPrint (Text, sizeof (Text), L"%04u-%02u-%02u", Edited.Year, Edited.Month, Edited.Day);
    } else {
      UnicodeSPrint (Text, sizeof (Text), L"%02u:%02u:%02u", Edited.Hour, Edited.Minute, Edited.Second);
    }
  }
  if (!EditText (&Setup->Console, Date ? L"System Date (YYYY-MM-DD)" : L"System Time (HH:MM:SS)",
                 Text, ARRAY_SIZE (Text))) {
    return;
  }
  if (!ParseFields (Text, Date, &Edited)) {
    Message (&Setup->Console, L"Invalid date or time", L"Use YYYY-MM-DD (2000-2099) or HH:MM:SS (24-hour).");
    return;
  }
  CopyFields (&Setup->RtcPending, &Edited, Date);
  Setup->RtcEdits |= Field;
}

STATIC
UINT32
SecondsInCentury (
  IN CONST EFI_TIME *Time
  )
{
  UINT32 Days = 0;

  for (UINT16 Year = 2000; Year < Time->Year; Year++) {
    Days += 337 + DaysInMonth (Year, 2);
  }
  for (UINT8 Month = 1; Month < Time->Month; Month++) {
    Days += DaysInMonth (Time->Year, Month);
  }
  return (Days + Time->Day - 1) * 86400U + Time->Hour * 3600U + Time->Minute * 60U + Time->Second;
}

EFI_STATUS
SaveSetupTime (
  IN OUT SETUP *Setup
  )
{
  EFI_TIME Time;
  EFI_TIME Readback;
  EFI_STATUS Status;
  UINT32 Expected;
  UINT32 Observed;

  if (Setup->RtcEdits == 0) {
    return EFI_SUCCESS;
  }

  Status = ReadSetupTime (&Time);
  if (Status == EFI_NOT_READY && Setup->RtcEdits == (RTC_EDIT_DATE | RTC_EDIT_TIME)) {
    ZeroMem (&Time, sizeof (Time));
    Time.TimeZone = EFI_UNSPECIFIED_TIMEZONE;
  } else if (EFI_ERROR (Status)) {
    return Status;
  }
  if ((Setup->RtcEdits & RTC_EDIT_DATE) != 0) {
    CopyFields (&Time, &Setup->RtcPending, TRUE);
  }
  if ((Setup->RtcEdits & RTC_EDIT_TIME) != 0) {
    CopyFields (&Time, &Setup->RtcPending, FALSE);
  }
  if (!ValidDate (&Time) || !ValidClock (&Time)) {
    return EFI_INVALID_PARAMETER;
  }

  Time.Nanosecond = 0;
  Expected = SecondsInCentury (&Time);
  Status = gRT->SetTime (&Time);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = ReadSetupTime (&Readback);
  if (EFI_ERROR (Status)) {
    return EFI_ABORTED; // The write may have succeeded even though readback failed.
  }
  Observed = SecondsInCentury (&Readback);
  if (Observed < Expected || Observed - Expected > 2) {
    return EFI_ABORTED;
  }

  Setup->RtcEdits = 0;
  return EFI_SUCCESS;
}

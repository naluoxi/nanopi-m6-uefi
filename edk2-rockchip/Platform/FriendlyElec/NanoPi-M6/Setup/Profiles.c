/** @file Local boot-service slots and USB profile exchange.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Profile.h"
#include <Guid/FileInfo.h>
#include <Library/FileHandleLib.h>

STATIC CHAR16 *mSlot[] = { L"M6Profile0", L"M6Profile1", L"M6Profile2", L"M6Profile3" };

STATIC
EFI_STATUS
ReadSlot (UINTN Index, PROFILE *P)
{
  UINT8 Buffer[PROFILE_LIMIT];
  UINTN Size = sizeof (Buffer);
  UINT32 Attr;
  EFI_STATUS Status = gRT->GetVariable (mSlot[Index], &gM6SettingsGuid, &Attr, &Size, Buffer);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  return Attr == PROFILE_ATTR ? ProfileDecode (Buffer, Size, P) : EFI_SECURITY_VIOLATION;
}

STATIC
EFI_STATUS
WriteSlot (UINTN Index, PROFILE *P OPTIONAL)
{
  UINT8 Data[PROFILE_LIMIT], Check[PROFILE_LIMIT];
  UINTN Size = 0;
  UINTN Count = sizeof (Check);
  UINT64 Total, Free, Max;
  UINT32 Attr;
  EFI_STATUS Status;
  if (P) {
    if (P->Net.Enabled && !M6NetworkConfigured (&P->Net)) {
      return EFI_INVALID_PARAMETER;
    }
    Status = ProfileEncode (P, Data, &Size);
    if (EFI_ERROR (Status)) {
      return Status;
    }
    Status = gRT->QueryVariableInfo (PROFILE_ATTR, &Total, &Free, &Max);
    if (EFI_ERROR (Status)) {
      return Status;
    }
    if (Size + 128 > Max || Size + 128 + PROFILE_RESERVE > Free) {
      return EFI_OUT_OF_RESOURCES;
    }
  }
  Status = gRT->SetVariable (mSlot[Index], &gM6SettingsGuid, P ? PROFILE_ATTR : 0, Size, P ? Data : NULL);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = gRT->GetVariable (mSlot[Index], &gM6SettingsGuid, &Attr, &Count, Check);
  if (!P) {
    return Status == EFI_NOT_FOUND ? EFI_SUCCESS : EFI_DEVICE_ERROR;
  }
  return !EFI_ERROR (Status) && Attr == PROFILE_ATTR && Count == Size &&
         !CompareMem (Data, Check, Size) ? EFI_SUCCESS : EFI_DEVICE_ERROR;
}

STATIC
VOID
Report (SETUP *S, EFI_STATUS Status)
{
  if (Status == EFI_INCOMPATIBLE_VERSION) {
    Message (&S->Console, L"Incompatible Profile", L"Expected M6 V1, profile version 1.");
  } else if (EFI_ERROR (Status) && Status != EFI_ABORTED) {
    StatusMessage (&S->Console, L"Profile Error", Status);
  }
}

STATIC
EFI_STATUS
ReadFileData (EFI_FILE_PROTOCOL *File, UINT8 *Bytes, UINTN *Size)
{
  UINT64 Length;
  EFI_STATUS Status = File->SetPosition (File, MAX_UINT64);
  if (!EFI_ERROR (Status)) {
    Status = File->GetPosition (File, &Length);
  }
  if (EFI_ERROR (Status)) {
    return Status;
  }
  if (Length > PROFILE_LIMIT || Length == 0) {
    return EFI_BAD_BUFFER_SIZE;
  }
  Status = File->SetPosition (File, 0);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  *Size = (UINTN)Length;
  Status = File->Read (File, Size, Bytes);
  return EFI_ERROR (Status) || *Size != Length ? EFI_DEVICE_ERROR : EFI_SUCCESS;
}

STATIC
BOOLEAN
ImportFile (SETUP *S, EFI_HANDLE Handle, EFI_FILE_PROTOCOL *Root, CHAR16 *Path, VOID *Context)
{
  EFI_FILE_PROTOCOL *File;
  PROFILE P;
  UINT8 Data[PROFILE_LIMIT];
  UINTN Size;
  EFI_STATUS Status = Root->Open (Root, &File, Path, EFI_FILE_MODE_READ, 0);
  if (!EFI_ERROR (Status)) {
    Status = ReadFileData (File, Data, &Size);
    File->Close (File);
  }
  if (!EFI_ERROR (Status)) {
    Status = ProfileDecode (Data, Size, &P);
  }
  if (!EFI_ERROR (Status)) {
    Status = ProfileApply (S, &P);
  }
  Report (S, Status);
  return TRUE;
}

STATIC
BOOLEAN
UsbVolume (EFI_HANDLE Handle)
{
  EFI_DEVICE_PATH_PROTOCOL *Node = DevicePathFromHandle (Handle);
  while (Node && !IsDevicePathEnd (Node)) {
    if (DevicePathType (Node) == MESSAGING_DEVICE_PATH && DevicePathSubType (Node) == MSG_USB_DP) {
      return TRUE;
    }
    Node = NextDevicePathNode (Node);
  }
  return FALSE;
}

// Only replace a recognizable profile. Keep the old file under a backup name
// until the complete replacement has been flushed, reopened and compared.
STATIC
EFI_STATUS
RenameFile (EFI_FILE_PROTOCOL *File, CHAR16 *Name)
{
  EFI_FILE_INFO *Info = FileHandleGetInfo (File);
  EFI_STATUS Status;
  if (!Info) {
    return EFI_DEVICE_ERROR;
  }
  UINTN Size = SIZE_OF_EFI_FILE_INFO + StrSize (Name);
  EFI_FILE_INFO *NewInfo = AllocateZeroPool (Size);
  if (!NewInfo) {
    FreePool (Info);
    return EFI_OUT_OF_RESOURCES;
  }
  CopyMem (NewInfo, Info, SIZE_OF_EFI_FILE_INFO);
  FreePool (Info);
  NewInfo->Size = Size;
  CopyMem (NewInfo->FileName, Name, StrSize (Name));
  Status = File->SetInfo (File, &gEfiFileInfoGuid, Size, NewInfo);
  FreePool (NewInfo);
  return Status;
}

STATIC
EFI_STATUS
WriteFileData (SETUP *S, EFI_FILE_PROTOCOL *Folder, CHAR16 *Name, PROFILE *P)
{
  UINT8 Data[PROFILE_LIMIT], Check[PROFILE_LIMIT];
  UINTN Size, Count;
  PROFILE Old;
  EFI_FILE_PROTOCOL *File, *Backup = NULL;
  UINT64 Rw = EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE;
  CHAR16 BackupName[40], Prompt[120];
  EFI_STATUS Status = ProfileEncode (P, Data, &Size);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = Folder->Open (Folder, &Backup, Name, Rw, 0);
  if (Status == EFI_NOT_FOUND) {
    Backup = NULL;
  } else if (EFI_ERROR (Status)) {
    return Status;
  } else {
    Status = ReadFileData (Backup, Check, &Count);
    if (EFI_ERROR (Status) || EFI_ERROR (ProfileDecode (Check, Count, &Old))) {
      Backup->Close (Backup);
      return EFI_ACCESS_DENIED;
    }
    UnicodeSPrint (Prompt, sizeof (Prompt), L"Replace %s?", Name);
    if (!Confirm (&S->Console, L"Export Profile", Prompt)) {
      Backup->Close (Backup);
      return EFI_ABORTED;
    }
    UnicodeSPrint (BackupName, sizeof (BackupName), L"%s.bak", Name);
    Status = Folder->Open (Folder, &File, BackupName, EFI_FILE_MODE_READ, 0);
    if (!EFI_ERROR (Status)) {
      File->Close (File);
    }
    if (Status != EFI_NOT_FOUND || EFI_ERROR (RenameFile (Backup, BackupName))) {
      Backup->Close (Backup);
      return EFI_ACCESS_DENIED;
    }
  }

  Status = Folder->Open (Folder, &File, Name, Rw | EFI_FILE_MODE_CREATE, 0);
  if (!EFI_ERROR (Status)) {
    Count = Size;
    Status = File->Write (File, &Count, Data);
    if (!EFI_ERROR (Status) && Count == Size) {
      Status = File->Flush (File);
    } else {
      Status = EFI_DEVICE_ERROR;
    }
    File->Close (File);
    if (!EFI_ERROR (Status)) {
      Status = Folder->Open (Folder, &File, Name, EFI_FILE_MODE_READ, 0);
      if (!EFI_ERROR (Status)) {
        Status = ReadFileData (File, Check, &Count);
        File->Close (File);
        if (!EFI_ERROR (Status) && (Count != Size || CompareMem (Check, Data, Size))) {
          Status = EFI_DEVICE_ERROR;
        }
      }
    }
    if (EFI_ERROR (Status) && !EFI_ERROR (Folder->Open (Folder, &File, Name, Rw, 0))) {
      File->Delete (File);
    }
  }
  if (Backup) {
    if (EFI_ERROR (Status)) {
      if (EFI_ERROR (RenameFile (Backup, Name))) {
        Message (&S->Console, L"Recovery required", L"Original profile retained as .m6p.bak");
      }
      Backup->Close (Backup);
    } else if (Backup->Delete (Backup) != EFI_SUCCESS) {
      Message (&S->Console, L"Export Profile", L"Old .m6p.bak could not be removed.");
    }
  }
  return Status;
}

STATIC
BOOLEAN
ExportFile (SETUP *S, EFI_HANDLE Handle, EFI_FILE_PROTOCOL *Root, CHAR16 *Path, VOID *Context)
{
  PROFILE P = *(PROFILE *)Context;
  EFI_FILE_PROTOCOL *Folder;
  CHAR16 Name[32];
  CONST CHAR16 *Options[] = { L"Exclude IPv4 and URL", L"Include IPv4 and URL (plain text)" };
  if (!UsbVolume (Handle)) {
    Message (&S->Console, L"Export Profile", L"Select a writable USB storage device.");
    return TRUE;
  }
  UINTN Pick = Choose (&S->Console, L"Network Privacy", Options, 2, 0);
  if (Pick == MAX_UINTN) {
    return TRUE;
  }
  P.Private = Pick == 1 && P.Private;
  StrCpyS (Name, ARRAY_SIZE (Name), P.Name);
  if (!EditText (&S->Console, L"File name without .m6p", Name, ARRAY_SIZE (P.Name))) {
    return TRUE;
  }
  for (UINTN I = 0; Name[I]; I++) {
    CHAR16 C = Name[I];
    if (!((C >= '0' && C <= '9') || (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') ||
          C == '-' || C == '_' || (C == ' ' && I && Name[I + 1]))) {
      Message (&S->Console, L"Invalid name", L"Use letters, digits, spaces, - or _.");
      return TRUE;
    }
  }
  StrCatS (Name, ARRAY_SIZE (Name), L".m6p");
  EFI_STATUS Status = Root->Open (Root, &Folder, Path, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
  if (!EFI_ERROR (Status)) {
    Status = WriteFileData (S, Folder, Name, &P);
    Folder->Close (Folder);
  }
  if (EFI_ERROR (Status)) {
    Report (S, Status);
  } else {
    Message (&S->Console, L"Export verified", Name);
  }
  return TRUE;
}

VOID
ProfileManager (SETUP *S)
{
  UINTN Cursor = 0;
  PROFILE P;
  CHAR16 Labels[4][72];
  CONST CHAR16 *Rows[] = { Labels[0], Labels[1], Labels[2], Labels[3], L"Import Profile from File", L"Export Current Settings to USB" };
  for (;;) {
    for (UINTN I = 0; I < ARRAY_SIZE (mSlot); I++) {
      EFI_STATUS Status = ReadSlot (I, &P);
      UnicodeSPrint (Labels[I], sizeof (Labels[I]), L"Profile %u       [%s]", I + 1,
                     Status == EFI_NOT_FOUND ? L"Empty" : EFI_ERROR (Status) ? L"Invalid" : P.Name);
    }
    UINTN Index = PickListAt (&S->Console, L"BIOS Profile Manager", NULL, Rows, ARRAY_SIZE (Rows), &Cursor);
    if (Index == MAX_UINTN) {
      return;
    }
    if (Index == ARRAY_SIZE (mSlot)) {
      BrowseFiles (S, L".m6p", L"Import Profile", FALSE, ImportFile, NULL);
      continue;
    }
    if (Index == ARRAY_SIZE (mSlot) + 1) {
      EFI_STATUS Status = ProfileCapture (S, &P);
      if (EFI_ERROR (Status)) {
        Report (S, Status);
      } else {
        StrCpyS (P.Name, ARRAY_SIZE (P.Name), L"Current");
        BrowseFiles (S, NULL, L"Export Profile to USB", FALSE, ExportFile, &P);
      }
      continue;
    }
    EFI_STATUS Status = ReadSlot (Index, &P);
    BOOLEAN Empty = Status == EFI_NOT_FOUND;
    BOOLEAN Bad = Status == EFI_COMPROMISED_DATA || Status == EFI_CRC_ERROR ||
                  Status == EFI_INCOMPATIBLE_VERSION || Status == EFI_BUFFER_TOO_SMALL;
    if (EFI_ERROR (Status) && !Empty && !Bad) {
      Report (S, Status);
      continue;
    }
    CONST CHAR16 *Actions[] = { L"Save Current Settings", L"Load Profile", L"Rename Profile", L"Export Profile to USB", L"Delete Profile" };
    UINTN Pick = Empty ? 0 : Bad ? 4 : Choose (&S->Console, Labels[Index], Actions, ARRAY_SIZE (Actions), 1);
    if (Pick == MAX_UINTN) {
      continue;
    }
    if (Pick == 1) {
      Status = ProfileApply (S, &P);
    } else if (Pick == 3) {
      BrowseFiles (S, NULL, L"Export Profile to USB", FALSE, ExportFile, &P);
      continue;
    } else if (Pick == 4) {
      if (!Confirm (&S->Console, Labels[Index], L"Delete this local profile now?")) {
        continue;
      }
      Status = WriteSlot (Index, NULL);
    } else {
      if (Pick == 0) {
        Status = ProfileCapture (S, &P);
        if (EFI_ERROR (Status)) {
          Report (S, Status);
          continue;
        }
      }
      if (!EditText (&S->Console, Pick ? L"Rename Profile" : L"Save Current Settings", P.Name, ARRAY_SIZE (P.Name))) {
        continue;
      }
      if (P.Name[0] == ' ' || P.Name[StrLen (P.Name) - 1] == ' ') {
        Message (&S->Console, L"Invalid name", L"Remove leading or trailing spaces.");
        continue;
      }
      if (!Confirm (&S->Console, Labels[Index], Pick ? L"Rename this profile now?" :
                    L"Save pending settings including IPv4 and URL to this slot now?")) {
        continue;
      }
      Status = WriteSlot (Index, &P);
    }
    Report (S, Status);
  }
}

// SPDX-License-Identifier: BSD-2-Clause-Patent
// A transient view over BootOrder and the mounted EFI system partitions.
#include "Policy.h"
#include "NetworkPolicy.h"
#include <M6Settings.h>
#include <Guid/FileInfo.h>
#include <Guid/GlobalVariable.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/PartitionInfo.h>
#include <Protocol/BlockIo.h>

typedef EFI_BOOT_MANAGER_LOAD_OPTION OPTION;
typedef EFI_DEVICE_PATH_PROTOCOL PATH;
typedef struct {
  OPTION *List;
  UINTN Count;
  UINTN Limit;
  UINTN Group;
  OPTION *Saved;
  UINTN SavedCount;
} VIEW;

VOID
M6Decode (M6_POLICY *Policy, CONST VOID *Data, UINTN Size)
{
  STATIC CONST M6_POLICY Default = { 2, {0}, {{0}}, {DiskGroup, UsbGroup, NetGroup} };
  UINTN I;
  UINTN J;

  *Policy = Default;
  if (Data == NULL) {
    return;
  }
  if (Size == OFFSET_OF (M6_POLICY, Slot) && ReadUnaligned32 ((UINT32 *)Data) == 1) {
    CopyMem (Policy, Data, Size);
    Policy->Version = 2;
    for (I = 0; I < ARRAY_SIZE (Policy->Legacy); I++) {
      Policy->Slot[I] = Policy->Legacy[I];
    }
  } else if (Size == sizeof (*Policy) && ReadUnaligned32 ((UINT32 *)Data) == 2) {
    CopyMem (Policy, Data, Size);
  } else {
    return;
  }
  for (I = 0; I < ARRAY_SIZE (Policy->Slot); I++) {
    UINT64 Key = Policy->Slot[I];
    if (Key >= AllGroups && !(Key & BIT63)) {
      *Policy = Default;
      return;
    }
    for (J = 0; Key && J < I; J++) {
      if (Policy->Slot[J] == Key) {
        *Policy = Default;
        return;
      }
    }
  }
}

STATIC PATH *
Node (PATH *Path, UINT8 Type, UINT8 Sub)
{
  while (!IsDevicePathEnd (Path)) {
    if (DevicePathType (Path) == Type && DevicePathSubType (Path) == Sub) {
      return Path;
    }
    Path = NextDevicePathNode (Path);
  }
  return NULL;
}

STATIC PATH *
Canonical (PATH *Path)
{
  PATH *Hd = Node (Path, MEDIA_DEVICE_PATH, MEDIA_HARDDRIVE_DP);
  return Hd != NULL ? Hd : Path;
}

UINT32
M6Identity (PATH *Path)
{
  Path = Canonical (Path);
  return CalculateCrc32 (Path, GetDevicePathSize (Path));
}

// Like Same(), ignore the host prefix of a hard drive path and fold
// file name case. Never pin a Boot number, menu label or enumeration index.
UINT64
M6TargetKey (PATH *Path)
{
  UINT64 Hash = 14695981039346656037ULL;
  UINTN I;
  for (Path = Canonical (Path); !IsDevicePathEnd (Path); Path = NextDevicePathNode (Path)) {
    for (I = 0; I < DevicePathNodeLength (Path); I++) {
      UINT16 Value = ((UINT8 *)Path)[I];
      if (I >= sizeof (PATH) && DevicePathType (Path) == MEDIA_DEVICE_PATH &&
          DevicePathSubType (Path) == MEDIA_FILEPATH_DP && I + 1 < DevicePathNodeLength (Path)) {
        Value = CharToUpper (ReadUnaligned16 ((UINT16 *)((UINT8 *)Path + I)));
        I++;
      }
      Hash = (Hash ^ Value) * 1099511628211ULL;
    }
  }
  return Hash | BIT63;
}

// A pinned loader is reserved even if its class occurs earlier.
UINTN
M6Owner (M6_POLICY *Policy, UINT64 Key, UINTN Group)
{
  UINTN I;
  UINTN Class = MAX_UINTN;

  for (I = 0; I < ARRAY_SIZE (Policy->Slot); I++) {
    if (Policy->Slot[I] == Key) {
      return I;
    }
    if (Policy->Slot[I] == Group) {
      Class = I;
    }
  }
  return Class;
}

STATIC BOOLEAN
Same (PATH *A, PATH *B)
{
  UINTN Size;
  UINTN I;
  A = Canonical (A);
  B = Canonical (B);
  Size = GetDevicePathSize (A);
  if (Size != GetDevicePathSize (B)) {
    return FALSE;
  }
  while (!IsDevicePathEnd (A)) {
    Size = DevicePathNodeLength (A);
    if (CompareMem (A, B, sizeof (*A)) != 0) {
      return FALSE;
    }
    if (DevicePathType (A) == MEDIA_DEVICE_PATH && DevicePathSubType (A) == MEDIA_FILEPATH_DP) {
      for (I = sizeof (*A); I + 1 < Size; I += 2) {
        if (CharToUpper (ReadUnaligned16 ((UINT16 *)((UINT8 *)A + I))) !=
            CharToUpper (ReadUnaligned16 ((UINT16 *)((UINT8 *)B + I)))) {
          return FALSE;
        }
      }
    } else if (CompareMem (A, B, Size) != 0) {
      return FALSE;
    }
    A = NextDevicePathNode (A);
    B = NextDevicePathNode (B);
  }
  return TRUE;
}

STATIC UINTN
Classify (PATH *Path)
{
  if (Node (Path, MESSAGING_DEVICE_PATH, MSG_MAC_ADDR_DP) ||
      Node (Path, MESSAGING_DEVICE_PATH, MSG_URI_DP)) {
    return NetGroup;
  }
  if (Node (Path, MESSAGING_DEVICE_PATH, MSG_USB_DP) ||
      Node (Path, MESSAGING_DEVICE_PATH, MSG_USB_WWID_DP) ||
      Node (Path, MEDIA_DEVICE_PATH, MEDIA_CDROM_DP)) {
    return UsbGroup;
  }
  return DiskGroup;
}

// Check the PE signature, COFF machine, PE32+ magic and EFI application
// subsystem. The firmware loader remains responsible for full validation.
STATIC BOOLEAN
Application (EFI_FILE_PROTOCOL *Root, CHAR16 *Name)
{
  EFI_FILE_PROTOCOL *File;
  UINT8 Header[96];
  UINTN Size = 64;
  BOOLEAN Ok = FALSE;
  UINT32 Offset;

  if (EFI_ERROR (Root->Open (Root, &File, Name, EFI_FILE_MODE_READ, 0))) {
    return FALSE;
  }
  if (!EFI_ERROR (File->Read (File, &Size, Header)) && Size == 64 &&
      ReadUnaligned16 ((UINT16 *)Header) == 0x5a4d) {
    Offset = ReadUnaligned32 ((UINT32 *)(Header + 60));
    Size = sizeof (Header);
    Ok = Offset >= 64 && Offset <= SIZE_1MB &&
         !EFI_ERROR (File->SetPosition (File, Offset)) &&
         !EFI_ERROR (File->Read (File, &Size, Header)) && Size == sizeof (Header) &&
         ReadUnaligned32 ((UINT32 *)Header) == 0x4550 &&
         ReadUnaligned16 ((UINT16 *)(Header + 4)) == 0xaa64 &&
         ReadUnaligned16 ((UINT16 *)(Header + 20)) >= 70 &&
         ReadUnaligned16 ((UINT16 *)(Header + 24)) == 0x20b &&
         ReadUnaligned16 ((UINT16 *)(Header + 92)) == 10;
  }
  File->Close (File);
  return Ok;
}

STATIC VOID
Append (VIEW *View, OPTION *Source, PATH *Path, CHAR16 *Label)
{
  UINTN I;
  EFI_STATUS Status;
  if (View->Count == View->Limit) {
    return;
  }
  for (I = 0; I < View->Count; I++) {
    if (Same (View->List[I].FilePath, Path)) {
      return;
    }
  }
  Status = EfiBootManagerInitializeLoadOption (
             &View->List[View->Count],
             Source ? Source->OptionNumber : LoadOptionNumberUnassigned, LoadOptionTypeBoot,
             Source ? Source->Attributes : LOAD_OPTION_ACTIVE, Label, Path,
             Source ? Source->OptionalData : NULL, Source ? Source->OptionalDataSize : 0);
  if (!EFI_ERROR (Status)) {
    View->Count++;
  }
}

STATIC BOOLEAN
AutoCreated (OPTION *Option)
{
  STATIC CONST EFI_GUID Marker =
    { 0x8108ac4e, 0x9f11, 0x4d59, { 0x85, 0x0e, 0xe2, 0x1a, 0x52, 0x2c, 0x59, 0xb2 } };
  return Option->OptionalDataSize == sizeof (Marker) &&
         CompareMem (Option->OptionalData, &Marker, sizeof (Marker)) == 0;
}

STATIC VOID
Discover (VIEW *View, EFI_HANDLE Handle, CHAR16 *File, CHAR16 *Label)
{
  PATH *Path = FileDevicePath (Handle, File);
  UINTN I;
  if (Path == NULL) {
    return;
  }
  for (I = 0; I < View->SavedCount; I++) {
    OPTION *Opt = &View->Saved[I];
    if (Same (Opt->FilePath, Path) && !(Opt->Attributes & LOAD_OPTION_ACTIVE)) {
      FreePool (Path);
      return;
    }
  }
  Append (View, NULL, Path, Label);
  FreePool (Path);
}

STATIC VOID
Scan (VIEW *View, EFI_HANDLE Handle)
{
  PATH *Path = DevicePathFromHandle (Handle);
  EFI_PARTITION_INFO_PROTOCOL *Info;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root;
  EFI_FILE_PROTOCOL *Dir;
  EFI_FILE_INFO *Entry;
  UINTN Size;
  UINTN N;
  UINTN I;
  CHAR16 File[320];
  CHAR16 Label[300];
  STATIC CHAR16 *Names[] = { L"shimaa64.efi", L"grubaa64.efi", L"systemd-bootaa64.efi", L"refind_aa64.efi" };

  if (!Path || Classify (Path) != View->Group ||
      Node (Path, MESSAGING_DEVICE_PATH, MSG_EMMC_DP)) {
    return;
  }
  if (EFI_ERROR (gBS->HandleProtocol (Handle, &gEfiPartitionInfoProtocolGuid, (VOID **)&Info)) ||
      Info->Type != PARTITION_TYPE_GPT || !Info->System) {
    if (View->Group != UsbGroup) {
      return;
    }
  }
  if (EFI_ERROR (gBS->HandleProtocol (Handle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) ||
      EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
    return;
  }
  if (Application (Root, EFI_REMOVABLE_MEDIA_FILE_NAME)) {
    Discover (View, Handle, EFI_REMOVABLE_MEDIA_FILE_NAME, L"EFI Default");
  }
  if (!EFI_ERROR (Root->Open (Root, &Dir, L"\\EFI", EFI_FILE_MODE_READ, 0))) {
    Entry = AllocatePool (1024);
    for (N = 0; Entry && N < 512 && View->Count < View->Limit; N++) {
      Size = 1024;
      if (EFI_ERROR (Dir->Read (Dir, &Size, Entry)) || Size == 0) {
        break;
      }
      if (!(Entry->Attribute & EFI_FILE_DIRECTORY) || Entry->FileName[0] == '.' ||
          StrLen (Entry->FileName) > 255) {
        continue;
      }
      if (StrLen (Entry->FileName) == 4 && CharToUpper (Entry->FileName[0]) == 'B' &&
          CharToUpper (Entry->FileName[1]) == 'O' && CharToUpper (Entry->FileName[2]) == 'O' &&
          CharToUpper (Entry->FileName[3]) == 'T') {
        continue;
      }
      for (I = 0; I < ARRAY_SIZE (Names); I++) {
        UnicodeSPrint (File, sizeof (File), L"\\EFI\\%s\\%s", Entry->FileName, Names[I]);
        if (Application (Root, File)) {
          UnicodeSPrint (Label, sizeof (Label), L"%s (%s)", Entry->FileName, Names[I]);
          Discover (View, Handle, File, Label);
          break;
        }
      }
    }
    if (Entry) {
      FreePool (Entry);
    }
    Dir->Close (Dir);
  }
  Root->Close (Root);
}

STATIC VOID
Saved (VIEW *View, OPTION *Opt, EFI_HANDLE *Handles, UINTN Volumes)
{
  PATH *Path = Opt->FilePath;
  PATH *Fv;
  M6_NETWORK_POLICY Network;
  PATH *Base;
  PATH *Target;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root;
  UINTN I;
  UINTN Prefix;
  UINTN Size;

  if (!(Opt->Attributes & LOAD_OPTION_ACTIVE) || (Opt->Attributes & LOAD_OPTION_CATEGORY)) {
    return;
  }
  Fv = Node (Path, MEDIA_DEVICE_PATH, MEDIA_PIWG_FW_FILE_DP);
  if (Fv) {
    if (View->Group == NetGroup && DevicePathNodeLength (Fv) == sizeof (MEDIA_FW_VOL_FILEPATH_DEVICE_PATH) &&
        CompareMem (Fv + 1, &gM6NetworkBootGuid, sizeof (EFI_GUID)) == 0 &&
        !EFI_ERROR (M6GetNetworkPolicy (&Network)) && Network.Enabled) {
      Append (View, Opt, Path, Opt->Description);
    }
    return;
  }
  if (Classify (Path) == NetGroup) {
    if (View->Group == NetGroup) {
      Append (View, Opt, Path, Opt->Description);
    }
    return;
  }
  if (View->Group == NetGroup || AutoCreated (Opt)) {
    return;
  }
  // Resolve HD() short forms only against a currently present volume.
  for (I = 0; I < Volumes; I++) {
    Base = DevicePathFromHandle (Handles[I]);
    if (!Base || Classify (Base) != View->Group) {
      continue;
    }
    if (DevicePathType (Path) == MEDIA_DEVICE_PATH && DevicePathSubType (Path) == MEDIA_HARDDRIVE_DP) {
      Base = Canonical (Base);
    }
    Prefix = GetDevicePathSize (Base) - sizeof (PATH);
    if (GetDevicePathSize (Path) <= Prefix || CompareMem (Base, Path, Prefix)) {
      continue;
    }
    Target = (PATH *)((UINT8 *)Path + Prefix);
    Size = DevicePathNodeLength (Target);
    if (IsDevicePathEnd (Target)) {
      Append (View, Opt, Path, Opt->Description);
    } else if (DevicePathType (Target) == MEDIA_DEVICE_PATH &&
               DevicePathSubType (Target) == MEDIA_FILEPATH_DP &&
               Size >= 6 && !(Size & 1) &&
               ReadUnaligned16 ((UINT16 *)((UINT8 *)Target + Size - 2)) == 0 &&
               !EFI_ERROR (gBS->HandleProtocol (Handles[I], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) &&
               !EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
      if (Application (Root, (CHAR16 *)(Target + 1))) {
        Append (View, Opt, Path, Opt->Description);
      }
      Root->Close (Root);
    }
    return;
  }
}

// Insert ranked discoveries between the BootOrder entries, never reorder
// the latter. Absent identities retain their rank for later reconnection.
STATIC VOID
Interleave (VIEW *View, UINTN Start, UINTN Dynamic, M6_POLICY *Policy)
{
  UINTN I;
  UINTN J;
  UINTN K;
  UINTN Next = Start;
  OPTION Temp;
  for (I = 0; I < ARRAY_SIZE (Policy->Positions); I++) {
    M6_POSITION *P = &Policy->Positions[I];
    if (P->Group != View->Group) {
      continue;
    }
    for (J = Dynamic; J < View->Count; J++) {
      if (M6Identity (View->List[J].FilePath) == P->Id) {
        K = MIN (J, MAX (Next, Start + P->Rank));
        Temp = View->List[J];
        CopyMem (&View->List[K+1], &View->List[K], (J-K) * sizeof (Temp));
        View->List[K] = Temp;
        Dynamic++;
        Next = K+1;
        break;
      }
    }
  }
}

EFI_BOOT_MANAGER_LOAD_OPTION *
M6Inventory (M6_POLICY *Policy, UINTN Filter, UINT16 *Order, UINTN Length, UINTN *Count, UINTN Ends[AllGroups])
{
  EFI_HANDLE *Handles = NULL;
  UINTN Volumes = 0;
  UINTN I;
  UINTN J;
  UINTN Start;
  UINTN Dynamic;
  CHAR16 Name[10];
  VIEW V = {0};

  ZeroMem (Ends, AllGroups * sizeof (UINTN));
  *Count = 0;
  V.Limit = 128 + Length;
  V.List = AllocateZeroPool (V.Limit * sizeof (OPTION));
  if (!V.List) {
    return NULL;
  }
  V.Saved = AllocateZeroPool ((Length + 1) * sizeof (OPTION));
  if (!V.Saved) {
    FreePool (V.List);
    return NULL;
  }
  for (I = 0; I < Length; I++) {
    UnicodeSPrint (Name, sizeof (Name), L"Boot%04x", Order[I]);
    if (!EFI_ERROR (EfiBootManagerVariableToLoadOption (Name, &V.Saved[V.SavedCount]))) {
      V.SavedCount++;
    }
  }
  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid,
                                        NULL, &Volumes, &Handles))) {
    Volumes = 0;
  }
  for (I = DiskGroup; I < AllGroups; I++) {
    V.Group = Filter == AllGroups ? I : Filter;
    Start = V.Count;
    for (J = 0; J < V.SavedCount; J++) {
      Saved (&V, &V.Saved[J], Handles, Volumes);
    }
    Dynamic = V.Count;
    if (V.Group != NetGroup) {
      for (J = 0; J < Volumes; J++) {
        Scan (&V, Handles[J]);
      }
      Interleave (&V, Start, Dynamic, Policy);
    }
    Ends[V.Group] = V.Count;
    if (Filter != AllGroups) {
      break;
    }
  }
  if (Handles) {
    FreePool (Handles);
  }
  if (V.SavedCount) {
    EfiBootManagerFreeLoadOptions (V.Saved, V.SavedCount);
  } else {
    FreePool (V.Saved);
  }
  *Count = V.Count;
  if (!V.Count) {
    FreePool (V.List);
    return NULL;
  }
  return V.List;
}

OPTION *
M6Candidates (M6_POLICY *Policy, UINTN Filter, UINT16 *Order, UINTN Length, UINTN *Count)
{
  UINTN Ends[AllGroups];
  UINTN N;
  UINTN I;
  UINTN J;
  UINTN Group = DiskGroup;
  UINTN *Owners;
  OPTION *List;
  OPTION *Result;

  if (Filter != 0) {
    return M6Inventory (Policy, Filter, Order, Length, Count, Ends);
  }

  *Count = 0;
  List = M6Inventory (Policy, AllGroups, Order, Length, &N, Ends);
  if (!List) {
    return NULL;
  }
  Owners = AllocatePool (N * sizeof (*Owners));
  Result = AllocatePool (N * sizeof (*Result));
  if (!Owners || !Result) {
    if (Owners) { FreePool (Owners); }
    if (Result) { FreePool (Result); }
    EfiBootManagerFreeLoadOptions (List, N);
    return NULL;
  }
  for (I = 0; I < N; I++) {
    while (I >= Ends[Group]) { Group++; }
    Owners[I] = M6Owner (Policy, M6TargetKey (List[I].FilePath), Group);
    if (Owners[I] == MAX_UINTN) {
      EfiBootManagerFreeLoadOption (&List[I]);
    }
  }
  // Stable within each class. Transfer ownership of each selected option once.
  for (J = 0; J < ARRAY_SIZE (Policy->Slot); J++) {
    for (I = 0; I < N; I++) {
      if (Owners[I] == J) {
        Result[(*Count)++] = List[I];
      }
    }
  }
  FreePool (Owners);
  FreePool (List);
  if (!*Count) {
    FreePool (Result);
    return NULL;
  }
  return Result;
}

OPTION *
M6Automatic (UINTN *Count)
{
  M6_POLICY Policy;
  VOID *Raw = NULL;
  UINTN Size = 0;
  UINT16 *Order = NULL;
  OPTION *Options;

  GetVariable2 (M6_POLICY_NAME, &gM6SettingsGuid, &Raw, &Size);
  M6Decode (&Policy, Raw, Size);
  if (Raw) {
    FreePool (Raw);
  }
  Size = 0;
  GetVariable2 (L"BootOrder", &gEfiGlobalVariableGuid, (VOID **)&Order, &Size);
  Options = M6Candidates (&Policy, 0, Order, Order ? Size / sizeof (UINT16) : 0, Count);
  if (Order) {
    FreePool (Order);
  }
  return Options;
}

/** @file
  UEFI test runner and EFI return target for a private QEMU variable disk.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Guid/GlobalVariable.h>
#include <Guid/FileInfo.h>
#include <Pi/PiDxeCis.h>
#include <Pi/PiFirmwareFile.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/M6LogoLib.h>
#include <Protocol/BlockIo.h>
#include <Protocol/PartitionInfo.h>
#include <Protocol/PlatformLogo.h>
#include <Protocol/BootLogo2.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/DxeServicesLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootManagerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/FirmwareVolume2.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/M6RecoveryFdt.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/SerialIo.h>

STATIC EFI_SERIAL_IO_PROTOCOL *mSerial;
STATIC EFI_HANDLE mDevice;
STATIC EFI_HANDLE mTestVolume;
STATIC UINT16 mNetworkOption = MAX_UINT16;
extern EFI_GUID gRockchipFirmwareBootDeviceProtocolGuid;
STATIC CONST EFI_GUID mSetupFile =
  { 0x4ba14f5a, 0x91c3, 0x492c, { 0x9b, 0xeb, 0xc5, 0xf7, 0x71, 0xbc, 0x2b, 0xad } };
STATIC CONST EFI_GUID mPickerFile =
  { 0x9d18d358, 0x1882, 0x4c0c, { 0xb9, 0x60, 0xa5, 0x4e, 0x45, 0x13, 0x26, 0xde } };
STATIC CONST EFI_GUID mRecoveryFile =
  { 0x9786afad, 0xa2e8, 0x4179, { 0x8e, 0x21, 0x27, 0x92, 0x60, 0x5e, 0x4c, 0x37 } };
STATIC EFI_GUID mFixture =
  { 0x3a6da507, 0x6cb3, 0x47fa, { 0x97, 0x3c, 0xc0, 0xf4, 0xe8, 0x45, 0x48, 0x9f } };
STATIC EFI_GUID mRockchip =
  { 0x10f41c33, 0xa468, 0x42cd, { 0x85, 0xee, 0x70, 0x43, 0x21, 0x3f, 0x73, 0xa3 } };

STATIC
VOID
Report (
  IN CONST CHAR8 *Format,
  ...
  )
{
  VA_LIST Arg;
  CHAR8 Buffer[512];
  UINTN Size;

  VA_START (Arg, Format);
  AsciiVSPrint (Buffer, sizeof (Buffer), Format, Arg);
  VA_END (Arg);
  Print (L"%a", Buffer);
  if (mSerial != NULL) {
    Size = AsciiStrLen (Buffer);
    mSerial->Write (mSerial, &Size, Buffer);
  }
}

STATIC
EFI_STATUS
EFIAPI
FixtureBeginRecovery (VOID)
{
  Report ("FIXTURE RECOVERY FDT STUB BEGIN\r\n");
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
FixtureEndRecovery (VOID)
{
  Report ("FIXTURE RECOVERY FDT STUB END\r\n");
  return EFI_SUCCESS;
}

STATIC M6_RECOVERY_FDT_PROTOCOL mRecoveryFdt = { FixtureBeginRecovery, FixtureEndRecovery };

STATIC
EFI_STATUS
MountTestVolume (VOID)
{
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root;
  EFI_FILE_PROTOCOL *File;
  EFI_STATUS Status;
  UINT64 InfoBuffer[32];
  EFI_FILE_INFO *Info = (EFI_FILE_INFO *)InfoBuffer;
  UINTN Size = sizeof (InfoBuffer);
  UINTN Expected;
  VOID *Buffer;
  EFI_FIRMWARE_VOLUME2_PROTOCOL *Fv;
  VOID *Shell = NULL;
  UINT32 Authentication;

  Status = gBS->HandleProtocol (mDevice, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Fs->OpenVolume (Fs, &Root);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Root->Open (Root, &File, L"\\ACCEPT.FV", EFI_FILE_MODE_READ, 0);
  Root->Close (Root);
  if (Status == EFI_NOT_FOUND) {
    return EFI_SUCCESS;
  }

  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = File->GetInfo (File, &gEfiFileInfoGuid, &Size, Info);
  if (EFI_ERROR (Status) || Info->FileSize == 0 || Info->FileSize > SIZE_16MB) {
    File->Close (File);
    return EFI_BAD_BUFFER_SIZE;
  }

  Expected = (UINTN)Info->FileSize;
  Buffer = AllocatePages (EFI_SIZE_TO_PAGES (Expected));
  if (Buffer == NULL) {
    File->Close (File);
    return EFI_OUT_OF_RESOURCES;
  }

  Size = Expected;
  Status = File->Read (File, &Size, Buffer);
  File->Close (File);
  if (!EFI_ERROR (Status)) {
    Status = Size == Expected ? gDS->ProcessFirmwareVolume (Buffer, Size, &mTestVolume) : EFI_BAD_BUFFER_SIZE;
  }

  if (EFI_ERROR (Status)) {
    FreePages (Buffer, EFI_SIZE_TO_PAGES (Expected));
    return Status;
  }

  // Setup and Picker load from this same FV, so their normal lookup
  // selects its Shell ahead of any unrelated Shell in generic virt firmware.
  Status = gBS->HandleProtocol (mTestVolume, &gEfiFirmwareVolume2ProtocolGuid, (VOID **)&Fv);
  if (!EFI_ERROR (Status)) {
    Size = 0;
    Status = Fv->ReadSection (Fv, &gUefiShellFileGuid, EFI_SECTION_PE32, 0, &Shell, &Size, &Authentication);
    if (Shell != NULL) {
      FreePool (Shell);
    }
  }

  Report ("FIXTURE SHELL FV %r\r\n", Status);
  return Status;
}

STATIC
EFI_STATUS
MarkResourceDisk (VOID)
{
  EFI_HANDLE *Handles;
  EFI_PARTITION_INFO_PROTOCOL *Info;
  EFI_DEVICE_PATH_PROTOCOL *Path;
  EFI_DEVICE_PATH_PROTOCOL *Node;
  EFI_DEVICE_PATH_PROTOCOL *Remaining;
  EFI_HANDLE Disk;
  UINTN Count;
  EFI_STATUS Status;

  EfiBootManagerConnectAll ();
  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiPartitionInfoProtocolGuid, NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = EFI_NOT_FOUND;
  for (UINTN Index = 0; Index < Count; Index++) {
    if (EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiPartitionInfoProtocolGuid, (VOID **)&Info)) ||
        Info->Type != PARTITION_TYPE_GPT || !CompareGuid (&Info->Info.Gpt.PartitionTypeGUID, &gM6ResourcePartitionGuid)) {
      continue;
    }
    Path = DuplicateDevicePath (DevicePathFromHandle (Handles[Index]));
    if (Path == NULL) {
      Status = EFI_OUT_OF_RESOURCES;
      break;
    }
    for (Node = Path; !IsDevicePathEnd (Node); Node = NextDevicePathNode (Node)) {
      if (DevicePathType (Node) == MEDIA_DEVICE_PATH && DevicePathSubType (Node) == MEDIA_HARDDRIVE_DP) {
        SetDevicePathEndNode (Node);
        Remaining = Path;
        Status = gBS->LocateDevicePath (&gEfiBlockIoProtocolGuid, &Remaining, &Disk);
        if (!EFI_ERROR (Status) && IsDevicePathEnd (Remaining)) {
          Status = gBS->InstallMultipleProtocolInterfaces (&Disk, &gRockchipFirmwareBootDeviceProtocolGuid, NULL, NULL);
        }
        break;
      }
    }
    FreePool (Path);
    break;
  }
  FreePool (Handles);
  return Status;
}

STATIC
VOID
RemoveVirtLogoProvider (VOID)
{
  EFI_HANDLE *Handles;
  UINTN Count;
  VOID *Provider;

  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEdkiiPlatformLogoProtocolGuid, NULL, &Count, &Handles))) {
    return;
  }
  for (UINTN Index = 0; Index < Count; Index++) {
    if (!EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEdkiiPlatformLogoProtocolGuid, &Provider))) {
      gBS->UninstallProtocolInterface (Handles[Index], &gEdkiiPlatformLogoProtocolGuid, Provider);
    }
  }
  FreePool (Handles);
}

STATIC
BOOLEAN
ExerciseBootLogo (
  IN EFI_HANDLE Parent
  )
{
  EFI_DEVICE_PATH_PROTOCOL *Path;
  EFI_HANDLE Child;
  EFI_STATUS Status;
  EFI_INPUT_KEY Key;
  UINTN Index;
  EDKII_BOOT_LOGO2_PROTOCOL *BootLogo;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Bitmap;
  UINTN X;
  UINTN Y;
  UINTN W;
  UINTN H;

  Path = FileDevicePath (mDevice, L"\\LOGODXE.EFI");
  if (Path == NULL) {
    return FALSE;
  }
  Status = gBS->LoadImage (FALSE, Parent, Path, NULL, 0, &Child);
  FreePool (Path);
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  RemoveVirtLogoProvider ();
  Status = gBS->StartImage (Child, NULL, NULL);
  Report ("FIXTURE LOGO DRIVER %r\r\n", Status);
  Status = MarkResourceDisk ();
  Report ("FIXTURE RESOURCE DISK %r\r\n", Status);
  Status = M6ShowBootLogo ();
  Report ("FIXTURE SPLASH mode=%u %r\r\n", M6LogoMode (), Status);
  if (!EFI_ERROR (gBS->LocateProtocol (&gEdkiiBootLogo2ProtocolGuid, NULL, (VOID **)&BootLogo))) {
    Status = BootLogo->GetBootLogo (BootLogo, &Bitmap, &X, &Y, &W, &H);
    Report ("FIXTURE BOOT LOGO2 %r\r\n", Status);
  }
  do {
    gBS->WaitForEvent (1, &gST->ConIn->WaitForKey, &Index);
    Status = gST->ConIn->ReadKeyStroke (gST->ConIn, &Key);
  } while (Status == EFI_NOT_READY);

  M6DismissBootLogo ();
  gST->ConOut->ClearScreen (gST->ConOut);
  if (Key.ScanCode == SCAN_ESC) {
    Report ("FIXTURE BOOT INFORMATION\r\n");
  }
  return Key.ScanCode == SCAN_F12;
}

STATIC
EFI_STATUS
Seed (
  IN CHAR16 *Path,
  IN CHAR16 *Label
  )
{
  EFI_DEVICE_PATH_PROTOCOL *DevicePath;
  EFI_BOOT_MANAGER_LOAD_OPTION Option;
  EFI_STATUS Status;

  DevicePath = FileDevicePath (mDevice, Path);
  if (DevicePath == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = EfiBootManagerInitializeLoadOption (&Option, LoadOptionNumberUnassigned, LoadOptionTypeBoot,
                                              LOAD_OPTION_ACTIVE, Label, DevicePath, NULL, 0);
  FreePool (DevicePath);
  if (!EFI_ERROR (Status)) {
    Status = EfiBootManagerAddLoadOptionVariable (&Option, MAX_UINTN);
    Report ("FIXTURE NEW %s=%04x %r\r\n", Label, Option.OptionNumber, Status);
    EfiBootManagerFreeLoadOption (&Option);
  }

  return Status;
}

// Synthetic Boot#### records only. No DHCP traffic or real adapter required.
STATIC
EFI_STATUS
SeedNetworkGroups (VOID)
{
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root;
  EFI_FILE_PROTOCOL *File;
  EFI_BOOT_MANAGER_LOAD_OPTION Option;
  MAC_ADDR_DEVICE_PATH Mac;
  IPv4_DEVICE_PATH Ip;
  EFI_DEVICE_PATH_PROTOCOL *Prefix;
  EFI_DEVICE_PATH_PROTOCOL *Path;
  UINTN I;
  EFI_STATUS Status;

  Status = gBS->HandleProtocol (mDevice, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = Fs->OpenVolume (Fs, &Root);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = Root->Open (Root, &File, L"\\NETGROUP", EFI_FILE_MODE_READ, 0);
  Root->Close (Root);
  if (EFI_ERROR (Status)) {
    return Status == EFI_NOT_FOUND ? EFI_SUCCESS : Status;
  }
  File->Close (File);
  ZeroMem (&Mac, sizeof (Mac));
  Mac.Header.Type = MESSAGING_DEVICE_PATH;
  Mac.Header.SubType = MSG_MAC_ADDR_DP;
  SetDevicePathNodeLength (&Mac.Header, sizeof (Mac));
  Mac.IfType = 1;
  Mac.MacAddress.Addr[0] = 2;
  ZeroMem (&Ip, sizeof (Ip));
  Ip.Header.Type = MESSAGING_DEVICE_PATH;
  Ip.Header.SubType = MSG_IPv4_DP;
  SetDevicePathNodeLength (&Ip.Header, sizeof (Ip));
  for (I = 0; I < 4; I++) {
    Mac.MacAddress.Addr[5] = (UINT8)(1 + I % 2);
    Ip.RemotePort = I < 2 ? 69 : 80;
    Prefix = AppendDevicePathNode (NULL, &Mac.Header);
    if (Prefix == NULL) {
      return EFI_OUT_OF_RESOURCES;
    }
    Path = AppendDevicePathNode (Prefix, &Ip.Header);
    FreePool (Prefix);
    if (Path == NULL) {
      return EFI_OUT_OF_RESOURCES;
    }
    Status = EfiBootManagerInitializeLoadOption (&Option, LoadOptionNumberUnassigned, LoadOptionTypeBoot,
                                                LOAD_OPTION_ACTIVE,
                                                I == 0 ? L"UEFI PXEv4 (MAC:020000000001)" :
                                                I == 1 ? L"UEFI PXEv4 (MAC:020000000002)" : L"Custom method",
                                                Path, NULL, 0);
    FreePool (Path);
    if (EFI_ERROR (Status)) {
      return Status;
    }
    Status = EfiBootManagerAddLoadOptionVariable (&Option, MAX_UINTN);
    EfiBootManagerFreeLoadOption (&Option);
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }
  return EFI_SUCCESS;
}

STATIC
VOID
PrepareNetworkFixture (VOID)
{
  STATIC EFI_GUID TlsCaGuid =
    { 0xfd2340d0, 0x3dab, 0x4349, { 0xa6, 0xc7, 0x3b, 0x4f, 0x12, 0xb4, 0x8e, 0xae } };
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root;
  EFI_FILE_PROTOCOL *File;
  EFI_DEVICE_PATH_PROTOCOL *Path;
  EFI_BOOT_MANAGER_LOAD_OPTION Option;
  EFI_BOOT_MANAGER_LOAD_OPTION *Options;
  UINTN Count;
  EFI_STATUS Status;
  UINT8 Ca[4096];
  UINTN Bytes = sizeof (Ca);

  if (EFI_ERROR (gBS->HandleProtocol (mDevice, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) ||
      EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
    return;
  }
  Status = Root->Open (Root, &File, L"\\NETTEST", EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status)) {
    Root->Close (Root);
    return;
  }
  File->Close (File);

  Status = Root->Open (Root, &File, L"\\TLSCA.ESL", EFI_FILE_MODE_READ, 0);
  if (!EFI_ERROR (Status)) {
    Status = File->Read (File, &Bytes, Ca);
    File->Close (File);
    if (!EFI_ERROR (Status) && Bytes > 0 && Bytes < sizeof (Ca)) {
      Status = gRT->SetVariable (L"TlsCaCertificate", &TlsCaGuid,
                                 EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
                                 Bytes, Ca);
      Report ("FIXTURE TLS ROOT %r\r\n", Status);
    }
  }
  Root->Close (Root);

  Status = GetFileDevicePathFromAnyFv (&gM6NetworkBootGuid, EFI_SECTION_PE32, 0, &Path);
  if (EFI_ERROR (Status)) {
    Report ("FIXTURE NETWORK FV %r\r\n", Status);
    return;
  }
  Status = EfiBootManagerInitializeLoadOption (&Option, LoadOptionNumberUnassigned, LoadOptionTypeBoot,
                                              LOAD_OPTION_ACTIVE, L"iPXE Network Boot", Path, NULL, 0);
  FreePool (Path);
  if (EFI_ERROR (Status)) {
    return;
  }
  Options = EfiBootManagerGetLoadOptions (&Count, LoadOptionTypeBoot);
  INTN Index = EfiBootManagerFindLoadOption (&Option, Options, Count);
  if (Index < 0) {
    Status = EfiBootManagerAddLoadOptionVariable (&Option, MAX_UINTN);
  } else {
    Option.OptionNumber = Options[Index].OptionNumber;
  }
  EfiBootManagerFreeLoadOptions (Options, Count);
  Report ("FIXTURE NETWORK OPTION %04x %r\r\n", Option.OptionNumber, Status);
  if (!EFI_ERROR (Status)) {
    mNetworkOption = (UINT16)Option.OptionNumber;
  }
  EfiBootManagerFreeLoadOption (&Option);
}

STATIC
VOID
DispatchNetworkOption (
  IN BOOLEAN OneTime
  )
{
  EFI_BOOT_MANAGER_LOAD_OPTION *Options;
  UINTN Count;
  UINT16 Next;
  UINTN Size = sizeof (Next);
  EFI_STATUS Status;

  if (mNetworkOption == MAX_UINT16) {
    return;
  }
  if (OneTime) {
    Status = gRT->GetVariable (L"BootNext", &gEfiGlobalVariableGuid, NULL, &Size, &Next);
    if (EFI_ERROR (Status) || Next != mNetworkOption) {
      Report ("FIXTURE BOOTNEXT unavailable\r\n");
      return;
    }
    // The test FV is mounted by this app, after virt's generic BDS ran.
    // Consume the one-time variable while the same EFI boot option is reachable.
    Status = gRT->SetVariable (L"BootNext", &gEfiGlobalVariableGuid, 0, 0, NULL);
    if (EFI_ERROR (Status)) {
      Report ("FIXTURE BOOTNEXT consume %r\r\n", Status);
      return;
    }
  }

  Options = EfiBootManagerGetLoadOptions (&Count, LoadOptionTypeBoot);
  for (UINTN Index = 0; Index < Count; Index++) {
    if (!OneTime && (Options[Index].Attributes & (LOAD_OPTION_ACTIVE | LOAD_OPTION_CATEGORY)) != LOAD_OPTION_ACTIVE) {
      continue;
    }
    if (Options[Index].OptionNumber == mNetworkOption) {
      Report ("FIXTURE DISPATCH %a %04x\r\n", OneTime ? "BootNext" : "BootOrder", mNetworkOption);
      EfiBootManagerBoot (&Options[Index]);
      Report ("FIXTURE NETWORK RETURN %r\r\n", Options[Index].Status);
      break;
    }
    if (!OneTime) {
      Report ("FIXTURE first active BootOrder entry is %04x\r\n", Options[Index].OptionNumber);
      break;
    }
  }
  EfiBootManagerFreeLoadOptions (Options, Count);
}

STATIC
VOID
ReportState (VOID)
{
  UINT16 Timeout = MAX_UINT16;
  UINT16 Next = MAX_UINT16;
  UINT32 Fdt = 0;
  UINTN Size;
  UINT16 *Order = NULL;
  CHAR8 OrderText[200];
  UINTN Offset = 0;

  Size = sizeof (Timeout);
  gRT->GetVariable (L"Timeout", &gEfiGlobalVariableGuid, NULL, &Size, &Timeout);
  Size = sizeof (Next);
  gRT->GetVariable (L"BootNext", &gEfiGlobalVariableGuid, NULL, &Size, &Next);
  Size = sizeof (Fdt);
  gRT->GetVariable (L"FdtCompatMode", &mRockchip, NULL, &Size, &Fdt);
  Size = 0;
  GetVariable2 (L"BootOrder", &gEfiGlobalVariableGuid, (VOID **)&Order, &Size);
  OrderText[0] = 0;
  for (UINTN Index = 0; Index < Size / sizeof (UINT16) && Offset < sizeof (OrderText) - 6; Index++) {
    Offset += AsciiSPrint (OrderText + Offset, sizeof (OrderText) - Offset, "%04x,", Order[Index]);
  }

  if (Order != NULL) {
    FreePool (Order);
  }

  Report ("FIXTURE STATE timeout=%u fdt=%u next=%04x order=%a\r\n", Timeout, Fdt, Next, OrderText);
}

STATIC
VOID
Launch (
  IN EFI_HANDLE ImageHandle,
  IN CHAR16 *Name
  )
{
  EFI_DEVICE_PATH_PROTOCOL *Path;
  EFI_HANDLE Child;
  EFI_STATUS Status;

  if (mTestVolume != NULL) {
    MEDIA_FW_VOL_FILEPATH_DEVICE_PATH File;

    File.Header.Type = MEDIA_DEVICE_PATH;
    File.Header.SubType = MEDIA_PIWG_FW_FILE_DP;
    SetDevicePathNodeLength (&File.Header, sizeof (File));
    File.FvFileName = StrCmp (Name, L"\\PICKER.EFI") == 0 ? mPickerFile : mSetupFile;
    if (StrCmp (Name, L"\\RECOVERY.EFI") == 0) {
      File.FvFileName = mRecoveryFile;
    }
    Path = AppendDevicePathNode (DevicePathFromHandle (mTestVolume), &File.Header);
  } else {
    Path = FileDevicePath (mDevice, Name);
  }
  if (Path == NULL) {
    return;
  }

  Status = gBS->LoadImage (FALSE, ImageHandle, Path, NULL, 0, &Child);
  FreePool (Path);
  if (!EFI_ERROR (Status)) {
    Status = gBS->StartImage (Child, NULL, NULL);
  }

  Report ("FIXTURE CHILD %r\r\n", Status);
}

STATIC
VOID
SetRows (
  IN UINTN Wanted
  )
{
  UINTN Columns;
  UINTN Rows;

  for (UINTN Mode = 0; Mode < (UINTN)gST->ConOut->Mode->MaxMode; Mode++) {
    if (!EFI_ERROR (gST->ConOut->QueryMode (gST->ConOut, Mode, &Columns, &Rows)) &&
        Columns == 80 && Rows == Wanted && !EFI_ERROR (gST->ConOut->SetMode (gST->ConOut, Mode))) {
      Report ("FIXTURE MODE %ux%u\r\n", Columns, Rows);
      return;
    }
  }

  Report ("FIXTURE MODE UNAVAILABLE %u\r\n", Wanted);
}

EFI_STATUS
EFIAPI
FixtureEntry (
  IN EFI_HANDLE ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_LOADED_IMAGE_PROTOCOL *Loaded;
  EFI_STATUS Status;
  CHAR16 *Path;
  EFI_INPUT_KEY Key;
  UINTN Index;
  UINTN Size;
  UINT8 Seeded;
  CHAR16 *App;
  EFI_HANDLE RecoveryHandle = NULL;

  Status = gBS->HandleProtocol (ImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&Loaded);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  gBS->LocateProtocol (&gEfiSerialIoProtocolGuid, NULL, (VOID **)&mSerial);
  Path = ConvertDevicePathToText (Loaded->FilePath, FALSE, FALSE);
  if (Path != NULL) {
    if (StrStr (Path, L"TARGET") != NULL) {
      Report ("FIXTURE TARGET ENTERED %s\r\n", Path);
      // A target reached inside the running test fixture returns to the picker.
      // A target reached at the next firmware boot continues into the verifier.
      Size = sizeof (Seeded);
      if (!EFI_ERROR (gRT->GetVariable (L"FixtureSession", &mFixture, NULL, &Size, &Seeded))) {
        FreePool (Path);
        return EFI_SUCCESS;
      }
    }

    FreePool (Path);
  }

  mDevice = Loaded->DeviceHandle;
  Status = MountTestVolume ();
  if (EFI_ERROR (Status)) {
    Report ("FIXTURE SHELL MOUNT %r\r\n", Status);
    return Status;
  }

  Size = sizeof (Seeded);
  if (EFI_ERROR (gRT->GetVariable (L"Phase2AFixture", &mFixture, NULL, &Size, &Seeded))) {
    Status = Seed (L"\\TARGETA.EFI", L"Fixture disk A");
    if (!EFI_ERROR (Status)) {
      Status = Seed (L"\\TARGETB.EFI", L"Fixture disk B");
    }

    if (EFI_ERROR (Status)) {
      return Status;
    }

    Status = SeedNetworkGroups ();
    if (EFI_ERROR (Status)) {
      return Status;
    }
    Seeded = 1;
    gRT->SetVariable (L"Phase2AFixture", &mFixture, EFI_VARIABLE_NON_VOLATILE |
                      EFI_VARIABLE_BOOTSERVICE_ACCESS, sizeof (Seeded), &Seeded);
  }

  PrepareNetworkFixture ();
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &RecoveryHandle,
                  &gM6RecoveryFdtProtocolGuid,
                  &mRecoveryFdt,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Seeded = 1;
  gRT->SetVariable (L"FixtureSession", &mFixture, EFI_VARIABLE_BOOTSERVICE_ACCESS,
                    sizeof (Seeded), &Seeded);
  SetRows (25);
  ReportState ();
  App = ExerciseBootLogo (ImageHandle) ? L"\\PICKER.EFI" : L"\\SETUP.EFI";
  for (;;) {
    Launch (ImageHandle, App);
    ReportState ();
    Report ("FIXTURE READY: Enter=Setup F12=Picker F11=Recovery 5=80x50\r\n");
    do {
      gBS->WaitForEvent (1, &gST->ConIn->WaitForKey, &Index);
      Status = gST->ConIn->ReadKeyStroke (gST->ConIn, &Key);
    } while (Status == EFI_NOT_READY);

    if (Key.UnicodeChar == L'n' || Key.UnicodeChar == L'b') {
      DispatchNetworkOption (Key.UnicodeChar == L'n');
      ReportState ();
    }

    App = Key.ScanCode == SCAN_F12 ? L"\\PICKER.EFI" : L"\\SETUP.EFI";
    if (Key.ScanCode == SCAN_F11) {
      App = L"\\RECOVERY.EFI";
    }
    if (Key.UnicodeChar == L'5') {
      SetRows (50);
    }
  }
}

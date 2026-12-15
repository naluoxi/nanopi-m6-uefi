/** @file
  NanoPi text setup and boot picker.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef NANOPI_SETUP_H_
#define NANOPI_SETUP_H_

#include <Uefi.h>
#include <M6Settings.h>
#include "Policy.h"
#include <Library/M6LogoLib.h>
#include <Guid/GlobalVariable.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootManagerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/SimpleTextInEx.h>

#define SETUP_ATTR  (EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS)
#define SETUP_NAME  L"NanoPi M6 UEFI Setup Utility"
#define MAIN_VALUE_COUNT 12
#define RTC_EDIT_DATE BIT0
#define RTC_EDIT_TIME BIT1

typedef struct {
  UINTN                              Columns;
  UINTN                              Rows;
  VOID                               *Display;
  UINT32                             *Frame;
  UINT32                             *Previous;
  INT32                              OriginalMode;
  EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL   *InputEx;
  CHAR16                             *Line;
} SETUP_CONSOLE;

typedef enum {
  SettingTimeout,
  SettingFdt,
  SettingTable,
  SettingOrder,
  SettingNext,
  SettingCpu,
  SettingDevices,
  SettingLogo,
  SettingNetwork,
  SettingNativeNetwork,
  SettingPriority,
  SettingCompatibility,
  SettingCount
} SETTING_ID;

typedef struct {
  CONST CHAR16   *Name;
  CONST EFI_GUID *Guid;
  UINTN          Size;
  VOID           *Original;
  UINTN          PendingSize;
  VOID           *Pending;
  UINT32         Attributes;
} SETTING;

typedef struct {
  SETUP_CONSOLE Console;
  SETTING       Settings[SettingCount];
  EFI_TIME      RtcPending;
  UINT8         RtcEdits;
  BOOLEAN       Exit;
  BOOLEAN       MustResetForBootNext;
} SETUP;

typedef enum {
  PickManage,
  PickDirect,
  PickNext
} PICK_MODE;

EFI_STATUS ResizeText (SETUP_CONSOLE *Console, UINTN Columns, UINTN Rows, UINTN Mode);
EFI_STATUS InitDisplay (SETUP_CONSOLE *Console);
VOID CloseDisplay (SETUP_CONSOLE *Console);
VOID Present (SETUP_CONSOLE *Console);
VOID Invalidate (SETUP_CONSOLE *Console);
VOID Zoom (SETUP_CONSOLE *Console);
UINTN Choose (SETUP_CONSOLE *Console, CONST CHAR16 *Title, CONST CHAR16 *CONST *Items, UINTN Count, UINTN Current);
EFI_STATUS ConsoleOpen (OUT SETUP_CONSOLE *Console);
VOID ToggleConsoleMode (IN OUT SETUP_CONSOLE *Console);
VOID DrawLine (IN SETUP_CONSOLE *Console, IN UINTN Row, IN UINTN Col, IN UINTN Width, IN UINTN Attr, IN CONST CHAR16 *Text);
VOID DrawFrame (IN SETUP_CONSOLE *Console, IN CONST CHAR16 *Title, IN CONST CHAR16 *Footer);
VOID DrawRule (IN SETUP_CONSOLE *Console, IN UINTN Row, IN UINTN Divider);
UINTN DrawWrapped (IN SETUP_CONSOLE *Console, IN UINTN Row, IN UINTN Col, IN UINTN Width, IN UINTN Rows, IN CONST CHAR16 *Text, IN UINTN Skip);
EFI_INPUT_KEY ReadKey (IN SETUP_CONSOLE *Console);
BOOLEAN Confirm (IN SETUP_CONSOLE *Console, IN CONST CHAR16 *Title, IN CONST CHAR16 *Text);
VOID Message (IN SETUP_CONSOLE *Console, IN CONST CHAR16 *Title, IN CONST CHAR16 *Text);
VOID StatusMessage (IN SETUP_CONSOLE *Console, IN CONST CHAR16 *Title, IN EFI_STATUS Status);
BOOLEAN EditText (IN SETUP_CONSOLE *Console, IN CONST CHAR16 *Title, IN OUT CHAR16 *Text, IN UINTN Capacity);
UINTN PickList (IN SETUP_CONSOLE *Console, IN CONST CHAR16 *Title, IN CONST CHAR16 *CONST *Items, IN UINTN Count);

UINTN PickListAt (IN SETUP_CONSOLE *Console, IN CONST CHAR16 *Title, IN CONST CHAR16 *Context OPTIONAL, IN CONST CHAR16 *CONST *Items, IN UINTN Count, UINTN *Cursor OPTIONAL);
VOID MoveSelection (IN OUT UINTN *Selected, IN OUT UINTN *First, IN UINTN Count, IN UINTN Visible, IN UINT16 ScanCode);

EFI_STATUS SettingsOpen (IN OUT SETUP *Setup);
VOID SettingsClose (IN OUT SETUP *Setup);
EFI_STATUS PendingSet (IN OUT SETTING *Item, IN UINTN Size, IN CONST VOID *Value OPTIONAL);
UINT32 SettingNumber (IN SETUP *Setup, IN SETTING_ID Id);
BOOLEAN SettingChanged (IN CONST SETTING *Item);
BOOLEAN SettingsChanged (IN SETUP *Setup);
EFI_STATUS SettingsSave (IN OUT SETUP *Setup);
EFI_STATUS SettingsDiscard (IN OUT SETUP *Setup);
EFI_STATUS SettingsDefaults (IN OUT SETUP *Setup);

VOID Priorities (SETUP *Setup, UINTN Group);
BOOLEAN OneTimeLabel (EFI_BOOT_MANAGER_LOAD_OPTION *List, UINTN Count, UINTN Index, CHAR16 *Label, UINTN Size);
VOID OneTimeBoot (SETUP *Setup, EFI_BOOT_MANAGER_LOAD_OPTION *List, UINTN Count, UINTN Index);
VOID BootNow (SETUP *Setup, EFI_BOOT_MANAGER_LOAD_OPTION *Option);
VOID BootItems (IN OUT SETUP *Setup, IN PICK_MODE Mode);
VOID ShowStorage (IN OUT SETUP *Setup);
typedef struct {
  EFI_DEVICE_PATH_PROTOCOL *Path;
  CHAR16                   *Label;
} BOOT_MEDIA;

VOID ShowBootDetails (SETUP_CONSOLE *, CONST EFI_BOOT_MANAGER_LOAD_OPTION *, EFI_DEVICE_PATH_PROTOCOL *, CONST CHAR16 *);
VOID LoaderName (EFI_BOOT_MANAGER_LOAD_OPTION *List, UINTN Count, UINTN Index,
                 CHAR16 *Text, UINTN Size, BOOLEAN Picker);
VOID CandidateLabel (EFI_DEVICE_PATH_PROTOCOL *Path, CHAR16 *Device, UINTN Size);
VOID NvmeModel (EFI_DEVICE_PATH_PROTOCOL *Path, CHAR16 *Base, UINTN Capacity);
VOID DescribeDevice (IN EFI_DEVICE_PATH_PROTOCOL *Path OPTIONAL, IN EFI_FILE_PROTOCOL *Root OPTIONAL, OUT CHAR16 *Label, IN UINTN LabelSize);
EFI_STATUS GetShellPath (OUT EFI_DEVICE_PATH_PROTOCOL **Path);
EFI_STATUS DiscoverBootMedia (OUT BOOT_MEDIA **Media, OUT UINTN *Count);
VOID FreeBootMedia (IN BOOT_MEDIA *Media OPTIONAL, IN UINTN Count);
typedef BOOLEAN (*SETUP_FILE_ACTION) (SETUP *, EFI_HANDLE, EFI_FILE_PROTOCOL *, CHAR16 *, VOID *);
VOID BrowseFiles (IN OUT SETUP *Setup, IN CONST CHAR16 *Extension, IN CONST CHAR16 *Title,
                  IN BOOLEAN OfferFallback, IN SETUP_FILE_ACTION Action, IN VOID *Context);
VOID ProfileManager (SETUP *Setup);
VOID LogoManager (IN OUT SETUP *Setup);
VOID BrowseEfi (IN OUT SETUP *Setup, IN BOOLEAN Create);
VOID BootPath (IN OUT SETUP *Setup, IN EFI_DEVICE_PATH_PROTOCOL *Path, IN CONST CHAR16 *Label, IN BOOLEAN Create);
VOID NetworkMenu (IN OUT SETUP *Setup);
BOOLEAN NetworkBootEnabled (VOID);
VOID StartNetworkBoot (IN OUT SETUP *Setup);
VOID StartRecovery (IN OUT SETUP *Setup);
VOID StartShell (IN OUT SETUP *Setup);
EFI_STATUS ReadSetupTime (OUT EFI_TIME *Time);
VOID EditSetupTime (IN OUT SETUP *Setup, IN BOOLEAN Date);
EFI_STATUS SaveSetupTime (IN OUT SETUP *Setup);
VOID CpuInventory (IN OUT SETUP *Setup);
VOID CpuSelect (IN OUT SETUP *Setup, IN UINTN Cluster);
VOID FormatCpuSetting (IN SETUP *Setup, IN UINTN Cluster, OUT CHAR16 *Value);
VOID DeviceSelect (IN OUT SETUP *Setup, IN UINT32 Feature);
VOID FormatDeviceSetting (IN SETUP *Setup, IN UINT32 Feature, OUT CHAR16 *Value);
VOID VirtualizationValue (IN UINTN Field, OUT CHAR16 *Value);

VOID
MainValues (IN SETUP *Setup, OUT CHAR16 Values[][100]);
CONST CHAR16 *FdtLabel (IN UINT32 Mode);
CONST CHAR16 *TableLabel (IN UINT32 Mode);

VOID UpdateFirmware (SETUP *Setup);

#endif

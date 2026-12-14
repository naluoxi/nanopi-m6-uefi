/** @file Translate portable settings to a single staged Setup change.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Profile.h"
#include <Guid/NetworkStackConfigFormSet.h>
#include <Library/PcdLib.h>

STATIC
VOID
NativeStack (SETUP *S, NETWORK_STACK_CONFIG_VARSTORE_DATA *Out)
{
  NETWORK_STACK_CONFIG_VARSTORE_DATA Default = {
    FixedPcdGetBool (PcdNetworkStackEnabledDefault),
    FixedPcdGetBool (PcdNetworkStackIpv4EnabledDefault),
    FixedPcdGetBool (PcdNetworkStackIpv6EnabledDefault),
    FixedPcdGetBool (PcdNetworkStackPxeBootEnabledDefault),
    FixedPcdGetBool (PcdNetworkStackHttpBootEnabledDefault)
  };
  SETTING *Item = &S->Settings[SettingNativeNetwork];
  *Out = Default;
  if (Item->PendingSize == sizeof (*Out)) {
    CopyMem (Out, Item->Pending, sizeof (*Out));
  }
}

EFI_STATUS
ProfileCapture (SETUP *S, PROFILE *P)
{
  M6_POLICY Policy;
  NETWORK_STACK_CONFIG_VARSTORE_DATA Native;
  SETTING *Item;
  UINT32 Bits = SettingNumber (S, SettingDevices);
  UINT32 *V = P->Value;
  ZeroMem (P, sizeof (*P));
  P->Private = TRUE;
  UnicodeSPrint (P->Build, sizeof (P->Build), L"%s", PcdGetPtr (PcdFirmwareVersionString));
  if (!P->Build[0]) {
    StrCpyS (P->Build, ARRAY_SIZE (P->Build), L"Unknown");
  }
  V[Seconds] = SettingNumber (S, SettingTimeout);
  V[Fdt] = SettingNumber (S, SettingFdt);
  V[Tables] = SettingNumber (S, SettingTable);
  V[Splash] = SettingNumber (S, SettingLogo);
  V[Usb] = Bits & (M6_USB_HOST | M6_USB_OTG);
  V[GpuOff] = !!(Bits & M6_GPU_DISABLED);
  V[NpuOff] = !!(Bits & M6_NPU_DISABLED);
  V[Visible] = !!(Bits & M6_EMMC_VISIBLE);
  V[NativeKms] = !!(Bits & M6_NATIVE_KMS);
  Item = &S->Settings[SettingCpu];
  if (Item->PendingSize == sizeof (M6_CPU_POLICY)) {
    CopyMem (&V[CpuL], Item->Pending, sizeof (M6_CPU_POLICY));
  }
  Item = &S->Settings[SettingCompatibility];
  V[Compat] = !Item->PendingSize || (Item->PendingSize == 1 && *(UINT8 *)Item->Pending == 1);
  NativeStack (S, &Native);
  V[Stack] = Native.Enabled;
  Item = &S->Settings[SettingNetwork];
  if (!M6NetworkDecode (Item->Pending, Item->PendingSize, &P->Net)) {
    return EFI_COMPROMISED_DATA;
  }
  V[Ipxe] = P->Net.Enabled;
  V[Method] = P->Net.BootMode;
  V[WaitSeconds] = P->Net.Timeout;
  Item = &S->Settings[SettingPriority];
  M6Decode (&Policy, Item->Pending, Item->PendingSize);
  for (UINTN I = 0; I < ARRAY_SIZE (Policy.Slot); I++) {
    UINT64 Group = Policy.Slot[I];
    if (Group && Group < AllGroups) {
      V[DiskRank + Group - 1] = (UINT32)I + 1;
    }
  }
  return EFI_SUCCESS;
}

STATIC
BOOLEAN
Supported (UINTN Index, UINT32 Rate)
{
  M6_CPU_INFO_PROTOCOL *Cpu;
  M6_CLUSTER Info = { 0 };
  if (Rate == M6_CPU_DEFAULT) {
    return TRUE;
  }
  if (EFI_ERROR (gBS->LocateProtocol (&gM6CpuInfoProtocolGuid, NULL, (VOID **)&Cpu)) ||
      EFI_ERROR (Cpu->ReadCluster (Index, &Info)) || Info.Count == 0 ||
      Info.Count > ARRAY_SIZE (Info.Rates)) {
    return FALSE;
  }
  for (UINTN I = 0; I < Info.Count; I++) {
    if (Rate <= M6_CPU_MAXIMUM || Info.Rates[I] == Rate) {
      return TRUE;
    }
  }
  return FALSE;
}

STATIC
VOID
Describe (UINTN Id, UINT32 X, CHAR16 *Out)
{
  STATIC CONST CHAR16 *CONST Cpu[] = { L"Default", L"Saving", L"Performance" };
  STATIC CONST CHAR16 *CONST Role[] = { L"Tree", L"Host", L"OTG" };
  STATIC CONST CHAR16 *CONST Logo[] = { L"Built-in", L"Custom", L"Off" };
  STATIC CONST CHAR16 *CONST Mode[] = { L"Auto", L"URL", L"Shell" };
  CONST CHAR16 *Text = NULL;
  switch (Id) {
    case Fdt: Text = FdtLabel (X); break;
    case Tables: Text = TableLabel (X); break;
    case CpuL: case CpuB0: case CpuB1:
      if (X < ARRAY_SIZE (Cpu)) { Text = Cpu[X]; }
      break;
    case Usb: if (X < ARRAY_SIZE (Role)) { Text = Role[X]; } break;
    case Splash: if (X < ARRAY_SIZE (Logo)) { Text = Logo[X]; } break;
    case Method: if (X < ARRAY_SIZE (Mode)) { Text = Mode[X]; } break;
    case Visible: Text = X ? L"Visible" : L"Hidden"; break;
    case NativeKms: Text = X ? L"Native" : L"Fixed GOP"; break;
    case GpuOff: case NpuOff: Text = X ? L"Off" : L"On"; break;
    case Compat: case Stack: case Ipxe: Text = X ? L"On" : L"Off"; break;
    case DiskRank: case UsbRank: case NetRank:
      if (!X) { Text = L"Disabled"; }
      break;
    default: break;
  }
  if (Text) {
    StrCpyS (Out, 20, Text);
  } else {
    UnicodeSPrint (Out, 40, Id >= CpuL && Id <= CpuB1 ? L"%u MHz" : L"%u", X);
  }
}

EFI_STATUS
ProfileApply (SETUP *S, PROFILE *P)
{
  STATIC CONST CHAR16 *CONST Fields[] = {
    L"", L"Timeout (s)", L"FDT", L"Tables", L"CPU Little", L"CPU Big 0", L"CPU Big 1",
    L"USB", L"GPU", L"NPU", L"eMMC", L"HDMI", L"Logo", L"Boot RAM writes",
    L"Network stack", L"iPXE", L"Boot method", L"Net timeout (s)",
    L"Disk slot", L"USB slot", L"Network slot"
  };
  PROFILE Old;
  EFI_STATUS Status = ProfileCapture (S, &Old);
  SETTING Temp[SettingCount] = { 0 };
  M6_POLICY Policy;
  NETWORK_STACK_CONFIG_VARSTORE_DATA Native;
  UINT32 *V = P->Value;
  M6_NETWORK_POLICY Net = P->Private ? P->Net : Old.Net;
  CHAR16 Text[1600], Left[20], Right[20];
  UINTN Used;
  BOOLEAN Changed = FALSE;
  if (EFI_ERROR (Status)) {
    return Status;
  }
  for (UINTN I = 0; I < M6_CLUSTER_COUNT; I++) {
    if (!Supported (I, V[CpuL + I])) {
      Message (&S->Console, L"Profile unavailable", L"CPU clock outside verified firmware range.");
      return EFI_ABORTED;
    }
  }
  Net.Enabled = (UINT8)V[Ipxe];
  Net.BootMode = (UINT16)V[Method];
  Net.Timeout = (UINT8)V[WaitSeconds];
  if (Net.Enabled && !M6NetworkConfigured (&Net)) {
    Message (&S->Console, L"Incomplete network settings", L"Check the target URL and IPv4 settings first.");
    return EFI_ABORTED;
  }
  SETTING *Item = &S->Settings[SettingPriority];
  M6Decode (&Policy, Item->Pending, Item->PendingSize);
  for (UINTN I = 0; I < ARRAY_SIZE (Policy.Slot); I++) {
    if (Policy.Slot[I] < AllGroups) {
      Policy.Slot[I] = 0;
    }
  }
  for (UINTN I = DiskRank; I <= NetRank; I++) {
    if (V[I]) {
      if (Policy.Slot[V[I] - 1]) {
        Message (&S->Console, L"Boot priority conflict", L"A fixed loader occupies a requested slot.");
        return EFI_ABORTED;
      }
      Policy.Slot[V[I] - 1] = I - DiskRank + 1;
    }
  }
  Used = UnicodeSPrint (Text, sizeof (Text), L"%s\nSource: %s\n", P->Name, P->Build);
  for (UINTN I = 1; I < FieldEnd; I++) {
    if (V[I] != Old.Value[I]) {
      Describe (I, Old.Value[I], Left);
      Describe (I, V[I], Right);
      Used += UnicodeSPrint (Text + Used, sizeof (Text) - Used * 2, L"\n%-16s %s -> %s", Fields[I], Left, Right);
      Changed = TRUE;
    }
  }
  if (P->Private && Net.StaticIpv4 != Old.Net.StaticIpv4) {
    StrCatS (Text, ARRAY_SIZE (Text), Net.StaticIpv4 ? L"\nIPv4: DHCP -> Static" : L"\nIPv4: Static -> DHCP");
    Changed = TRUE;
  }
  if (P->Private) {
    CONST UINT8 *From[] = { Old.Net.Address, Old.Net.Mask, Old.Net.Gateway, Old.Net.Dns };
    CONST UINT8 *To[] = { Net.Address, Net.Mask, Net.Gateway, Net.Dns };
    CONST CHAR16 *Title[] = { L"IP", L"Mask", L"Gateway", L"DNS" };
    for (UINTN I = 0; I < ARRAY_SIZE (From); I++) {
      CONST UINT8 *A = From[I], *B = To[I];
      if (CompareMem (A, B, 4)) {
        Used = StrLen (Text);
        UnicodeSPrint (Text + Used, sizeof (Text) - Used * 2, L"\n%s  %u.%u.%u.%u -> %u.%u.%u.%u",
                       Title[I], A[0], A[1], A[2], A[3], B[0], B[1], B[2], B[3]);
        Changed = TRUE;
      }
    }
  }
  if (P->Private && StrCmp (Net.Url, Old.Net.Url)) {
    CHAR16 Url[M6_URL_CAPACITY];
    StrCpyS (Url, ARRAY_SIZE (Url), Net.Url);
    CHAR16 *Query = StrStr (Url, L"?");
    if (Query) { *Query = 0; }
    StrCatS (Text, ARRAY_SIZE (Text), L"\nNew iPXE URL: ");
    StrCatS (Text, ARRAY_SIZE (Text), Url[0] ? Url : L"(cleared)");
    if (Query) { StrCatS (Text, ARRAY_SIZE (Text), L"?[hidden]"); }
    Changed = TRUE;
  }
  if (!Changed) {
    StrCatS (Text, ARRAY_SIZE (Text), L"\nNo changes.");
    Message (&S->Console, L"Profile Preview", Text);
    return EFI_SUCCESS;
  }
  if (V[Splash] == M6_LOGO_CUSTOM) {
    VOID *Data = NULL;
    UINTN Size, W, H;
    Status = M6ReadLogo (&Data, &Size);
    if (!EFI_ERROR (Status)) {
      Status = M6InspectBmp (Data, Size, &W, &H);
      FreePool (Data);
    }
    if (EFI_ERROR (Status)) {
      Message (&S->Console, L"Missing custom logo", L"Install a valid custom BMP before applying.");
      return EFI_ABORTED;
    }
  }
  if (!P->Private) {
    StrCatS (Text, ARRAY_SIZE (Text), L"\nLocal address settings and URL retained.");
  }
  StrCatS (Text, ARRAY_SIZE (Text), L"\n\nStage these changes? F10 saves them.");
  if (!Confirm (&S->Console, L"Apply Profile", Text)) {
    return EFI_ABORTED;
  }

  // Prepare every allocation before replacing any existing pending buffer.
  UINT16 Delay = (UINT16)V[Seconds];
  UINT8 Flag = (UINT8)V[Compat];
  UINT32 Devices = V[Usb] | (V[GpuOff] ? M6_GPU_DISABLED : 0) | (V[NpuOff] ? M6_NPU_DISABLED : 0) |
                   (V[Visible] ? M6_EMMC_VISIBLE : 0) | (V[NativeKms] ? M6_NATIVE_KMS : 0);
  NativeStack (S, &Native);
  Native.Enabled = (UINT8)V[Stack];
  struct { SETTING_ID Id; UINTN First; UINTN Last; VOID *Value; UINTN Size; } Map[] = {
    { SettingTimeout, Seconds, Seconds, &Delay, sizeof (Delay) },
    { SettingFdt, Fdt, Fdt, &V[Fdt], 4 },
    { SettingTable, Tables, Tables, &V[Tables], 4 },
    { SettingCompatibility, Compat, Compat, &Flag, 1 },
    { SettingDevices, Usb, NativeKms, &Devices, sizeof (Devices) },
    { SettingCpu, CpuL, CpuB1, &V[CpuL], sizeof (M6_CPU_POLICY) },
    { SettingNativeNetwork, Stack, Stack, &Native, sizeof (Native) },
    { SettingPriority, DiskRank, NetRank, &Policy, sizeof (Policy) },
    { SettingLogo, Splash, Splash, &V[Splash], 4 },
    { SettingNetwork, Ipxe, WaitSeconds, &Net, sizeof (Net) }
  };
  for (UINTN I = 0; I < ARRAY_SIZE (Map); I++) {
    UINTN Start = Map[I].First;
    if (Map[I].Id == SettingNetwork ? CompareMem (&Old.Net, &Net, sizeof (Net)) :
        CompareMem (&Old.Value[Start], &V[Start], (Map[I].Last - Start + 1) * sizeof (UINT32))) {
      Status = PendingSet (&Temp[Map[I].Id], Map[I].Size, Map[I].Value);
      if (EFI_ERROR (Status)) {
        break;
      }
    }
  }
  for (UINTN I = 0; I < SettingCount; I++) {
    if (Temp[I].Pending != NULL) {
      if (!EFI_ERROR (Status)) {
        VOID *Previous = S->Settings[I].Pending;
        S->Settings[I].Pending = Temp[I].Pending;
        S->Settings[I].PendingSize = Temp[I].PendingSize;
        Temp[I].Pending = Previous;
      }
      if (Temp[I].Pending) {
        FreePool (Temp[I].Pending);
      }
    }
  }
  return Status;
}

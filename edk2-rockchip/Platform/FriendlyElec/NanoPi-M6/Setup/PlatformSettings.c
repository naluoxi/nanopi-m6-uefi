/** @file
  Setup front end for board CPU snapshots and OS FDT policy.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Setup.h"

// Rockchip clock domains, independent of Linux logical CPU numbering.
STATIC CONST CHAR16 *CONST mClusterNames[] = {
  L"Cortex-A55 (CPUL)", L"Cortex-A76 (CPUB01)", L"Cortex-A76 (CPUB23)"
};
STATIC CONST CHAR16 *CONST mProfiles[] = { L"Default", L"Power Saving", L"Performance" };

STATIC
M6_CPU_INFO_PROTOCOL *
CpuProtocol (
  VOID
  )
{
  M6_CPU_INFO_PROTOCOL *Protocol;
  return EFI_ERROR (gBS->LocateProtocol (&gM6CpuInfoProtocolGuid, NULL, (VOID **)&Protocol)) ?
           NULL : Protocol;
}

STATIC
M6_CPU_POLICY
CpuPolicy (
  IN CONST SETUP *Setup
  )
{
  M6_CPU_POLICY Policy = { { 0 } };
  CONST SETTING *Item = &Setup->Settings[SettingCpu];

  if (Item->PendingSize == sizeof (Policy)) {
    CopyMem (&Policy, Item->Pending, sizeof (Policy));
  }
  return Policy;
}

VOID
FormatCpuSetting (
  IN SETUP *Setup,
  IN UINTN Cluster,
  OUT CHAR16 *Value
  )
{
  M6_CPU_POLICY Policy;
  UINT32 Mhz;
  CONST CHAR16 *Label;

  if (CpuProtocol () == NULL) {
    StrCpyS (Value, 100, L"Not available");
    return;
  }
  Policy = CpuPolicy (Setup);
  Mhz = Policy.Mhz[Cluster < M6_CLUSTER_COUNT ? Cluster : 0];
  if (Cluster == M6_CLUSTER_COUNT) {
    Label = (Mhz < ARRAY_SIZE (mProfiles) && Mhz == Policy.Mhz[1] && Mhz == Policy.Mhz[2]) ?
            mProfiles[Mhz] : L"Custom";
  } else if (Mhz < ARRAY_SIZE (mProfiles)) {
    Label = mProfiles[Mhz];
  } else {
    UnicodeSPrint (Value, 100 * sizeof (CHAR16), L"%u MHz cap", Mhz);
    return;
  }
  StrCpyS (Value, 100, Label);
}

VOID
CpuInventory (
  IN OUT SETUP *Setup
  )
{
  M6_CPU_INFO_PROTOCOL *Protocol = CpuProtocol ();
  M6_CLUSTER Cluster;
  CHAR16 Text[550];
  CHAR16 Voltage[32];
  CHAR16 Range[44];
  CHAR16 Current[36];
  UINTN Used;

  if (Protocol == NULL) {
    Message (&Setup->Console, L"CPU Information", L"RK3588S CPU interface unavailable on this platform.");
    return;
  }
  Used = UnicodeSPrint (Text, sizeof (Text), L"RK3588S - clock rates measured in firmware\n"
                         L"Voltage is a regulator setpoint. Temperature unavailable.\n");
  for (UINTN Index = 0; Index < M6_CLUSTER_COUNT; Index++) {
    ZeroMem (&Cluster, sizeof (Cluster));
    Cluster.ApplyStatus = Protocol->ReadCluster (Index, &Cluster) == EFI_SUCCESS ?
                          Cluster.ApplyStatus : EFI_DEVICE_ERROR;
    StrCpyS (Range, ARRAY_SIZE (Range), L"Range unavailable");
    StrCpyS (Voltage, ARRAY_SIZE (Voltage), L"Rail unavailable");
    StrCpyS (Current, ARRAY_SIZE (Current), L"Rate unavailable");
    if (Cluster.Count > 0 && Cluster.Count <= ARRAY_SIZE (Cluster.Rates)) {
      UnicodeSPrint (Range, sizeof (Range), L"%u-%u MHz selectable", Cluster.Rates[0],
                     Cluster.Rates[Cluster.Count - 1]);
    }
    if (Cluster.Microvolts != 0) {
      UnicodeSPrint (Voltage, sizeof (Voltage), L"%u mV", Cluster.Microvolts / 1000);
    }
    if (Cluster.CurrentHz != 0) {
      UnicodeSPrint (Current, sizeof (Current), L"%Lu MHz", DivU64x32 (Cluster.CurrentHz, 1000000));
    }
    Used += UnicodeSPrint (Text + Used, sizeof (Text) - Used * sizeof (CHAR16),
                           L"\n%s: %s\n%s; %s; last apply: %r\n",
                           mClusterNames[Index], Current, Range, Voltage, Cluster.ApplyStatus);
  }
  Message (&Setup->Console, L"CPU Information", Text);
}

VOID
CpuSelect (
  IN OUT SETUP *Setup,
  IN UINTN Cluster
  )
{
  M6_CPU_INFO_PROTOCOL *Protocol = CpuProtocol ();
  M6_CPU_POLICY Policy = CpuPolicy (Setup);
  M6_CLUSTER Info;
  CONST CHAR16 *Choices[3 + ARRAY_SIZE (Info.Rates)];
  CHAR16 RateLabels[ARRAY_SIZE (Info.Rates)][26];
  UINTN Count = ARRAY_SIZE (mProfiles);
  UINTN Current = Policy.Mhz[Cluster < M6_CLUSTER_COUNT ? Cluster : 0];
  UINTN Pick;
  EFI_STATUS Status;

  if (Protocol == NULL) {
    Message (&Setup->Console, L"CPU configuration unavailable", L"No RK3588S CPU interface is present.");
    return;
  }

  for (UINTN Index = 0; Index < Count; Index++) {
    Choices[Index] = mProfiles[Index];
  }
  if (Cluster < M6_CLUSTER_COUNT && !EFI_ERROR (Protocol->ReadCluster (Cluster, &Info)) &&
      Info.Count <= ARRAY_SIZE (Info.Rates)) {
    for (UINTN Rate = 0; Rate < Info.Count; Rate++) {
      UnicodeSPrint (RateLabels[Rate], sizeof (RateLabels[Rate]), L"%u MHz cap", Info.Rates[Rate]);
      if (Info.Rates[Rate] == Policy.Mhz[Cluster]) {
        Current = Count;
      }
      Choices[Count++] = RateLabels[Rate];
    }
  }
  Pick = Choose (&Setup->Console, Cluster == M6_CLUSTER_COUNT ? L"CPU Profile" : mClusterNames[Cluster],
                    L"Applies next restart in firmware only. Linux manages CPUFreq.", Choices, Count, Current);
  if (Pick == MAX_UINTN) {
    return;
  }

  if (Cluster == M6_CLUSTER_COUNT) {
    for (UINTN Index = 0; Index < M6_CLUSTER_COUNT; Index++) {
      if (Pick != M6_CPU_DEFAULT && (EFI_ERROR (Protocol->ReadCluster (Index, &Info)) || Info.Count == 0)) {
        Message (&Setup->Console, L"CPU profile unavailable", L"A cluster has no verified firmware clock range.");
        return;
      }
      Policy.Mhz[Index] = (UINT32)Pick;
    }
  } else {
    if (Pick != M6_CPU_DEFAULT && Count == ARRAY_SIZE (mProfiles)) {
      Message (&Setup->Console, L"CPU setting unavailable", L"No verified firmware clock range for this cluster.");
      return;
    }
    Policy.Mhz[Cluster] = Pick < ARRAY_SIZE (mProfiles) ? (UINT32)Pick : Info.Rates[Pick - ARRAY_SIZE (mProfiles)];
  }
  Status = PendingSet (&Setup->Settings[SettingCpu], sizeof (Policy), &Policy);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Cannot stage CPU setting", Status);
  }
}

VOID
FormatDeviceSetting (
  IN SETUP *Setup,
  IN UINT32 Feature,
  OUT CHAR16 *Value
  )
{
  UINT32 Bits = SettingNumber (Setup, SettingDevices) & Feature;
  CONST CHAR16 *State;

  if (Feature == M6_NATIVE_KMS) {
    State = Bits != 0 ? L"Native" : L"Fixed GOP";
  } else if (Feature == M6_EMMC_VISIBLE) {
    State = Bits != 0 ? L"Visible" : L"Hidden";
  } else if (Feature == (M6_USB_HOST | M6_USB_OTG)) {
    State = Bits == M6_USB_HOST ? L"Host" : (Bits == M6_USB_OTG ? L"OTG" : L"Tree default");
  } else {
    State = Bits != 0 ? L"Disabled" : L"Tree default";
  }
  StrCpyS (Value, 100, State);
}

VOID
DeviceSelect (
  IN OUT SETUP *Setup,
  IN UINT32 Feature
  )
{
  CONST CHAR16 *CONST Usb[] = { L"Tree default", L"Host", L"OTG (gadget-capable)" };
  CONST CHAR16 *CONST Display[] = { L"Fixed GOP", L"Native" };
  CONST CHAR16 *CONST Storage[] = { L"Hidden", L"Visible" };
  CONST CHAR16 *CONST Device[] = { L"Tree default", L"Disabled" };
  BOOLEAN UsbRole = Feature == (M6_USB_HOST | M6_USB_OTG);
  UINT32 Policy;
  UINTN Pick;
  EFI_STATUS Status;

  if (SettingNumber (Setup, SettingTable) == 1) {
    Message (&Setup->Console, L"FDT is required", L"Select FDT or ACPI + FDT before editing an OS FDT setting.");
    return;
  }
  Policy = SettingNumber (Setup, SettingDevices) & Feature;
  Pick = Feature == M6_NATIVE_KMS ?
         Choose (&Setup->Console, L"HDMI Handoff", L"Embedded Mainline FDT only. Fixed GOP keeps the firmware video mode.", Display, ARRAY_SIZE (Display), Policy != 0) :
         Feature == M6_EMMC_VISIBLE ?
         Choose (&Setup->Console, L"eMMC Visibility", L"Next FDT boot. Recovery always uses Visible. Runtime NV writes unavailable.", Storage, ARRAY_SIZE (Storage), Policy != 0) :
         Choose (&Setup->Console, UsbRole ? L"USB controller role" :
                     (Feature == M6_GPU_DISABLED ? L"GPU in OS FDT" : L"NPU in OS FDT"),
                    L"Applies to the embedded OS FDT on the next restart.",
                    UsbRole ? Usb : Device, UsbRole ? ARRAY_SIZE (Usb) : ARRAY_SIZE (Device),
                    UsbRole && Policy == M6_USB_OTG ? 2 : (Policy != 0));
  if (Pick == MAX_UINTN) {
    return;
  }
  Policy = SettingNumber (Setup, SettingDevices) & M6_DEVICE_MASK & ~Feature;
  if (UsbRole) {
    Policy |= Pick == 1 ? M6_USB_HOST : (Pick == 2 ? M6_USB_OTG : 0);
  } else if (Pick == 1) {
    Policy |= Feature;
  }
  Status = PendingSet (&Setup->Settings[SettingDevices], sizeof (Policy), &Policy);
  if (EFI_ERROR (Status)) {
    StatusMessage (&Setup->Console, L"Cannot stage device setting", Status);
  }
}

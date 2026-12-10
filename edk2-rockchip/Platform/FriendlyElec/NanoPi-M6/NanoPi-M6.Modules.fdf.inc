## @file
#
#  Copyright (c) 2023-2024, Mario Bălănică <mariobalanica02@gmail.com>
#  Copyright (c) 2023, Sergey Tyuryukanov <s199p.wa1k9r@gmail.com>
#  Copyright (c) 2024, LokiSharp <loki.sharp@gmail.com>
#
#  SPDX-License-Identifier: BSD-2-Clause-Patent
#
##

  # ACPI Support
  INF RuleOverride = ACPITABLE $(PLATFORM_DIRECTORY)/AcpiTables/AcpiTables.inf

  # Device Tree Support
  INF RuleOverride = DTB $(PLATFORM_DIRECTORY)/DeviceTree/Vendor.inf
  INF RuleOverride = DTB $(PLATFORM_DIRECTORY)/DeviceTree/Mainline.inf

  # Text setup and one-time boot picker
  INF $(PLATFORM_DIRECTORY)/Setup/NanoPiSetup.inf
  INF $(PLATFORM_DIRECTORY)/Setup/NanoPiBootPicker.inf

!ifdef M6_IPXE_EFI
  INF $(PLATFORM_DIRECTORY)/Setup/NetworkBoot.inf
  FILE APPLICATION = 879db582-c6d9-4ba6-9af6-df6f7bd8ac17 {
    SECTION PE32 = $(M6_IPXE_EFI)
    SECTION UI = "iPXE SNP"
  }
!endif

  INF $(PLATFORM_DIRECTORY)/Setup/RecoveryBoot.inf

  # Splash screen logo
  INF $(VENDOR_DIRECTORY)/Drivers/LogoDxe/LogoDxe.inf

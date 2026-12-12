"""Generate only the M6 BDS instance, leaving the pinned EDK2 checkout intact."""
from pathlib import Path
import shutil
import sys

root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1]) / "M6Bds"
shutil.copytree(root/"edk2/MdeModulePkg/Universal/BdsDxe", out, dirs_exist_ok=True)
for name in ("Policy.c", "Policy.h", "NetworkPolicy.c", "NetworkPolicy.h"):
    shutil.copy(root/"edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/Setup"/name, out/name)

def replace(file, old, new):
    path = out/file
    text = path.read_text()
    if text.count(old) != 1:
        raise RuntimeError(f"Review upstream changes to {file}: {old}")
    path.write_text(text.replace(old, new))

for section, values in {
    "Sources": ["Policy.c", "NetworkPolicy.c"],
    "Packages": ["Silicon/Rockchip/RockchipPkg.dec"],
    "Guids": ["gM6SettingsGuid", "gM6NetworkBootGuid"],
    "Protocols": ["gEfiSimpleFileSystemProtocolGuid", "gEfiPartitionInfoProtocolGuid"],
}.items():
    replace("BdsDxe.inf", f"[{section}]", f"[{section}]\n  " + "\n  ".join(values))
replace("BdsEntry.c", '#include "Bds.h"', '#include "Bds.h"\n#include "Policy.h"')
replace("BdsEntry.c", """      LoadOptions = EfiBootManagerGetLoadOptions (&LoadOptionCount, LoadOptionTypeBoot);
      BootSuccess = BootBootOptions (LoadOptions, LoadOptionCount, (BootManagerMenuStatus != EFI_NOT_FOUND) ? &BootManagerMenu : NULL);
      EfiBootManagerFreeLoadOptions (LoadOptions, LoadOptionCount);""",
"""      LoadOptions = M6Automatic (&LoadOptionCount);
      BootSuccess = FALSE;
      if (LoadOptions != NULL) {
        BootSuccess = BootBootOptions (LoadOptions, LoadOptionCount, (BootManagerMenuStatus != EFI_NOT_FOUND) ? &BootManagerMenu : NULL);
        EfiBootManagerFreeLoadOptions (LoadOptions, LoadOptionCount);
      }
      if (!BootSuccess) {
        Print (L"No enabled target booted. Enter: Setup / Boot Override\\r\\n");
        if (BootManagerMenuStatus != EFI_NOT_FOUND) {
          EfiBootManagerBoot (&BootManagerMenu);
          BootSuccess = !EFI_ERROR (BootManagerMenu.Status);
        }
        if (!BootSuccess) {
          PlatformBootManagerUnableToBoot ();
          CpuDeadLoop ();
        }
      }""")

"""Apply an M6-only, version-checked adaptation to the pinned variable driver."""
from pathlib import Path
import shutil
import sys

here = Path(__file__).resolve().parent
src = here.parents[1] / "edk2/MdeModulePkg/Universal/Variable/RuntimeDxe"
dst = Path(sys.argv[1]) / "M6Variable"
shutil.copytree(src, dst, dirs_exist_ok=True)
for header in ("BootCompat.h", "SessionStore.h"):
    shutil.copy(here/header, dst/header)

def sub(text, anchor, replacement, count=1):
    if text.count(anchor) != count:
        raise RuntimeError(f"Review pinned VariableRuntimeDxe changes near {anchor}")
    return text.replace(anchor, replacement)

inf = dst/"VariableRuntimeDxe.inf"
text = sub(inf.read_text(), "[Packages]", "[Packages]\n  Silicon/Rockchip/RockchipPkg.dec")
inf.write_text(sub(text, "[Guids]", "[Guids]\n  gM6SettingsGuid"))

file = dst/"Variable.c"
text = file.read_text()
start = text.index("\nEFI_STATUS\nUpdateVariable (\n")
stop = text.index("\n}\n", start)
body = text[start:stop]
anchor = "  BOOLEAN                             AuthFormat;"
body = sub(body, anchor, anchor + """
  BOOLEAN                             Session;
  UINT32                              Existing;

  Existing = CacheVariable->CurrPtr ? CacheVariable->CurrPtr->Attributes : 0;
  Session = AtRuntime () && ((Attributes | Existing) & EFI_VARIABLE_NON_VOLATILE) != 0;
  if (Session && (!M6SessionAllowed (VariableName, VendorGuid, Attributes, Existing,
                                    CacheVariable->CurrPtr != NULL, DataSize) ||
                  !M6CompatibilityEnabled ())) {
    return EFI_WRITE_PROTECTED;
  }
""")
# Keep upstream validation, quota, append/delete, state transitions and
# statistics. Use the cache as the sole backing store for this call only.
body = sub(body, "if ((CacheVariable->CurrPtr == NULL) || CacheVariable->Volatile)",
           "if (Session || (CacheVariable->CurrPtr == NULL) || CacheVariable->Volatile)")
body = sub(body, "if (!mVariableModuleGlobal->VariableGlobal.EmuNvMode)",
           "if (!Session && !mVariableModuleGlobal->VariableGlobal.EmuNvMode)")
body = sub(body, "UpdateVariableStore (\n", "M6Store (Session,\n", 9)
file.write_text(text[:start] + '\n#include "SessionStore.h"\n' + body + text[stop:])

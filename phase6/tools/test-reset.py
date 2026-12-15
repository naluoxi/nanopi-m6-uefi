"""Host-test the actual RK3588 PSCI call sequence with a returning SMC stub."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = root / "edk2-rockchip/Silicon/Rockchip/RK3588/Library/ResetSystemLib/ResetSystemLib.c"
text = source.read_text()
functions = text[text.index("VOID\nEFIAPI\nResetCold ("):text.index("VOID\nEFIAPI\nResetShutdown (")]
stub = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
#define VOID void
#define EFIAPI
#define DEBUG(x)
#define ZeroMem(p,n) memset((p),0,(n))
#define ARM_SMC_ID_PSCI_FEATURES 0x8400000a
#define ARM_SMC_ID_PSCI_SYSTEM_RESET 0x84000009
#define ARM_SMC_ID_PSCI_SYSTEM_RESET2_AARCH64 0xc4000012
typedef int32_t INT32;
typedef struct { uint64_t Arg0, Arg1, Arg2, Arg3; } ARM_MONITOR_ARGS;
static uint64_t feature;
static int calls;
static void ArmMonitorCall(ARM_MONITOR_ARGS *r) {
  assert(!r->Arg2 && !r->Arg3);
  if (!calls) {
    assert(r->Arg0 == ARM_SMC_ID_PSCI_FEATURES);
    assert(r->Arg1 == ARM_SMC_ID_PSCI_SYSTEM_RESET2_AARCH64);
    memset(r,0xa5,sizeof(*r));
    r->Arg0 = feature;
  } else {
    assert(!r->Arg1);
    if (calls == 1 && (int32_t)feature >= 0) {
      assert(r->Arg0 == ARM_SMC_ID_PSCI_SYSTEM_RESET2_AARCH64);
      r->Arg0 = UINT64_MAX;
    } else {
      assert(r->Arg0 == ARM_SMC_ID_PSCI_SYSTEM_RESET);
    }
  }
  ++calls;
}
"""
tests = r"""
int main(void) {
  uint64_t values[] = {UINT64_MAX, UINT32_MAX, 0, 1};
  for (unsigned i = 0; i < 4; ++i) {
    feature = values[i];
    calls = 0;
    ResetWarm();
    assert(calls == (i < 2 ? 2 : 3));
  }
}
"""
with tempfile.TemporaryDirectory() as work:
    binary = Path(work) / "reset"
    subprocess.run(["cc", "-Wall", "-Wextra", "-Werror", "-x", "c", "-", "-o", binary],
                   input=stub + functions + tests, text=True, check=True)
    subprocess.run([binary], check=True)
print("PASS: PSCI features, signed results, zero arguments and fallback on return")

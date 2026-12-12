// SPDX-License-Identifier: BSD-2-Clause-Patent
// Host predicate regression: cc -std=c11 test.c && ./a.out
#include <assert.h>
#include <wchar.h>
#include <stdio.h>
#define STATIC static
#define CONST const
#define TRUE 1
#define FALSE 0
#define StrCmp wcscmp
#define StrnCmp wcsncmp
#define CompareGuid(a,b) (*(a) == *(b))
#define EFI_VARIABLE_NON_VOLATILE 1
#define EFI_VARIABLE_BOOTSERVICE_ACCESS 2
#define EFI_VARIABLE_RUNTIME_ACCESS 4
#define EFI_VARIABLE_APPEND_WRITE 64
typedef unsigned int EFI_GUID, BOOLEAN, UINT32;
typedef size_t UINTN;
typedef wchar_t CHAR16;
static EFI_GUID gEfiGlobalVariableGuid = 1;
#include "BootCompat.h"

int main (void) {
  EFI_GUID other = 2;
  const wchar_t *deny[] = {
    L"", L"Boot", L"Boot0", L"BootOrderX", L"Boot00001", L"Boot00ab", L"Boot000G",
    L"BootNext", L"BootCurrent", L"OsIndications", L"PK", L"KEK", L"db", L"dbx",
    L"SecureBoot", L"SetupMode", L"Driver000A", L"M6BootCompatibility"
  };
  for (size_t i = 0; i < sizeof deny / sizeof *deny; i++) {
    assert (!M6SessionAllowed (deny[i], &gEfiGlobalVariableGuid, 7, 0, 0, 32));
    assert (!M6SessionAllowed (deny[i], &gEfiGlobalVariableGuid, 0, 7, 1, 0));
  }
  for (unsigned i = 0; i <= 65536; i++) {
    wchar_t name[10];
    if (i == 65536) wcscpy (name, L"BootOrder");
    else swprintf (name, 10, L"Boot%04X", i);
    assert (M6SessionAllowed (name, &gEfiGlobalVariableGuid, 7, 0, 0, 32));
    assert (M6SessionAllowed (name, &gEfiGlobalVariableGuid, 0, 7, 1, 0));
    assert (!M6SessionAllowed (name, &gEfiGlobalVariableGuid, 0, 7, 1, 2));
    assert (!M6SessionAllowed (name, &gEfiGlobalVariableGuid, 0, 39, 1, 0));
    assert (!M6SessionAllowed (name, &other, 7, 7, 1, 2));
    for (unsigned attr = 0; attr < 256; attr++) {
      assert (M6SessionAllowed (name, &gEfiGlobalVariableGuid, attr, 7, 1, 2) ==
              (attr == 7 || attr == 71));
    }
  }
  puts ("PASS 65536 Boot#### names + BootOrder, attribute sweep and denied names");
}

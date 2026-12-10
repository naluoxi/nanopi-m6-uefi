#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Compile the production policy against minimal host substitutes."""
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    base = Path(__file__).resolve().parents[2]
    folder = base / "edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/Setup"
    units = [(folder / name).read_text() for name in ("NetworkPolicy.h", "NetworkPolicy.c")]

    stubs = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#define IN
#define OUT
#define STATIC static
#define CONST const
#define VOID void
#define TRUE true
#define FALSE false
typedef uint8_t UINT8;
typedef uint16_t UINT16;
typedef uint32_t UINT32;
typedef size_t UINTN;
typedef bool BOOLEAN;
typedef wchar_t CHAR16;
typedef int EFI_STATUS;
enum { EFI_SUCCESS, EFI_NOT_FOUND, EFI_DEVICE_ERROR, EFI_COMPROMISED_DATA };
#define EFI_ERROR(status) ((status) != EFI_SUCCESS)
#define ZeroMem(Buffer, Size) memset(Buffer, 0, Size)
#define CopyMem memcpy
#define StrStr wcsstr
#define StrnCmp wcsncmp
#define LShiftU64(a, b) ((uint64_t)(a) << (b))
static int gM6SettingsGuid;
static EFI_STATUS get(const CHAR16 *name, void *guid, void *attrs, UINTN *len, void *data) {
  return EFI_NOT_FOUND;
}
static struct { EFI_STATUS (*GetVariable)(const CHAR16 *, void *, void *, UINTN *, void *); }
  runtime = {get}, *gRT = &runtime;
"""
    cases = r"""
int main(void) {
  M6_NETWORK_POLICY policy, decoded;
  assert(M6GetNetworkPolicy(&policy) == EFI_SUCCESS);
  assert(policy.Timeout == 6 && !policy.Enabled && !policy.StaticIpv4 && policy.BootMode == M6_NET_AUTO);
  assert(M6NetworkDecode(&policy, sizeof(policy), &decoded));
  assert(!M6NetworkDecode(&policy, sizeof(policy) - 1, &decoded));
  policy.Timeout = 31;
  assert(!M6NetworkDecode(&policy, sizeof(policy), &decoded));
  assert(M6ValidUrl(L"https://boot.example.test/os%20name.ipxe"));
  assert(M6ValidUrl(L"tftp://boot.example.test/boot.ipxe"));
  assert(!M6ValidUrl(L"http:///boot.ipxe"));
  assert(!M6ValidUrl(L"http://user@boot.test/a"));
  assert(!M6ValidUrl(L"http://boot.test/a;exit"));
  assert(!M6ValidUrl(L"http://boot.test/a\nexit"));
  assert(!M6ValidUrl(L"http://boot.test/${net0/ip}"));
  assert(M6ParseIpv4(L"192.0.2.24", policy.Address));
  assert(!M6ParseIpv4(L"192.0.2.256", policy.Address));
  assert(!M6ParseIpv4(L"192.0.2.24x", policy.Address));
  assert(!M6ParseIpv4(L"192.0.2.24.0", policy.Address));
  assert(!M6ParseIpv4(L"192.0.2.", policy.Address));
  assert(M6ParseIpv4(L"255.255.255.0", policy.Mask));
  assert(M6ParseIpv4(L"192.0.2.254", policy.Gateway));
  policy.BootMode = M6_NET_SHELL;
  policy.StaticIpv4 = TRUE;
  assert(M6NetworkConfigured(&policy));
  assert(M6ParseIpv4(L"198.51.100.254", policy.Gateway));
  assert(!M6NetworkConfigured(&policy));
  assert(M6ParseIpv4(L"0.0.0.0", policy.Gateway));
  assert(M6NetworkConfigured(&policy));
  assert(M6ParseIpv4(L"255.255.253.0", policy.Mask));
  assert(!M6NetworkConfigured(&policy));
  assert(M6ParseIpv4(L"255.255.255.0", policy.Mask));
  assert(M6ParseIpv4(L"192.0.2.255", policy.Address));
  assert(!M6NetworkConfigured(&policy));
  M6NetworkDefaults(&policy);
  policy.Version = 1;
  policy.StaticIpv4 = TRUE;
  assert(M6NetworkDecode(&policy, sizeof(policy) - sizeof(UINT16), &decoded));
  assert(decoded.BootMode == M6_NET_SHELL);
  wcscpy(policy.Url, L"http://boot.example.test/start.ipxe");
  assert(M6NetworkDecode(&policy, sizeof(policy) - sizeof(UINT16), &decoded));
  assert(decoded.BootMode == M6_NET_CUSTOM);
  policy.StaticIpv4 = FALSE;
  policy.Url[0] = 0;
  assert(M6NetworkDecode(&policy, sizeof(policy) - sizeof(UINT16), &decoded));
  assert(decoded.BootMode == M6_NET_AUTO);
  decoded.BootMode = M6_NET_CUSTOM;
  assert(!M6NetworkConfigured(&decoded));
  puts("PASS: network policy ABI/defaults, URL token validation, IPv4 and static route validation.");
}
"""
    header, source = (re.sub(r"^#include [^\n]+\n", "", unit, flags=re.M) for unit in units)
    # Match the target's two-byte CHAR16 alignment with the host's wide strings.
    code = stubs + "#pragma pack(push, 2)\n" + header + "#pragma pack(pop)\n" + source + cases
    with tempfile.TemporaryDirectory() as tmp:
        source = Path(tmp) / "test.c"
        binary = source.with_suffix("")
        source.write_text(code)
        subprocess.run(["cc", "-std=c11", "-Wall", "-Werror", "-Wextra", "-Wno-unused-parameter",
                        str(source), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()

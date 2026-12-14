# Phase 6.12 BIOS Profile Manager

Open Tools → BIOS Profile Manager. Enter on an empty slot names and saves the current pending settings. An occupied slot opens with Load selected. Save, rename, export and delete are available there. Export Current Settings works without a local slot. Use a writable USB filesystem for export. File names use ASCII letters, digits, spaces, hyphens or underscores. Setup appends .m6p.

Saving a slot or deleting it takes effect immediately after confirmation. These actions do not apply the profile to the running machine. F9 and Discard Changes leave the four slots intact. A slot includes the local IPv4 fields and iPXE URL. Export excludes them unless explicitly selected. Even local profiles are unencrypted. Import only trusted files.

Load and Import show a difference preview against current pending values. Use PgUp/PgDn on long previews. No is selected initially. Yes stages changes. F10 or Save Changes commits them through SettingsSave. Discard Changes reloads saved settings. To keep an imported profile in a slot, save the staged settings there. Exported files without address data retain the receiving system's addressing mode, addresses and URL. Review these before enabling custom network boot.

## Scope and constraints

- Twenty numeric fields describe timeout, FDT, configuration tables, three CPU domains, USB role, GPU/NPU disable flags, eMMC visibility, HDMI handoff, logo mode, runtime boot compatibility, native stack, iPXE enable/method/timeout and three automatic boot positions.
- CPU options are checked against the receiving platform. A missing custom BMP prevents staging a changed profile requiring that resource. No picture or raw resource is imported.
- Each automatic group uses a one-based position or zero for disabled. Fixed loaders keep their positions, including disconnected devices. Conflicting positions reject the whole load. Per-device rank, BootOrder, BootNext, BootCurrent, Boot####, device identity, RTC, keys, credentials outside the optional network fields and Recovery contents are excluded.
- Only the pending buffers that change are replaced. Validation and allocation precede the swap. A failed import leaves edits untouched. F10 uses the existing multi-variable readback and rollback path. This does not provide power-fail atomicity across multiple UEFI variables.
- M6Profile0 through M6Profile3 use the existing M6 settings GUID with NV and BS access only. No Runtime access or raw partition writes are needed. Each write checks QueryVariableInfo, allows 128 bytes for overhead, reserves 8 KiB of free capacity and verifies readback. This is a capacity guard, not a guarantee of future writes. USB replacement accepts a recognized profile only, requires confirmation and keeps a temporary .bak until readback. If power is interrupted, check both names before retrying.

## M6P v1

All multibyte fields are little-endian. The maximum file size is 1024 bytes. The header is ASCII M6PF, version byte 1, board byte 1 (NanoPi M6 V1), and a 16-bit payload length. The payload contains one-byte tag, one-byte length and value records. IDs 1–20 follow the order in [Profile.h](../edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/Setup/Profile.h) using 32-bit values. Tags 40 and 41 contain the printable ASCII name and source firmware build without terminators. Optional tags 42 and 43 occur together and carry the static flag plus four IPv4 addresses, and the ASCII script URL. The final four bytes are CRC32 over header and payload. CRC detects corruption and cannot authenticate the author. Unknown versions, unsupported tags, duplicate or missing fields and malformed lengths are rejected.

## Reproduction

With the existing Apple Silicon QEMU harness and extracted applications including SetupFixture.efi, use a fresh output directory.

```sh
uv run --with pyte==0.8.2 --with pyfatfs==1.1.0 --with 'setuptools<81' python phase2a/tools/test_profiles.py --apps "$APPS" --out "$OUT"
```

## Verification on 2026-12-14

CT 101 built NanoPi M6 V1 RELEASE 2a20c3b2 (6,915,584 bytes, SHA-256 `796a60db41dc06ae13bbac641a102ace0ff62e75020fc244d85b3c8a5c3ba0a9`). The HVF run against extracted firmware applications passed 29 checks including malformed imports, reboot persistence and F10 using a fixture. Monitor, compact dialogs and GOP tests passed separately.

The board passed local save, rename, F9 retention, preview, cancel, staging, export and import using a PicoKVM writable USB FAT volume. A separate host read checked CRC and absence of address and URL tags. Both slots survived an outlet cycle after orderly shutdown. Loading them changed the pending timeout from 5 to 6 seconds and back. Test slots were removed and production settings left at their saved values. No physical thumb drive was used in this run. The Debian boot entry and timeout stayed unchanged. The internal Setup entry was renumbered in place after the firmware volume address changed.

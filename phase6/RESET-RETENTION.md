# Phase 6.13 · Reset and boot intent on NanoPi M6 V1

2026-12-15. The retention gate failed on the tested boot chain. Deferred
persistence, OS requests for Setup and runtime BootNext remain blocked.
Keep [the 5.4 session policy](../hil/RUNTIME-EFI.md). BootOrder and Boot####
can change in RAM when compatibility is enabled. This cannot guarantee
nonvolatile SetVariable success as defined by [UEFI 2.10 §8.2.3](https://uefi.org/specs/UEFI/2.10/08_Services_Runtime_Services.html).
Do not extend that exception to cross-reset operations or authenticated variables.

## Evidence

- [RK3588 TRM Part 1, §§6.3–6.4](https://rockchip.fr/Rockchip%20RK3588%20TRM%20V1.0%20Part1.pdf)
  documents OS registers. Read/write access alone gives no retention guarantee.
  PMU0 OS_REG8 serves Rockchip boot mode including MaskROM. Vendor Linux
  also describes this register. PMU0 OS_REG9–11 contained unidentified values
  and were left untouched. PMU1 OS_REG2–5 describe DDR and were excluded.
- Under Recovery, PMU1 OS_REG0 read back its marker before reboot. Under
  production Linux, OS_REG1 and OS_REG7 did likewise. The next PEI sample of
  1 and 7 was zero. REG0 was zero after the first reboot into the PEI probe.
  The test used a different boot-mode token from the Rockchip download request.
  OS_REG8 was different after a Linux reboot. On a separate pre-OS reset,
  Setup guarded the write against Rockchip modes and checked readback before
  ResetSystem. The next PEI sample was 0x7f35833b instead of 0x4d365452.
  The guard decision was not independently logged on this pre-OS run.
- The first diagnostic build reserved 64 KiB at 0x083f0000 as runtime data.
  DXE wrote 16,384 deterministic 32-bit words, cleaned and invalidated the
  cache and verified all of them. On two subsequent Debian reboots DXE found
  zero matches. Linux reported the area reserved. The Vendor ramoops range
  overlaps the project's TF-A/shared area and was deliberately excluded.
- The next probes also reserved 64 KiB each at 0x20000000 and 0x80000000.
  They sampled before DXE in the platform memory map path. Each self-check
  passed. On repeated Linux restarts, Setup reset and an outlet cycle each
  range had zero matching words. The samples contained both zero and nonzero
  data. The tests cannot identify a specific earlier writer or distinguish
  DDR initialization, scrambling and lost retention. No claim about every
  possible DRAM address or other firmware revisions follows.
- PSCI_FEATURES(0xc4000012) returned 0xffffffff on the board. The pinned
  Rockchip TF-A uses system_reset and CRU_GLB_SRST_FST. A reboot without
  opening the power circuit still need not preserve RAM.

## Shipped code and boundaries

ResetWarm now queries PSCI_FEATURES with the RESET2 function ID, checks
the signed 32-bit result, passes zero reset type and cookie on support, and
falls back to SYSTEM_RESET on unsupported or returned calls. The former
probe attempted RESET2 itself with unspecified arguments. The fix cannot add
RESET2 support to BL31. Run `python3 phase6/tools/test-reset.py` for the
host call-order test. Positive RESET2 support is simulated only.

No probe writes, memory reservations or variable policy changes are part of
the final build. Lab patches and results stay in the private 613 archive.
Never deploy a probe as a production image. Reopen deferred replay only
with documented exclusive storage, repeatable retention and stale-record
rejection. Validate attributes, device paths, sizes, quotas and deletions
before touching the existing store. CRC alone cannot authenticate a journal.
Even a successful warm transfer cannot cover loss of power before replay.

## Final regression

CT101 RELEASE 7cffaaa2, 6,915,584 bytes, SHA-256
`53c5c76a0f7a0d44fe8f5c20623df72732070b038741124602dd3ad0d77de835`.
BaseTools (303 tests), FDT, platform, logo, host PSCI and boot-name tests
passed. The physical board booted Recovery during diagnostic testing.
Each update verified the old FIT and independently read the changed range
and adjacent data. Final Setup and UEFI Shell ran. Shell `reset -w` led
to Debian Boot000E, SSH and containers online, unchanged boot-file hashes,
191 unsafe shutdowns and zero media errors. This tests reset completion.
No successful hardware RESET2 or durable Runtime write is claimed.
The pre-existing USB gadget service failure remains.

## GRUB one-shot setup entry (board verified 2026-12-15)

With the installed Debian GRUB and a writable GRUB environment, check for
the generated menu ID `uefi-firmware` before running
`grub-reboot uefi-firmware && systemctl reboot`. GRUB consumes next_entry
and invokes fwsetup before ExitBootServices. The board reached Setup,
then returned to the production entry with next_entry empty, OsIndications
cleared and the prior boot order intact. This requires the next boot to
pass through this GRUB instance. It does not make Linux Runtime writes
persistent or enable systemctl reboot --firmware-setup directly.

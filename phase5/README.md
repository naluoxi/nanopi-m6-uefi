# M6 device class policy

Phase 5 closes Runtime MMC development for this release. [The ownership study](../hil/RUNTIME-EFI.md) remains historical. Its source archive, measurements and alternatives stay private under the prior phase5-runtime-efi/ownership directory. No BL31 or clock changes.

## Ownership

Hidden is the F9 default. A normal OS gets a disabled eMMC node. Visible and F11 allow the OS to use eMMC. F11 does not save an override. In every mode the disk-backed Runtime FVB refuses writes and erase before changing the RAM shadow. Firmware-stage Setup, Shell and EFI programs can persist changes before ExitBootServices. Runtime reads and volatile services retain EDK2 handling. A Linux efivarfs mount with rw flags does not imply writable nonvolatile storage. Check individual calls. efibootmgr updates, systemd firmware-setup via OsIndications and future OS-side authenticated Secure Boot key updates cannot rely on persistence. A failed creation can leave an empty in-memory inode. Use Setup or Shell for persistent boot administration. Keep an ESP fallback when installing.

## BDS and Setup

build.sh stages only the M6 instance of the pinned BdsDxe under WORKSPACE. The generator checks the upstream automatic loop before inserting Policy.c. Review this match at each upstream update. BootNext consumption and hotkeys run first. BDS orders this attempt without rewriting BootOrder. The default slots are Hard Disk, USB Device, Network, Disabled. Empty devices never remove slots. Disabled skips automatic attempts only. All exhausted attempts lead to Setup with Boot Override. The policy cannot detect a failure beyond OS handoff.

Historical Phase 5 UI, superseded by [Phase 6.7](../phase6/BOOT-PRIORITIES.md). Setup Boot uses Enter or F5/F6 to assign a class and swaps an existing assignment. The three secondary lists use F5/F6 to reorder, Enter to inspect. F10 commits, discard drops pending changes. F9 clears the class and detected-file overlay, retaining standard saved entries and their BootOrder. F12 presents all groups independently of enabled slots. Explicit BootNext and direct actions can override category policy.

BootOrder remains authoritative among saved active options in a class. Moving two saved entries exchanges their standard numbers. Shell bcfg changes are read on the next enumeration. A cross-class bcfg move never implicitly enables or promotes a class. Detected files have no permanent BootOrder position. Only explicit ranking edits store positions in M6BootPolicy (BS + NV, version 1, up to 64 positions). Positions reference a CRC32 over the path starting at HD when present, only for sorting. This is not an authorization check. Changing a partition GUID causes discovery of the loader as new. Absent preferences remain saved. A full table rejects additional ranking edits. Automatic candidates are rebuilt on every attempt. EDK2 may allocate a temporary Boot#### for BootCurrent outside BootOrder. Its free-number search excludes BootOrder and BootNext. Neither rescan nor class ordering registers a new persistent boot list.

Scan up to 512 directory entries per volume and 128 additional options. Fixed disks require GPT ESP. USB and optical media also permit removable layouts. Skip eMMC in automatic discovery. Check the standard fallback, then direct EFI directory children for ARM64 shim, GRUB, systemd-boot or rEFInd. Only one recognized primary per directory, shim first. Check PE32+ ARM64 application headers. Do not infer trust from the filename. LoadImage still validates the image. Use the file browser to add other layouts. Firmware tools and F11 remain separate. Saved short HD paths resolve against currently mounted volumes. F1 gives paths and Boot numbers. Priority identities can collide and are best effort for unpartitioned removable media.

## Reproduce

Use the normal board build with the locked iPXE payload. On a disposable Linux build host run bash phase5/volumes.sh path/to/NanoPiSetup.efi > volumes.tar.gz with util-linux, dosfstools and mtools. Extract into a new private working directory on Apple Silicon. Use the production NanoPiSetup.efi and NanoPiBootPicker.efi in apps/ with the Phase 2A SetupFixture.efi and its test targets. Install pyte 0.8.2. Run python3 phase5/test_policy.py from the repository for the host checks. Run python3 /path/to/phase5/hvf.py --apps apps --out test from there with the Phase 2A QEMU dependencies. Use a new output directory for each test. Test media contain copies of an application under synthetic loader names. This exercises production enumeration and priorities, not the Rockchip boot ROM or real OS installation.

## Board result for 8139e564

The Debian 13.8 ARM64 netinst test used a disposable NVMe containing a previous Debian installation. The installer saw the test disk and KVM virtual media, not eMMC. The guided partitioner changed the ESP GUID. Old EFI files remained visible during installation, so this is a reinstall test, not evidence for a factory-blank disk.

**The default installer path failed.** grub-install reported failure deleting old Boot0010, unlink Invalid argument and finally failed EFI registration. Its final ENOENT alone cannot establish the firmware return code. Both the installed OS and F11 separately reject a test nonvolatile write. Avoid relying on NVRAM registration.

To complete the unmodified installer, use Change debconf priority → low, repeat Install the GRUB boot loader, accept copying to the removable media location, decline updating NVRAM, then Finish the installation. This invoked grub-install with --force-extra-removable and --no-nvram. No custom installer or manual boot entry was used. Debian security upgraded 6.12.117 to 6.12.121 during installation.

After media ejection the first automatic boot used BootCurrent 0004, EFI Default on the new ESP. A new shim option appeared during preboot, consistent with EFI fallback registration. Three unattended cold boots used 0011 with identical BootOrder. The previous 0010 and the production drive entry were retained. The network-first test reached Debian network GRUB with native PXEv4 and again with iPXE Auto. No network reinstall. With all slots disabled, explicit BootNext reached PXEv4 once, then Setup opened with BootNext absent. F9 restored defaults. F11 entered Recovery and the recovery partition hashes matched the deployed baseline.

## Phase 5.4 · Runtime Boot Variable Compatibility

Setup → Boot → Runtime Boot Compatibility is enabled by default. F9 stages
that default. Save before leaving Setup. A missing preference enables it.
A malformed preference or a failed lookup other than not-found denies it.
M6BootCompatibility is a one-byte NV + BS preference under the board GUID.

This deliberately departs from UEFI nonvolatile semantics. After ExitBootServices,
only BootOrder and Boot0000 through BootFFFF (uppercase hexadecimal) in
EFI_GLOBAL_VARIABLE may be edited in the **current boot's RAM cache** as
NV + BS + RT. Success reports a real change in the session view, with no
durability guarantee. An installer may read its new entry immediately.
On reset all such creations, edits, reorderings and deletions disappear,
including removal of old entries. Use Setup or Shell before ExitBootServices
to change persistent order. Disabled rejects all runtime NV writes. Neither
mode allows runtime persistent writes to BootNext, OsIndications or security
keys. Do not rely on efibootmgr for next-boot changes, systemd firmware-setup
or OS key enrollment. No emulated success for those operations.

The build stages the pinned VariableRuntimeDxe for M6 only. UpdateVariable
checks both the request and the old record, including zero-attribute deletion.
EDK2 still processes variable policy, attributes, append, runtime visibility,
record sizes, quota and state transitions. Session writes address the converted
NV cache directly with bounds checks. Runtime exhaustion requires reboot,
not disk reclaim. The runtime FVB remains write-protected in Hidden, Visible
and Recovery. No MMC calls, synchronization on shutdown or store migration.
Boot services keep the same disk format and durable behavior.

BDS rescans actual ESP files including vendor directory shim before GRUB.
It does not copy an OS session's BootOrder into the policy. Discovery works
without a removable fallback file. A user can register a selected file
persistently in Setup. A pre-OS loader can also register an entry. A file
seen in the picker alone does not prove registration.

Run the host allowlist tests from phase5/runtime with
`cc -std=c11 -Wall -Werror test.c -o /tmp/m6-policy && /tmp/m6-policy`.

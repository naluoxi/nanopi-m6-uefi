# Phase 3A.3 iPXE and preboot networking

## Board and pinned EDK2 stack

| Layer | Source and shipped support | Scope |
| --- | --- | --- |
| Board Ethernet | NanoPi-M6.dsc enables GMAC1 with TX delay 0x42. GmacPlatformDxe sets pin mux, PHY reset, MDIO, RGMII timing, clock and MAC address. DwcEqosSnpDxe binds the Synopsys EQOS MAC and exposes SNP. | The V1 schematic, Vendor DT and Mainline DT select GMAC1 at FE1C0000. The V1 schematic identifies the external PHY as RTL8211F-CG. The Mainline board FDT uses the PHY at MDIO address 1 and RGMII RXID. The stock ACPI DSDT includes GMAC0. FDT or ACPI selection changes the OS handoff and leaves the UEFI controller selected by DSC. Native link and traffic require board validation. |
| NetworkPkg link and IP | Network.fdf.inc and the Rockchip DSC include SNP/UNDI, MNP, ARP, IPv4/IPv6, DHCPv4/v6, TCP, UDP, DNS and MTFTP. | The EDK2 drivers are already linked. The Rockchip NetworkStackConfigDxe variable controls the native driver gates. |
| Native boot | The pinned build includes UefiPxeBcDxe, HttpBootDxe, HTTP, TLS and iSCSI modules. | Native PXE/HTTP boot options and iPXE are separate paths. Existing PXE/HTTP settings and behavior are preserved. |
| iPXE | AArch64 `bin-arm64-efi/snp.efi` consumes firmware SNP directly through the iPXE EFI SNP driver. | iPXE owns its DHCP, DNS, UDP, TCP, TFTP, HTTP and TLS clients. The selected build enables ping and nslookup, uses IPv4 and omits SAN boot. |

See [Phase 1A Ethernet evidence](../phase1a/DEVICETREE.md), the [platform DSC](../edk2-rockchip/Platform/FriendlyElec/NanoPi-M6/NanoPi-M6.dsc), [GMAC platform code](../edk2-rockchip/Silicon/Rockchip/RK3588/Drivers/GmacPlatformDxe/GmacPlatformDxe.c), [FV composition](../edk2-rockchip/Silicon/Rockchip/FvMainModules.fdf.inc), and the [native runtime gates](../edk2-rockchip/Silicon/Rockchip/Drivers/NetworkStackConfigDxe).

## Setup, dispatch and configuration handoff

Advanced → Network Configuration edits a versioned preboot-only policy in the existing save/readback/discard transaction. The policy includes iPXE enable, DHCP or static IPv4, address, mask, gateway, DNS, a 1–30 second initialization timeout, and an optional HTTP, HTTPS or TFTP script URL. The URL editor accepts a bounded subset of URL characters and excludes credentials and script metacharacters. When enabled, static settings require a regular IPv4 subnet, an on-link non-broadcast address, and either an on-link gateway or no gateway. Status enumerates actual SNP handles and displays current MAC and device path. An uninitialized interface can report unknown link status until a client initializes it.

The native EDK2 switch uses the existing five-byte `NetworkStackConfigData` variable, preserving the other native controls. Driver gates consume it at restart. The iPXE switch controls the embedded launcher independently. F9 stages both defaults. New stores have iPXE disabled, the Auto (DHCP/PXE) method selected, six seconds for initialization, and no script URL. Linux IP configuration is independent.

BDS registers the launcher FV GUID as an ordinary active Boot#### in firmware containing the iPXE payload. Registration appends a missing entry through UefiBootManagerLib, recognizing an existing item by its FV file path so renaming or deactivating it does not create a duplicate. The existing BootOrder editor and BootNext picker use the same option. Tools uses the same launcher FV path, and F12 keeps BootOrder unchanged. The custom picker excludes the iPXE entry when disabled. A disabled or malformed launcher policy fails before network discovery. When launching with saved settings the app connects drivers, confirms SNP availability, and passes an in-memory UTF-16 iPXE script as EFI LoadOptions. It uses `net0`, which is sufficient for the board's onboard-only configuration. When multiple SNP interfaces are exposed, the first iPXE device is used and hardware acceptance must check that mapping.

The boot method is independent of the enable switch. Auto runs the pinned iPXE autoboot path for DHCP and ProxyDHCP, including PXE menus when advertised. The ARM64 EFI client sends Option 93 as `00:0b` and the iPXE User Class. A complete DHCP filename URI is used directly. A relative name uses BOOTP next-server or, when that field is empty, the DHCP Option 66 server name or address for TFTP. The BOOTP filename and DHCP Option 67 use the same upstream setting. Auto uses DHCP even if a static profile is saved for another method. When discovery yields no boot target, Auto returns to Boot Manager.

Custom URL runs the saved URI using the saved DHCP or static IPv4 profile. Interactive Shell attempts the chosen IPv4 profile and drops to the command line even if DHCP or link initialization fails. Updating a saved version-1 policy keeps custom URLs and static shell profiles. A version-1 DHCP policy with no URL becomes Auto. The stored URL remains available when switching between methods.

A bounded source patch adds Option 66 hostname fallback, recognition of complete ProxyDHCP offers, and an initialization timeout to iPXE's command. It also refuses to execute EFI payloads with standard iPXE filenames or an iPXE SBAT identity, including renamed modern iPXE binaries. The native EDK2 PXE path remains available. Shell exit or a chain that returns to EFI releases the child and signals Boot Manager to resume selection. The project does not initiate DHCP on its local NVMe path. The native firmware discovery policy can still connect controllers and generate native boot options as before. Existing EDK2/SNP and iPXE lifecycle code manage resources and their own ExitBootServices callbacks.

The iPXE TLS build preserves certificate, time and name checks. It consumes an explicitly provisioned EFI `TlsCaCertificate` root list and avoids implicit queries to a public cross-certificate service. Board TLS requires valid RTC time and a suitable CA in the EFI TLS store. There is no new CA-management UI in this phase.

## Reproduction and licensing

Pin [iPXE v2.0.0](https://github.com/ipxe/ipxe/tree/12798ec29aa8a64d8675c4378b99f5fe28447afb) at commit `12798ec29aa8a64d8675c4378b99f5fe28447afb`. Use the [official SNP target](https://ipxe.org/appnote/buildtargets). The build applies the tracked DHCP/PXE patch to that pin and reverses it when finished. The host sources, configuration, and unmodified upstream copyright and COPYING files accompany the local evidence. Embedded iPXE is separately licensed, including its GPLv2 and UBDL terms. Distribute the corresponding source and build inputs with any published binary.

On the pinned CT 101 checkout, use GCC/binutils AArch64, native gcc, make, Perl and OpenSSL. Give the iPXE build a dedicated checkout.

```sh
export LC_ALL=C TZ=UTC
bash phase3a/ipxe/build.sh "PATH_TO_PINNED_IPXE_CHECKOUT" /tmp/m6-ipxe-snp.efi
/usr/bin/time -v ./build.sh --device nanopi-m6 --release RELEASE \
    --edk2-flags "-D M6_IPXE_EFI=/tmp/m6-ipxe-snp.efi"
```

The app remains a distinct EFI application in FVMAIN, alongside the policy-aware launcher. The raw iPXE binary is not tracked. The ordinary build without the macro omits both FV entries. No TF-A, EDK2 or board DT dependency changes are needed.

## Foundation for native console and recovery

Use the native EDK2 SNP and MNP controller/service-binding model for a future resident preboot console. An EDK2 app should connect the chosen Ethernet path on demand, create and configure its IP and TCP/UDP children, use events with polling and deadlines, cancel outstanding tokens, and destroy its children before handoff. Keep that stack separate from the iPXE child lifetime. The existing inventory and native stack variable can be reused without launching iPXE. A later phase should explicitly choose the native NIC, define DHCP or static IP through EFI_IP4_CONFIG2_PROTOCOL, and design multi-client ownership. There is no listener or Web TTY implementation here.

## Initial offline acceptance

- The PVE CT 101 RELEASE at `15643586` contains the launcher and pinned SNP application. The build took 3:01.02. BL33 uses 1,692,480 of 5,242,880 bytes and leaves 3,550,400 bytes free. GPT, IDB, FIT component boundaries and the 196,608-byte Variable Store at `0x7c0000` match Phase 3A.2. Both OS DTBs, Shell and Logo DXE still match the earlier payloads byte-for-byte.
- The iPXE PE extracted from FVMAIN matches the recorded 288,256-byte build. A fresh checkout on CT 101 produced the same-sized EFI with four differing bytes in the upstream object-derived build ID field. Code, timestamp and all other bytes matched. The recipe is repeatable with this measured binary-level difference across build directories.
- The Mac HVF harness uses isolated SLIRP, local HTTP/HTTPS and TFTP, and a separate loopback Ethernet endpoint for DNS and ICMP. It drives the real Setup, Picker and policy-aware FV launcher. A boot-time fixture installs the ephemeral EFI TLS CA in its VM only, mounts the extracted app volume, and exercises the actual EDK2 boot-manager calls after generic virt BDS. On M6, the production BDS publishes the option earlier from the firmware FV.
- Tested application paths include DHCP, static IPv4, DNS, ping, HTTP/TFTP, trusted HTTPS, untrusted HTTPS refusal, script execution, remote AArch64 EFI chainload, Tools/F12, BootOrder and BootNext dispatch, scoped defaults, discard, UART interaction, and local fallback after a missing interface. BaseTools, FDT publication/Schema and hardware node checks, platform, Shell and Logo regressions were also run.
- The [official Debian 13 ARM64 installer components](https://deb.debian.org/debian/dists/trixie/main/installer-arm64/current/images/) were verified against the published SHA-256 list. iPXE loaded the unmodified `linux` and `initrd.gz` over HTTP and reached Debian Installer's language selection on virt. Kernel reported 6.12.117+deb13-arm64.
- Physical validation is pending for the NanoPi GMAC1 SNP driver's link negotiation and transmit/receive, selection when other SNP devices are present, timing into native BDS, TLS with physical RTC and the installed EFI CA store, and installer traffic on the real board. Phase 1B, Phase 2B and hardware portions of Phase 3 remain deferred.

Detailed reproduction, logs, screenshots and checksums are under the ignored `.local/artifacts/phase3a/ipxe/` archive.

## DHCP/PXE supplement acceptance

The supplemental RELEASE at `b260d794` keeps the established flash layout. The integrated iPXE reports the ARM64 UEFI client architecture `00:0b` and `iPXE` User Class on the wire. The final QEMU/HVF suite exercised Option 66 with DNS and TFTP, BOOTP `siaddr` and `file`, Option 67 with an HTTP iPXE script, separate DHCP and ProxyDHCP on UDP 4011, and PXE menu boot server discovery. An ARM64 EFI test application ran in the successful chainload cases. A renamed copy of the embedded iPXE was refused, and Auto returned when the lease supplied no boot target. A separate isolated Ethernet segment with no DHCP response verified that Interactive Shell can still open and exit. The original Debian installer and native EDK2 PXE and HTTP driver evidence are preserved.

The current image and the supplemental evidence index are in the ignored `.local/artifacts/phase3a/ipxe/dhcp-pxe/` archive. Physical iVentoy interoperability is part of the later M6 acceptance.

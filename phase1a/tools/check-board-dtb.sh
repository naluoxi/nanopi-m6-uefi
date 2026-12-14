#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -euo pipefail
dtb=${1:?Pass the compiled NanoPi M6 V1 DTB}

same() {
    local actual
    actual=$(fdtget -t "$1" "$dtb" "$2" "$3")
    if [[ "$actual" != "$4" ]]; then
        printf '%s %s expected %s, got %s\n' "$2" "$3" "$4" "$actual" >&2
        exit 1
    fi
}

same s / compatible 'friendlyarm,nanopi-m6 rockchip,rk3588s'
same s /chosen stdout-path 'serial2:1500000n8'
if fdtget "$dtb" /chosen bootargs >/dev/null 2>&1; then
    echo "Unexpected fixed OS boot arguments" >&2
    exit 1
fi
for node in pcie@fe180000 pcie@fe190000 ethernet@fe1c0000 mmc@fe2c0000 mmc@fe2e0000 usb@fc000000; do
    same s "/$node" status okay
done
same s /ethernet@fe1c0000 phy-mode rgmii-rxid
same s /usb@fc000000 dr_mode host
same u /mmc@fe2c0000 bus-width 4
same u /mmc@fe2e0000 bus-width 8
for pair in 'fe180000 regulator-vdd-mpcie-3v3' 'fe190000 regulator-vcc-3v3-pcie'; do
    read -r address regulator <<< "$pair"
    same x "/pcie@$address" vpcie3v3-supply "$(fdtget -t x "$dtb" "/$regulator" phandle)"
done
# Preserve the active M.2 supply through GPIO acquisition without pinning it on.
rail=/regulator-vcc-3v3-pcie
same x "$rail" regulator-boot-on ''
if fdtget "$dtb" "$rail" regulator-always-on >/dev/null 2>&1; then
    echo "Unexpected permanent M.2 power constraint" >&2
    exit 1
fi
same s "$(fdtget -t s "$dtb" /__symbols__ i2c7)/audio-codec@1b" compatible realtek,rt5616
echo "NanoPi M6 V1 compatible, boot console, USB, PCIe supplies, GMAC1, MMC and codec: PASS"

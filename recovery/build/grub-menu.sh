#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Generate the embedded config for grub-mkstandalone.
set -euo pipefail
source "$(dirname "$0")/../config/esp.env"
profile=${2:?core or desktop}
[[ "$profile" == core || "$profile" == desktop ]] || exit 2
flags='boot=live nopersistence noresume fsck.mode=skip systemd.gpt_auto=no rd.systemd.gpt_auto=no'
consoles='console=tty0 console=ttyS2,1500000 console=ttyAMA0,115200'
case "$1" in
    iso)
        prefix=/live
        search="search --no-floppy --label $RECOVERY_ISO_LABEL --set=root"
        flags+=" live-media=/dev/disk/by-label/$RECOVERY_ISO_LABEL"
        ;;
    emmc|emmc-b|tf)
        prefix='(memdisk)/recovery'
        search=''
        case "$1" in
            tf) RECOVERY_LIVE_GUID=57ba6f76-d548-480c-a58e-58af9227dd63
                flags+=" m6.rescue=tf" ;;
            emmc-b) flags+=" live-media-path=/live-b" ;;
        esac
        flags+=" acpi=off live-media=/dev/disk/by-partuuid/$RECOVERY_LIVE_GUID"
        ;;
    *) exit 2 ;;
esac

entry() {
    cat <<CFG
menuentry '$1' {
    $search
    if linux $prefix/vmlinuz $flags ${3:-$consoles} ${2:-}; then
        if initrd $prefix/initrd.img; then
            boot
        fi
    fi
    echo 'Recovery could not start. Check the boot medium.'
    sleep 3
}
CFG
}

cat <<'CFG'
set default=0
set timeout_style=menu
set timeout=5
set menu_color_normal=light-gray/black
set menu_color_highlight=white/blue
CFG
entry 'NanoPi System Recovery (Command Line)'
if [[ "$profile" == desktop ]]; then
    entry 'Graphical Desktop (XFCE)' 'recovery.desktop=1'
fi
entry 'Safe Mode (Console)' 'nomodeset module_blacklist=panthor,panfrost,btusb,mt7921e,mt7921u'
entry 'Copy to RAM (Console)' 'toram'
echo "submenu 'Advanced Options' {"
if [[ "$profile" == desktop ]]; then
    entry 'Graphical Desktop (Copy to RAM)' 'toram recovery.desktop=1'
fi
entry 'Serial Console' 'systemd.show_status=yes' 'console=ttyS2,1500000 console=ttyAMA0,115200'
entry 'Verbose Logging' 'loglevel=7 ignore_loglevel systemd.show_status=yes'
entry 'Disable Networking' 'systemd.mask=systemd-networkd.service systemd.mask=systemd-networkd.socket systemd.mask=systemd-resolved.service systemd.mask=ssh.service systemd.mask=ssh.socket'
if [[ "$profile" == desktop ]]; then
    entry 'Software Rendering (XFCE)' 'recovery.desktop=1 recovery.software=1'
fi
entry 'Initramfs Debug Shell' 'break=mount'
cat <<'CFG'
}
if fwsetup --is-supported; then
    menuentry 'UEFI Firmware Settings' {
        fwsetup
    }
fi
menuentry 'Return to Boot Manager' {
    exit
}
menuentry 'Reboot' {
    reboot
}
menuentry 'Power Off' {
    halt
}
CFG

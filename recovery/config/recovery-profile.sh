# SPDX-License-Identifier: BSD-2-Clause-Patent
# Sourced by login shells. Only the first local console may launch X.
case "$-" in
    *i*) recovery-help ;;
    *) return ;;
esac

if grep -qw toram /proc/cmdline; then
    case "$(findmnt -n -o FSTYPE /run/live/medium)" in
        tmpfs|ramfs) echo 'Live medium is in RAM. Check other mounts before removing media.' ;;
        *) echo 'WARNING: RAM copy unavailable. Keep the boot medium connected.' ;;
    esac
fi

if [ "$(id -u)" = 0 ] && [ "$(tty)" = /dev/tty1 ] && [ -z "${DISPLAY:-}" ] &&
   grep -qE '(^| )recovery.desktop=1( |$)' /proc/cmdline &&
   command -v startxfce4 >/dev/null && mkdir /run/recovery-x-started 2>/dev/null; then
    if grep -qE '(^| )recovery.software=1( |$)' /proc/cmdline; then
        export LIBGL_ALWAYS_SOFTWARE=1
    fi
    startx /usr/bin/startxfce4 -- :0 vt1 || echo 'Desktop unavailable. Continuing in the console.'
    recovery-help
fi

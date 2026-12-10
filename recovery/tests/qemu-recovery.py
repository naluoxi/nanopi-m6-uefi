#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Boot the actual ARM64 Live ISO and exercise recovery against disposable QEMU disks."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shlex
import socket
import subprocess
import sys
import tempfile
import threading
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "phase2a/tools"))
from qemu_setup import Qemu
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "phase3a/ipxe"))
from test_dns import DnsEndpoint


def invoke(command, *args, **kwargs):
    return subprocess.run(command, *args, **kwargs, check=True)


class RecoveryVm(Qemu):
    def start_live(self, label, iso, *, port=None, dns=None, victim=None, scratch=None, optical=True):
        self.run = self.output / label
        self.run.mkdir(parents=True)
        self.socket_dir = tempfile.TemporaryDirectory(prefix="m6-recovery-", dir="/tmp")
        sockets = Path(self.socket_dir.name)
        variables = self.run / "vars.fd"
        variables.write_bytes((self.firmware / "edk2-arm-vars.fd").read_bytes())
        command = [
            str(self.qemu), "-machine", "virt,accel=hvf,gic-version=3",
            "-cpu", "host", "-smp", "2", "-m", "3072", "-display", "none",
            "-no-reboot", "-monitor", "none", "-device", "virtio-gpu-pci,xres=1280,yres=1024",
            "-device", "qemu-xhci,id=xhci", "-device", "usb-kbd,bus=xhci.0",
            "-qmp", f"unix:{sockets / 'qmp.sock'},server=on,wait=off",
            "-chardev", f"socket,id=terminal,path={sockets / 'serial.sock'},server=on,wait=off,logfile=serial.log",
            "-serial", "chardev:terminal",
            "-drive", f"if=pflash,unit=0,format=raw,readonly=on,file={self.firmware / 'edk2-aarch64-code.fd'}",
            "-drive", f"if=pflash,unit=1,format=raw,file={variables}",
        ]
        if optical:
            command += ["-drive", f"if=none,media=cdrom,readonly=on,format=raw,id=live,file={iso}",
                        "-device", "virtio-scsi-pci,id=scsi", "-device", "scsi-cd,bus=scsi.0,drive=live,bootindex=1"]
        else:
            command += ["-drive", f"if=none,readonly=on,format=raw,id=live,file={iso}",
                        "-device", "virtio-blk-pci,drive=live,serial=M6LIVE,bootindex=1"]
        if victim:
            command += ["-drive", f"if=none,format=raw,id=victim,file={victim}",
                        "-device", "nvme,drive=victim,serial=M6SENTINEL"]
        if scratch:
            command += ["-drive", f"if=none,format=raw,id=scratch,file={scratch}",
                        "-device", "virtio-blk-pci,drive=scratch,serial=M6SCRATCH"]
        if port:
            command += dns.qemu_args(f"user,id=pxe,restrict=on,hostfwd=tcp:127.0.0.1:{port}-:22")
        else:
            command += ["-nic", "none"]
        (self.run / "command.json").write_text(json.dumps(command, indent=2) + "\n")
        with (self.run / "qemu.log").open("wb") as logfile:
            self.process = subprocess.Popen(command, cwd=self.run, stdout=logfile, stderr=logfile)
        self.connection = self.connect("qmp.sock")
        self.connection.settimeout(10)
        self.channel = self.connection.makefile("rwb")
        self.receive()
        self.qmp("qmp_capabilities")
        self.serial = self.connect("serial.sock")
        self.serial_reader = threading.Thread(target=self.drain_serial, args=(self.serial,))
        self.serial_reader.start()
        self.offset = 0

    def console_command(self, command, marker, timeout=30):
        log = self.run / "serial.log"
        offset = log.stat().st_size
        match = re.compile(rb"[\r\n]" + re.escape(marker.encode()) + rb"\r\n")
        self.uart((command + "\r").encode())
        end = time.monotonic() + timeout
        while time.monotonic() < end and self.process.poll() is None:
            if match.search(log.read_bytes()[offset:]):
                return
            time.sleep(0.15)
        raise TimeoutError(f"{marker!r} is absent from {log}")

    def verify_console(self):
        self.console_since("root@nanopi-recovery:~#", 150)
        self.console_command(
            "test \"$(findmnt -n -o FSTYPE /)\" = overlay && "
            "findmnt -n -t squashfs >/dev/null && "
            "findmnt -n -t tmpfs >/dev/null && "
            "test \"$(systemctl is-active multi-user.target)\" = active && "
            "echo RECOVERY_CONSOLE_OK",
            "RECOVERY_CONSOLE_OK")
        time.sleep(0.4)


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def digest(file):
    with file.open("rb") as src:
        return hashlib.file_digest(src, "sha256").hexdigest()


def ssh_options(key, hosts):
    return ["-o", "BatchMode=yes", "-o", "ConnectTimeout=5", "-o", "IdentitiesOnly=yes",
            "-o", f"UserKnownHostsFile={hosts}", "-o", "StrictHostKeyChecking=accept-new",
            "-i", str(key)]


def ssh_acceptance(vm, port, key):
    pub = key.with_suffix(".pub").read_text().strip()
    vm.console_command(
        "umask 077; mkdir -p /root/.ssh; printf '%s\\n' "
        + shlex.quote(pub) + " > /root/.ssh/authorized_keys; echo RECOVERY_TEST_KEY",
        "RECOVERY_TEST_KEY")
    opts = ssh_options(key, vm.run / "known_hosts")
    remote = ["ssh", *opts, "-p", str(port), "root@127.0.0.1"]
    content = b"NanoPi isolated recovery transfer\n"
    (vm.run / "upload.txt").write_bytes(content)
    with (vm.run / "ssh-test.log").open("wb") as log:
        invoke(remote + ["set -e; "
                         "test \"$(id -u)\" = 0; "
                         "ip -4 -brief address | grep -F '10.0.2.15/24'; "
                         f"dig +short +noedns +time=3 +tries=2 @{DnsEndpoint.address} {DnsEndpoint.name} A | tee /tmp/dns-result; "
                         f"grep -Fx {DnsEndpoint.result} /tmp/dns-result; "
                         "resolvectl status; "
                         "findmnt -n -o SOURCE,FSTYPE,OPTIONS /; lsblk -o NAME,TYPE,PARTLABEL"],
               stdout=log, stderr=subprocess.STDOUT)
        invoke(["scp", *opts, "-P", str(port), str(vm.run / "upload.txt"), "root@127.0.0.1:/tmp/m6-transfer"],
               stdout=log, stderr=subprocess.STDOUT)
        invoke(["scp", *opts, "-P", str(port), "root@127.0.0.1:/tmp/m6-transfer", str(vm.run / "download.txt")],
               stdout=log, stderr=subprocess.STDOUT)
        assert (vm.run / "download.txt").read_bytes() == content
        invoke(remote + ["bash -s"], input=(Path(__file__).with_name("storage-fixture.sh").read_bytes()),
               stdout=log, stderr=subprocess.STDOUT)
        log.write(b"PASS: public key login, remote commands, SCP upload/download and storage fixture.\n")


def prepare_victim(path, invalid=False):
    with path.open("wb") as disk:
        disk.truncate(64 * 1024**2)
        if invalid:
            disk.seek(510)
            disk.write(b"\x55\xaa")
            disk.seek(512)
            disk.write(b"EFI PART" + b"\xff" * 504)


def desktop_acceptance(output, iso, executable, firmware):
    sample = output / "desktop-scratch.raw"
    prepare_victim(sample)
    with RecoveryVm(output, output, executable, firmware) as vm:
        vm.start_live("desktop", iso, scratch=sample)
        vm.verify_console()
        vm.capture("local-console")
        vm.key(*"startx", "ret", delay=0.14)
        vm.console_command(
            "timeout 45 sh -c 'until pgrep -x xfce4-session && pgrep -x xfdesktop; do sleep 1; done' && "
            "echo XFCE_RUNNING", "XFCE_RUNNING", 50)
        time.sleep(2)
        vm.capture("xfce")
        vm.console_command(
            "export DISPLAY=:0; "
            "xfce4-terminal --disable-server >/tmp/desktop-terminal.log 2>&1 & sleep 2; "
            "pgrep -f '^xfce4-terminal' && echo XFCE_TERMINAL_RUNNING",
            "XFCE_TERMINAL_RUNNING")
        vm.capture("xfce-terminal")
        vm.console_command(
            "gparted /dev/disk/by-id/virtio-M6SCRATCH >/tmp/gparted.log 2>&1 & "
            "timeout 15 sh -c 'until pgrep -x gpartedbin; do sleep 1; done'; "
            "sleep 2; kill -0 $(pgrep -xo gpartedbin) && echo GPARTED_RUNNING",
            "GPARTED_RUNNING")
        vm.capture("gparted")
        vm.console_command("pkill -TERM -x xfce4-session; sleep 4; echo XFCE_EXITED", "XFCE_EXITED")
        vm.key("ctrl+alt+f1")
        vm.capture("console-after-xfce")
    (output / "results.txt").write_text("PASS: local console, on-demand XFCE, terminal, GParted with synthetic disk, and desktop exit.\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--desktop", action="store_true")
    parser.add_argument("--qemu-root", type=Path, default=Path("/opt/homebrew/opt/qemu"))
    args = parser.parse_args()
    output = args.out.resolve()
    output.mkdir(parents=True)
    iso = args.iso.resolve()
    qemu = args.qemu_root
    executable = qemu / "bin/qemu-system-aarch64"
    firmware = qemu / "share/qemu"
    if args.desktop:
        desktop_acceptance(output, iso, executable, firmware)
        return
    if args.smoke:
        with RecoveryVm(output, output, executable, firmware) as vm:
            vm.start_live("smoke", iso)
            vm.verify_console()
            vm.capture("console")
        return
    key = output / "hvf-only-id"
    invoke(["ssh-keygen", "-q", "-t", "ed25519", "-C", "recovery-hvf-test", "-N", "", "-f", str(key)])
    empty = output / "blank-nvme.raw"
    corrupt = output / "corrupt-nvme.raw"
    scratch = output / "scratch.raw"
    prepare_victim(empty)
    prepare_victim(corrupt, invalid=True)
    with scratch.open("wb") as disk:
        disk.truncate(3 * 1024**3)
    untouched = {path: digest(path) for path in (empty, corrupt)}
    port = free_port()
    dns = DnsEndpoint(output / "dns.log")
    try:
        with RecoveryVm(output, output, executable, firmware) as vm:
            vm.start_live("optical-network", iso, port=port, dns=dns, victim=corrupt, scratch=scratch)
            vm.verify_console()
            vm.console_command("touch /root/reset-at-next-boot; echo OVERLAY_WRITE_OK", "OVERLAY_WRITE_OK")
            vm.capture("linux-console")
            ssh_acceptance(vm, port, key)
            vm.uart(b"systemctl reboot\r")
            vm.process.wait(timeout=25)
    finally:
        dns.close()
    with RecoveryVm(output, output, executable, firmware) as vm:
        vm.start_live("hybrid-no-nvme", iso, optical=False)
        vm.verify_console()
        vm.console_command("test ! -e /root/reset-at-next-boot && test ! -e /dev/nvme0n1 && echo CLEAN_RAM_ONLY",
                           "CLEAN_RAM_ONLY")
        vm.capture("isolated-console")
    with RecoveryVm(output, output, executable, firmware) as vm:
        vm.start_live("blank-nvme-no-network", iso, victim=empty, optical=False)
        vm.verify_console()
        vm.console_command("test -b /dev/nvme0n1 && ! findmnt -n -S /dev/nvme0n1 && echo BLANK_NVME_UNMOUNTED",
                           "BLANK_NVME_UNMOUNTED")
    assert all(digest(path) == value for path, value in untouched.items())
    (output / "results.txt").write_text("PASS: Standard ARM64 UEFI optical and disk ISO boot, RAM OverlayFS reset, "
                                        "network and local operation, preserved empty and corrupt NVMe, and manual rescue tools.\n")
    key.unlink()


if __name__ == "__main__":
    main()

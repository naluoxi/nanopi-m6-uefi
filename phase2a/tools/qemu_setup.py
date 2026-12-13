#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Run the Phase 2A UEFI fixture in native Apple Silicon QEMU and record evidence."""

import argparse
import contextlib
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import threading
import time


class Qemu:
    def __init__(self, output, apps, qemu, firmware, *, serial_input=False, logo_disk=None, logo_assets=None, network=None, tls_ca=None, network_test=False, network_groups=False, recovery_disk=None, memory=512):
        self.output = output.resolve()
        self.output.mkdir(parents=True, exist_ok=True)
        self.apps = apps.resolve()
        self.qemu = qemu
        self.firmware = firmware
        self.serial_input = serial_input
        self.logo_disk = logo_disk
        self.logo_assets = logo_assets
        self.network = network
        self.tls_ca = tls_ca
        self.network_groups = network_groups
        self.network_test = network_test
        self.recovery_disk = recovery_disk
        self.memory = memory
        self.process = None
        self.connection = None
        self.channel = None
        self.serial = None
        self.serial_reader = None
        self.socket_dir = None
        self.offset = 0

    def start(self, run):
        self.run = self.output / run
        self.run.mkdir()
        esp = self.run / "esp"
        (esp / "EFI/BOOT").mkdir(parents=True)
        for name, target in (
            ("SetupFixture.efi", "EFI/BOOT/BOOTAA64.EFI"),
            ("SetupFixture.efi", "TARGETA.EFI"),
            ("SetupFixture.efi", "TARGETB.EFI"),
            ("NanoPiSetup.efi", "SETUP.EFI"),
            ("NanoPiBootPicker.efi", "PICKER.EFI"),
        ):
            shutil.copy2(self.apps / name, esp / target)
        if self.logo_disk is not None:
            shutil.copy2(self.apps / "LogoDxe.efi", esp / "LOGODXE.EFI")
            for asset in self.logo_assets.iterdir():
                shutil.copy2(asset, esp / asset.name)
        if self.network_groups:
            (esp / "NETGROUP").touch()
        if self.network_test:
            (esp / "NETTEST").touch()
        if self.tls_ca is not None:
            shutil.copy2(self.tls_ca, esp / "TLSCA.ESL")
        acceptance_volume = self.apps / "Acceptance.fv"
        if acceptance_volume.exists():
            shutil.copy2(acceptance_volume, esp / "ACCEPT.FV")

        # Deliberately create the entries out of sort order.
        directory = esp / "z-directory"
        directory.mkdir()
        (esp / "a-directory").mkdir()
        nested = directory / "a directory with a deliberately long name for the browser layout"
        nested.mkdir()
        shutil.copy2(self.apps / "SetupFixture.efi",
                     nested / "a long test program name that must stay intact even if the row is clipped.efi")
        for index in range(24):
            (nested / f"z-test-{index:02d}").mkdir()

        vars_fd = self.output / "variables.fd"
        if not vars_fd.exists():
            shutil.copyfile(self.firmware / "edk2-arm-vars.fd", vars_fd)
        # macOS limits Unix socket addresses to 103 bytes.
        self.socket_dir = tempfile.TemporaryDirectory(prefix="m6-uefi-", dir="/tmp")
        sockets = Path(self.socket_dir.name)
        command = [
            str(self.qemu), "-machine", "virt,accel=hvf,gic-version=3" + (",acpi=off" if self.recovery_disk else ""),
            "-cpu", "host", "-smp", "1", "-m", str(self.memory), "-display", "none",
            "-monitor", "none", "-qmp", f"unix:{sockets / 'qmp.sock'},server=on,wait=off",
            "-chardev", f"socket,id=terminal,path={sockets / 'serial.sock'},server=on,wait=off,logfile=serial.log",
            "-serial", "chardev:terminal", "-nic", "none", "-no-reboot",
            "-drive", f"if=pflash,unit=0,format=raw,readonly=on,file={self.firmware / 'edk2-aarch64-code.fd'}",
            "-drive", f"if=pflash,unit=1,format=raw,file={vars_fd}",
            "-drive", "if=none,format=raw,file=fat:rw:esp,id=esp",
            "-device", "virtio-blk-pci,drive=esp,bootindex=1",
            "-device", "virtio-gpu-pci,xres=1280,yres=1024",
            "-device", "qemu-xhci,id=xhci", "-device", "usb-kbd,bus=xhci.0",
        ]
        if isinstance(self.network, list):
            command += self.network
        elif self.network:
            command += ["-netdev", self.network, "-device", "virtio-net-pci,netdev=pxe"]
        if self.logo_disk is not None:
            command += ["-drive", f"if=none,format=raw,file={self.logo_disk.resolve()},id=resources",
                        "-device", "virtio-blk-pci,drive=resources"]
        if self.recovery_disk is not None:
            command += ["-drive", f"if=none,format=raw,readonly=on,file={self.recovery_disk.resolve()},id=recovery",
                        "-device", "virtio-blk-pci,drive=recovery,serial=M6EMMC"]
        if self.serial_input:
            index = command.index("-device", command.index("virtio-blk-pci,drive=esp,bootindex=1"))
            del command[index:index + 2]
        (self.run / "command.json").write_text(json.dumps(command, indent=2) + "\n")
        with (self.run / "qemu.log").open("wb") as log:
            self.process = subprocess.Popen(command, cwd=self.run, stdout=log, stderr=log)
        self.connection = self.connect("qmp.sock")
        self.connection.settimeout(10)
        self.channel = self.connection.makefile("rwb")
        self.receive()
        self.qmp("qmp_capabilities")
        if self.serial_input or self.recovery_disk is not None:
            self.serial = self.connect("serial.sock")
            self.serial_reader = threading.Thread(target=self.drain_serial, args=(self.serial,))
            self.serial_reader.start()
        self.offset = 0
        return self

    def connect(self, name):
        for _ in range(100):
            if self.process.poll() is not None:
                raise RuntimeError((self.run / "qemu.log").read_text())
            client = socket.socket(socket.AF_UNIX)
            try:
                client.connect(str(Path(self.socket_dir.name) / name))
                return client
            except OSError:
                client.close()
                time.sleep(0.05)
        raise TimeoutError(name)

    def receive(self):
        line = self.channel.readline()
        if not line:
            raise EOFError("QMP channel closed")
        return json.loads(line)

    def qmp(self, command, **args):
        message = {"execute": command}
        if args:
            message["arguments"] = args
        self.channel.write(json.dumps(message).encode() + b"\n")
        self.channel.flush()
        while True:
            response = self.receive()
            if "error" in response:
                raise RuntimeError(response["error"])
            if "return" in response:
                return response["return"]

    def key(self, *keys, delay=0.18):
        with (self.run / "actions.log").open("a") as log:
            for key in keys:
                log.write(key + "\n")
                self.qmp("send-key", keys=[{"type": "qcode", "data": part} for part in key.split("+")],
                         **{"hold-time": 70})
                time.sleep(delay)

    def uart(self, data):
        with (self.run / "actions.log").open("a") as log:
            log.write(f"serial {data!r}\n")
        self.serial.sendall(data)

    @staticmethod
    def drain_serial(connection):
        # QEMU logs the UART itself. Drain its socket so output cannot block input.
        with contextlib.suppress(OSError):
            while connection.recv(65536):
                pass

    def capture(self, name):
        ppm = self.run / (name + ".ppm")
        self.qmp("screendump", filename=ppm.name)
        png = ppm.with_suffix(".png")
        subprocess.run(["sips", "-s", "format", "png", str(ppm), "--out", str(png)],
                       check=True, stdout=subprocess.DEVNULL)
        ppm.unlink()
        return png

    def console_since(self, marker, timeout=20):
        find = marker.encode()
        log = self.run / "serial.log"
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if log.exists():
                data = log.read_bytes()
                index = data.find(find, self.offset)
                if index != -1:
                    self.offset = index + len(find)
                    return data[index:].decode(errors="replace")
            if self.process.poll() is not None:
                break
            time.sleep(0.15)
        raise TimeoutError(f"{marker!r} is absent from {log}")

    def close(self):
        if self.process is not None and self.process.poll() is None:
            with contextlib.suppress(Exception):
                if self.channel:
                    self.qmp("quit")
            try:
                self.process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.process.terminate()
                try:
                    self.process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    self.process.kill()
                    self.process.wait()
        for stream in (self.serial, self.channel, self.connection):
            if stream:
                stream.close()
        if self.serial_reader:
            self.serial_reader.join()
        if self.socket_dir:
            self.socket_dir.cleanup()

    def __enter__(self):
        return self

    def __exit__(self, *failure):
        self.close()


def config():
    brew = Path(subprocess.check_output(["brew", "--prefix", "qemu"], text=True).strip())
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apps", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--qemu", type=Path, default=Path(os.environ.get("NANOPI_QEMU", brew / "bin/qemu-system-aarch64")))
    parser.add_argument("--firmware", type=Path, default=brew / "share/qemu")
    parser.add_argument("--serial-only", action="store_true")
    return parser.parse_args()


def main():
    args = config()
    with Qemu(args.out, args.apps, args.qemu, args.firmware, serial_input=args.serial_only) as vm:
        vm.start("smoke")
        vm.console_since("FIXTURE MODE", 45)
        time.sleep(2)
        if args.serial_only:
            vm.uart(b"\x1b[C")
        else:
            vm.capture("main")
            vm.key("right", "right", "right")
            vm.capture("boot")


if __name__ == "__main__":
    main()

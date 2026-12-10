#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Run the FV-extracted network applications in Apple Silicon QEMU."""
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import os
import re
from pathlib import Path
import shutil
import ssl
import struct
import subprocess
import sys
import threading
import time
from uuid import UUID

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "phase2a/tools"))
from qemu_setup import Qemu, config
from test_qemu_setup import fresh, screen, select, state
from test_dns import DnsEndpoint


def run(*args):
    subprocess.run(args, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def prepare(root, apps, installer):
    files = root / "web"
    files.mkdir(parents=True)
    shutil.copy2(apps / "NetworkTarget.efi", files / "target.efi")
    for name, endpoint in (("chain", "http://10.0.2.100"), ("secure", "https://10.0.2.100"),
                           ("tftp", "tftp://10.0.2.2")):
        (files / (name + ".ipxe")).write_text(
            f"#!ipxe\necho NETBOOT SCRIPT EXECUTED\nchain --timeout 8000 {endpoint}/target.efi\n"
        )
    (files / "installer.ipxe").write_text(
        "#!ipxe\nkernel http://10.0.2.100/linux initrd=initrd.gz console=ttyAMA0,115200n8\n"
        "initrd http://10.0.2.100/initrd.gz\nboot\n"
    )
    if installer:
        for name in ("linux", "initrd.gz"):
            shutil.copy2(installer / name, files / name)

    ca_key = root / "ca.key"
    ca = root / "ca.pem"
    server_key = root / "server.key"
    server = root / "server.pem"
    request = root / "server.csr"
    extensions = root / "server.ext"
    extensions.write_text("subjectAltName=IP:10.0.2.100\nextendedKeyUsage=serverAuth\n")
    run("openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
        "-subj", "/CN=Isolated virt test CA", "-keyout", str(ca_key), "-out", str(ca))
    run("openssl", "req", "-newkey", "rsa:2048", "-nodes", "-subj", "/CN=10.0.2.100",
        "-keyout", str(server_key), "-out", str(request))
    run("openssl", "x509", "-req", "-in", str(request), "-CA", str(ca), "-CAkey",
        str(ca_key), "-CAcreateserial", "-out", str(server), "-days", "2", "-extfile", str(extensions))
    der = ssl.PEM_cert_to_DER_cert(ca.read_text())
    signature = UUID("a5c059a1-94e4-4aa7-87b5-ab155c2bf072").bytes_le
    owner = UUID("d4470581-8585-438e-9c8b-9cd716a5f8e7").bytes_le
    esl = root / "ca.esl"
    esl.write_bytes(signature + struct.pack("<III", 44 + len(der), 0, 16 + len(der)) + owner + der)
    ca_key.unlink()

    def handler(*args, **kwargs):
        return SimpleHTTPRequestHandler(*args, directory=files, **kwargs)

    plain = ThreadingHTTPServer(("127.0.0.1", 0), handler)
    https = ThreadingHTTPServer(("127.0.0.1", 0), handler)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    context.load_cert_chain(server, server_key)
    https.socket = context.wrap_socket(https.socket, server_side=True)
    for service in (plain, https):
        threading.Thread(target=service.serve_forever, daemon=True).start()
    server_key.unlink()
    nc = shutil.which("nc") or "/usr/bin/nc"
    isolated = (f"user,id=pxe,restrict=on,tftp={files},"
                f"guestfwd=tcp:10.0.2.100:80-cmd:{nc} 127.0.0.1 {plain.server_port},"
                f"guestfwd=tcp:10.0.2.100:443-cmd:{nc} 127.0.0.1 {https.server_port}")
    return isolated, esl, plain, https


def await_view(vm, marker, timeout=12):
    vm.console_since(marker, timeout)
    time.sleep(0.35)


def network_menu(vm):
    fresh(vm, "right", expect="Network Configuration")
    vm.key(*(["down"] * 6), "ret")
    await_view(vm, "Initialization timeout")


def item(vm, label):
    vm.offset = (vm.run / "serial.log").stat().st_size
    select(vm, label, start_row=5)
    time.sleep(0.35)


def configure(vm, *, enable=False, static=False, url=None, capture=False, mode=None):
    network_menu(vm)
    if capture:
        vm.capture("network-configuration")
        item(vm, "Ethernet controller status")
        await_view(vm, "MAC ")
        vm.capture("network-controller")
        vm.key("ret")
        time.sleep(0.4)
    if enable:
        item(vm, "iPXE Network Boot: Disabled")
        await_view(vm, "iPXE Network Boot: Enabled")
    mode = mode or ("Custom URL" if url else "Interactive Shell")
    if not any("iPXE boot method: " + mode in line for line in screen(vm).display):
        item(vm, "iPXE boot method:")
        await_view(vm, "Auto (DHCP/PXE)")
        select(vm, mode)
        await_view(vm, "iPXE boot method: " + mode)
    if static:
        item(vm, "IPv4 configuration: DHCP")
        await_view(vm, "IPv4 configuration: Static")
        for name, value in (("IP Address", "10.0.2.42"), ("Subnet Mask", "255.255.255.0"),
                            ("Gateway", "10.0.2.2"), ("DNS Server", "10.0.2.3")):
            item(vm, name)
            vm.key(*(["backspace"] * 7))
            enter(vm, value)
            vm.key("ret")
            await_view(vm, value)
    if url is not None:
        item(vm, "iPXE script URL:")
        value = screen(vm).display[5].strip()
        for _ in range(len(value)):
            vm.key("backspace", delay=0.10)
        enter(vm, url)
        vm.key("ret")
        await_view(vm, url)
    fresh(vm, "esc", "f10", expect="Save Changes")
    fresh(vm, "left", "ret")
    return state(vm)


def enter(vm, text):
    symbols = {".": "dot", ":": "shift+semicolon", "/": "slash", " ": "spc",
               "-": "minus", "_": "shift+minus", "=": "equal"}
    for character in text:
        vm.key(symbols.get(character, character), delay=0.10)


def open_picker(vm):
    fresh(vm, "f12", expect="F12 One-time Boot Menu")
    time.sleep(0.4)
    vm.capture("f12-network")
    select(vm, "iPXE Network Boot")
    await_view(vm, "Boot Override")
    fresh(vm, "left", "ret")


def boot_shell(vm):
    fresh(vm, "ret", expect="System model")
    fresh(vm, "left", "left", expect="iPXE Network Boot")
    fresh(vm, "down", "down", "down", "ret", expect="Boot Override")
    fresh(vm, "left", "ret", expect="iPXE initialising devices")
    vm.capture("ipxe-initializing")
    await_view(vm, "iPXE>", 22)
    vm.capture("ipxe-shell")


def send(vm, command, marker, *, graphical=True, timeout=22):
    vm.offset = (vm.run / "serial.log").stat().st_size
    if graphical:
        enter(vm, command)
        vm.key("ret")
    else:
        vm.uart((command + "\r").encode())
    await_view(vm, marker, timeout)


def close_run(vm):
    vm.close()
    vm.connection = vm.channel = vm.serial = None


def graphical(vm, installer, dns):
    vm.start("dhcp")
    await_view(vm, "System model", 40)
    saved = configure(vm, enable=True, capture=True)
    boot_shell(vm)
    send(vm, "ifstat", "net0:")
    send(vm, "show net0/ip", "10.0.2.15")
    vm.capture("dhcp-address")
    send(vm, "route", "10.0.2.15/255.255.255.0")
    send(vm, "chain http://10.0.2.100/chain.ipxe", "FIXTURE NETWORK EFI TARGET EXECUTED")
    vm.capture("http-chain")
    send(vm, "chain tftp://10.0.2.2/tftp.ipxe", "FIXTURE NETWORK EFI TARGET EXECUTED")
    vm.capture("tftp-chain")
    send(vm, "chain https://10.0.2.100/secure.ipxe", "FIXTURE NETWORK EFI TARGET EXECUTED")
    vm.capture("https-chain")
    if dns:
        send(vm, "set dns " + DnsEndpoint.address, "iPXE>")
        send(vm, "nslookup bootip " + DnsEndpoint.name, "iPXE>")
        send(vm, "show bootip", DnsEndpoint.result)
        vm.capture("dns-resolution")
        send(vm, "ping -c 1 " + DnsEndpoint.address, "seq=1")
    send(vm, "exit", "EFI program returned")
    fresh(vm, "ret", "esc")
    assert state(vm) == saved, "Tools changed persistent boot variables"
    open_picker(vm)
    await_view(vm, "iPXE>", 22)
    send(vm, "exit", "EFI program returned")
    fresh(vm, "ret", "esc")
    assert state(vm) == saved, "F12 changed persistent boot variables"
    close_run(vm)

    vm.start("static")
    await_view(vm, "System model", 40)
    saved = configure(vm, static=True)
    boot_shell(vm)
    send(vm, "show net0/ip", "10.0.2.42")
    vm.capture("static-address")
    send(vm, "chain http://10.0.2.100/chain.ipxe", "FIXTURE NETWORK EFI TARGET EXECUTED")
    send(vm, "chain http://10.0.2.100/missing.ipxe", "Not found")
    send(vm, "exit", "EFI program returned")
    fresh(vm, "ret", "esc")
    assert state(vm) == saved
    close_run(vm)

    if installer:
        installer_case(vm, enable=False)


def installer_case(vm, enable):
    vm.start("installer")
    await_view(vm, "System model", 40)
    configure(vm, enable=enable, url="http://10.0.2.100/installer.ipxe")
    open_picker(vm)
    await_view(vm, "Linux version", 120)
    await_view(vm, "Select a language", 120)
    vm.capture("debian-installer")


def uart_case(vm):
    def send(raw, expect):
        vm.offset = (vm.run / "serial.log").stat().st_size
        vm.uart(raw)
        await_view(vm, expect, 25)

    def arrows(sequence, count):
        for _ in range(count):
            vm.uart(sequence)
            time.sleep(0.18)

    vm.start("uart")
    await_view(vm, "System model", 40)
    send(b"\x1b[C", "Network Configuration")
    arrows(b"\x1b[B", 6)
    send(b"\r", "Initialization timeout")
    arrows(b"\x1b[B", 1)
    send(b"\r", "iPXE Network Boot: Enabled")
    arrows(b"\x1b[B", 11)
    send(b"\r", "Interactive Shell")
    arrows(b"\x1b[B", 2)
    send(b"\r", "iPXE boot method: Interactive Shell")
    send(b"\x1b", "Network Configuration")
    arrows(b"\x1b[D", 2)
    send(b"\r", "Save Changes")
    arrows(b"\x1b[D", 1)
    send(b"\r", "FIXTURE READY")
    send(b"\r", "System model")
    arrows(b"\x1b[D", 2)
    arrows(b"\x1b[B", 3)
    send(b"\r", "Boot Override")
    arrows(b"\x1b[D", 1)
    send(b"\r", "iPXE>")
    send(b"ifstat\r", "net0:")
    send(b"show net0/ip\r", "10.0.2.15")
    send(b"chain http://10.0.2.100/chain.ipxe\r", "FIXTURE NETWORK EFI TARGET EXECUTED")
    send(b"exit\r", "EFI program returned")


def negative(vm):
    vm.tls_ca = None
    vm.start("untrusted")
    await_view(vm, "System model", 40)
    saved = configure(vm, enable=True, url="https://10.0.2.100/secure.ipxe")
    open_picker(vm)
    await_view(vm, "NanoPi iPXE network boot failed", 40)
    await_view(vm, "EFI program returned")
    vm.capture("untrusted-tls-return")
    fresh(vm, "ret", "esc")
    assert state(vm) == saved
    close_run(vm)
    vm.network = None
    vm.start("no-nic")
    await_view(vm, "System model", 40)
    fresh(vm, "esc")
    state(vm)
    open_picker(vm)
    await_view(vm, "no firmware network interface", 15)
    await_view(vm, "EFI program returned")
    vm.capture("no-network-return")
    fresh(vm, "ret", "esc")
    state(vm)
    fresh(vm, "f12", expect="F12 One-time Boot Menu")
    time.sleep(0.4)
    select(vm, "Fixture disk A")
    fresh(vm, "left", "ret", expect="FIXTURE TARGET ENTERED")
    vm.capture("local-boot-after-network-failure")


def policy_case(vm):
    vm.start("variables")
    await_view(vm, "System model", 40)
    raw = (vm.run / "serial.log").read_bytes()
    number = int(re.search(rb"FIXTURE NETWORK OPTION ([0-9a-fA-F]{4}) Success", raw)[1], 16)

    saved = configure(vm, enable=True)
    fresh(vm, "ret", expect="System model")
    network_menu(vm)
    item(vm, "iPXE Network Boot: Enabled")
    await_view(vm, "iPXE Network Boot: Disabled")
    fresh(vm, "esc", "esc", expect="Discard Changes")
    fresh(vm, "left", "ret")
    assert state(vm) == saved

    fresh(vm, "ret", expect="System model")
    network_menu(vm)
    assert any("iPXE Network Boot: Enabled" in line for line in screen(vm).display)
    fresh(vm, "esc", "right", "right", "ret", expect="Boot Manager / BootOrder")
    lines = screen(vm).display
    pos = next(i for i, line in enumerate(lines) if "iPXE Network Boot" in line)
    fresh(vm, *(["down"] * (pos - 3)), *(["f5"] * saved[3].index(number)), expect="Boot Manager / BootOrder")
    vm.capture("ipxe-bootorder")
    fresh(vm, "esc", "down", "down", "ret", expect="Select BootNext")
    time.sleep(0.35)
    select(vm, "iPXE Network Boot")
    fresh(vm, "f10", expect="Save Changes")
    fresh(vm, "left", "ret")
    new = state(vm)
    assert new[2] == number, (number, new)
    prior = saved[3].copy()
    prior.remove(number)
    prior.insert(0, number)
    assert new[3] == prior, (prior, new)
    for key, source in (("n", "BootNext"), ("b", "BootOrder")):
        fresh(vm, key, expect=f"FIXTURE DISPATCH {source}")
        await_view(vm, "iPXE>", 22)
        vm.capture("dispatch-" + source.lower())
        send(vm, "exit", "FIXTURE NETWORK RETURN")
        await_view(vm, "System model")
        fresh(vm, "esc")
        persisted = state(vm)
        assert persisted[2] == 0xffff and persisted[3] == prior, persisted

    fresh(vm, "ret", expect="System model")
    fresh(vm, "f9", expect="Load Setup Defaults")
    fresh(vm, "left", "ret")
    await_view(vm, "System model")
    network_menu(vm)
    assert any("iPXE Network Boot: Disabled" in line for line in screen(vm).display)
    assert any("iPXE boot method: Auto (DHCP/PXE)" in line for line in screen(vm).display)
    vm.capture("ipxe-defaults")
    fresh(vm, "esc", "f10", expect="Save Changes")
    fresh(vm, "left", "ret")
    assert state(vm)[3] == prior
    fresh(vm, "f12", expect="F12 One-time Boot Menu")
    time.sleep(0.35)
    assert not any("iPXE Network Boot" in line for line in screen(vm).display)


def offline_shell_case(vm):
    vm.start("offline-shell")
    await_view(vm, "System model", 40)
    saved = configure(vm, enable=True, mode="Interactive Shell")
    open_picker(vm)
    await_view(vm, "Connection timed out", 25)
    await_view(vm, "iPXE>")
    send(vm, "ifstat", "net0:")
    vm.capture("shell-without-dhcp")
    send(vm, "exit", "EFI program returned")
    fresh(vm, "ret", "esc")
    assert state(vm) == saved


def main():
    location = os.environ.get("M6_NETBOOT_INSTALLER")
    installer = Path(location) if location else None
    args = config()
    network, ca, plain, https = prepare(args.out.resolve(), args.apps, installer)
    offline = os.environ.get("M6_NETBOOT_SHELL_OFFLINE")
    dns = DnsEndpoint(args.out / "dns.log") if offline or os.environ.get("M6_TEST_DNS") else None
    try:
        with Qemu(args.out, args.apps, args.qemu, args.firmware, serial_input=args.serial_only,
                  network=dns.qemu_args(None if offline else network) if dns else network, network_test=True, tls_ca=ca) as vm:
            if args.serial_only:
                uart_case(vm)
            elif offline:
                offline_shell_case(vm)
            elif os.environ.get("M6_NETBOOT_POLICY"):
                policy_case(vm)
            elif os.environ.get("M6_NETBOOT_INSTALLER_ONLY"):
                installer_case(vm, enable=True)
            elif os.environ.get("M6_NETBOOT_NEGATIVE"):
                negative(vm)
            else:
                graphical(vm, installer, dns)
    finally:
        if dns:
            dns.close()
        for service in (plain, https):
            service.shutdown()
            service.server_close()
    results = ("UART: Setup, DHCP, iPXE shell, HTTP and EFI return." if args.serial_only else
               "Interactive Shell after a DHCP timeout, then return with unchanged BootOrder." if offline else
               "Setup policy: discard, BootOrder, BootNext, defaults and disabled filtering." if os.environ.get("M6_NETBOOT_POLICY") else
               "Genuine Debian ARM64 netboot components reached the installer." if os.environ.get("M6_NETBOOT_INSTALLER_ONLY") else
               "Negative: untrusted TLS, no network interface and local fallback." if os.environ.get("M6_NETBOOT_NEGATIVE") else
               "Setup, SNP status, Tools/F12, DHCP, static IPv4, HTTP/TFTP/TLS EFI chain and return.")
    (args.out / "results.txt").write_text("PASS: " + results + "\n")


if __name__ == "__main__":
    main()

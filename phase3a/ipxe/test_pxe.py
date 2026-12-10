#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise the embedded Auto method with a private wire-level DHCP/ProxyDHCP server."""
import ipaddress
import json
import os
import struct

from test_dns import DnsEndpoint
from test_netboot import await_view, close_run, configure, open_picker, prepare, state
from qemu_setup import Qemu, config
from test_qemu_setup import fresh

def ip(text):
    return ipaddress.IPv4Address(text).packed

SERVER = ip("10.0.2.54")
PROXY = ip("10.0.2.55")
CLIENT = ip("10.0.2.15")
BROADCAST = ip("255.255.255.255")
TFTP = ip("10.0.2.2")
COOKIE = bytes.fromhex("63825363")

def option(number, payload):
    return bytes((number, len(payload))) + payload

def options(data):
    result = {}
    while data:
        number = data[0]
        data = data[1:]
        if not number:
            continue
        if number == 255 or not data or data[0] >= len(data):
            break
        length = data[0]
        result[number] = data[1:1 + length]
        data = data[1 + length:]
    return result


class PxeEndpoint(DnsEndpoint):
    result = "10.0.2.2"

    def __init__(self, log):
        self.scenario = "options"
        self.events = []
        super().__init__(log)

    def record(self, event):
        self.events.append(event)
        with self.log.with_name("dhcp-packets.jsonl").open("a") as out:
            out.write(json.dumps(event) + "\n")

    def offer(self, frame, payload, msg, server, has_address, boot_mode=None, port=67, pxe_item=None):
        response = bytearray(240)
        response[:8] = payload[:8]
        response[0] = 2
        response[8:12] = payload[8:12]
        response[28:44] = payload[28:44]
        response[236:] = COOKIE
        if has_address:
            response[16:20] = CLIENT
        opts = option(53, bytes((msg,))) + option(54, server)
        if has_address:
            opts += option(1, ip("255.255.255.0")) + option(3, TFTP)
            opts += option(6, ip(self.address)) + option(51, struct.pack("!I", 3600))
            opts += option(175, b"\x01\x01\x7f")  # Select this isolated server over SLIRP DHCP.
        if server == PROXY:
            opts += option(60, b"PXEClient")
        if boot_mode == "options":
            opts += option(66, self.name.encode()) + option(67, b"target.efi")
        elif boot_mode == "bootp":
            response[20:24] = TFTP
            response[108:118] = b"target.efi"
        elif boot_mode == "http":
            opts += option(67, b"http://10.0.2.100/chain.ipxe")
        elif boot_mode == "loop":
            opts += option(67, b"http://10.0.2.100/discovered.efi")
        elif boot_mode == "menu":
            title = b"ARM64 network target"
            vendor = option(6, b"\x07") + option(8, b"\x00\x07\x01" + PROXY)
            vendor += option(9, b"\x00\x07" + bytes((len(title),)) + title) + option(10, b"\x00")
            opts += option(43, vendor + b"\xff")
        if pxe_item:
            opts += option(43, option(71, pxe_item) + b"\xff")
        data = bytes(response) + opts + b"\xff"
        udp = struct.pack("!4H", port, 68, len(data) + 8, 0) + data
        dest = CLIENT if port == 4011 else BROADCAST
        mac = frame[6:12] if port == 4011 else b"\xff" * 6
        self.sock.sendto(self.datagram(mac, dest, server, 17, udp), self.peer)
        self.record({"server": str(ipaddress.IPv4Address(server)), "source_port": port,
                     "message": msg, "lease": has_address, "boot": boot_mode})

    def response(self, frame):
        if len(frame) >= 42 and frame[12:14] == b"\x08\x06" and frame[20:22] == b"\x00\x01":
            target = frame[38:42]
            if target in (SERVER, PROXY):
                hardware = frame[6:12]
                arp = frame[14:20] + b"\x00\x02" + self.mac + target + hardware + frame[28:32]
                return hardware + self.mac + b"\x08\x06" + arp
        if len(frame) >= 282 and frame[12:14] == b"\x08\x00" and frame[14] == 0x45 and frame[23] == 17:
            source, dest, length = struct.unpack("!HHH", frame[34:40])
            data = frame[42:34 + length]
            if source == 68 and dest in (67, 4011) and data[236:240] == COOKIE:
                opts = options(data[240:])
                architecture = opts.get(93, b"").hex()
                vendor = opts.get(60, b"").decode(errors="replace")
                request = opts.get(53, b"").hex()
                pxe_item = options(opts.get(43, b"")).get(71)
                self.record({"client": request, "destination_port": dest,
                             "arch": architecture, "vendor": vendor,
                             "user_class": opts.get(77, b"").decode(errors="replace"),
                             "scenario": self.scenario, "pxe_item": pxe_item.hex() if pxe_item else None})
                is_pxe_request = vendor.startswith("PXEClient:Arch:00011") or (
                    dest == 4011 and pxe_item is not None and vendor == "PXEClient"
                )
                if architecture != "000b" or not is_pxe_request:
                    return None
                direct = self.scenario if self.scenario not in ("proxy", "menu") else None
                if dest == 4011 and self.scenario in ("proxy", "menu"):
                    self.offer(frame, data, 5, PROXY, False, "http", port=4011, pxe_item=pxe_item)
                elif request == "01":
                    if self.scenario in ("proxy", "menu"):
                        self.offer(frame, data, 2, PROXY, False, "menu" if self.scenario == "menu" else None)
                    self.offer(frame, data, 2, SERVER, True, direct)
                elif dest == 67 and request == "03" and opts.get(54) == SERVER:
                    self.offer(frame, data, 5, SERVER, True, direct)
                return None
        return super().response(frame)


def main():
    args = config()
    network, _, plain, https = prepare(args.out.resolve(), args.apps, None)
    (args.out / "web" / "discovered.efi").write_bytes((args.apps / "IpxeSnp.efi").read_bytes())
    endpoint = PxeEndpoint(args.out / "dns.log")
    expected = {"options": "FIXTURE NETWORK EFI TARGET EXECUTED",
                "bootp": "FIXTURE NETWORK EFI TARGET EXECUTED",
                "http": "FIXTURE NETWORK EFI TARGET EXECUTED",
                "proxy": "FIXTURE NETWORK EFI TARGET EXECUTED",
                "menu": "FIXTURE NETWORK EFI TARGET EXECUTED",
                "loop": "iPXE chain refused to prevent a boot loop",
                "empty": "Nothing to boot"}
    try:
        with Qemu(args.out, args.apps, args.qemu, args.firmware,
                  network=endpoint.qemu_args(network), network_test=True) as vm:
            scenarios = os.environ.get("M6_PXE_SCENARIOS", ",".join(expected)).split(",")
            for count, scenario in enumerate(scenarios):
                marker = expected[scenario]
                endpoint.scenario = scenario
                begin = len(endpoint.events)
                vm.start(scenario)
                await_view(vm, "System model", 45)
                if count == 0:
                    before = configure(vm, enable=True, capture=True, mode="Auto (DHCP/PXE)")
                else:
                    fresh(vm, "esc")
                    before = state(vm)
                open_picker(vm)
                await_view(vm, "NanoPi Auto (DHCP/PXE)")
                await_view(vm, marker, 45)
                await_view(vm, "EFI program returned")
                vm.capture("auto-result")
                events = endpoint.events[begin:]
                assert any(e.get("client") == "01" and e["arch"] == "000b" and "iPXE" in e["user_class"]
                           for e in events), events
                if scenario in ("proxy", "menu"):
                    assert any(e.get("destination_port") == 4011 for e in events), events
                    assert any(e.get("source_port") == 4011 and e.get("message") == 5 and
                               not e["lease"] for e in events), events
                else:
                    assert any(e.get("message") == 5 and e["lease"] for e in events), events
                if scenario == "menu":
                    assert any(e.get("pxe_item") == "00070000" for e in events), events
                raw = (vm.run / "serial.log").read_text(errors="replace")
                assert "net0: 10.0.2.15/255.255.255.0" in raw, scenario
                assert raw.count("iPXE initialising devices") == 1, scenario
                if scenario == "menu":
                    assert "Booting from PXE menu" in raw
                assert ("FIXTURE NETWORK EFI TARGET EXECUTED" in raw) == (scenario not in ("loop", "empty"))
                fresh(vm, "ret", "esc")
                assert state(vm) == before
                close_run(vm)
    finally:
        endpoint.close()
        for service in (plain, https):
            service.shutdown()
            service.server_close()
    (args.out / "results.txt").write_text(
        "PASS: ARM64 Auto scenarios " + ", ".join(scenarios) + ".\n"
    )


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Small isolated Ethernet endpoint for the netboot harness's DNS check."""
import ipaddress
import socket
import struct
import threading


class DnsEndpoint:
    address = "10.0.2.53"
    name = "boot.m6.test"
    result = "10.0.2.100"
    mac = bytes.fromhex("020000000035")

    def __init__(self, log):
        self.log = log
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("127.0.0.1", 0))
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reservation:
            reservation.bind(("127.0.0.1", 0))
            self.peer = reservation.getsockname()
        self.sock.settimeout(0.2)
        self.running = True
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def qemu_args(self, network):
        port = self.sock.getsockname()[1]
        ip = [] if network is None else [
            "-netdev", network.replace("id=pxe,", "id=slirp,"),
            "-netdev", "hubport,id=local-ip,hubid=0,netdev=slirp",
        ]
        return ip + ["-netdev", f"socket,id=dnslink,udp=127.0.0.1:{port},localaddr=127.0.0.1:{self.peer[1]}",
                "-netdev", "hubport,id=local-dns,hubid=0,netdev=dnslink",
                "-netdev", "hubport,id=pxe,hubid=0", "-device", "virtio-net-pci,netdev=pxe"]

    @staticmethod
    def checksum(header):
        words = struct.unpack(f"!{len(header) // 2}H", header)
        total = sum(words)
        while total > 0xffff:
            total = (total & 0xffff) + (total >> 16)
        return total ^ 0xffff

    def response(self, frame):
        address = ipaddress.ip_address(self.address).packed
        if len(frame) < 42:
            return None
        hardware = frame[6:12]
        if frame[12:14] == b"\x08\x06" and frame[20:22] == b"\x00\x01" and frame[38:42] == address:
            arp = frame[14:20] + b"\x00\x02" + self.mac + address + hardware + frame[28:32]
            return hardware + self.mac + b"\x08\x06" + arp

        if frame[12:14] != b"\x08\x00" or frame[14] != 0x45 or frame[30:34] != address:
            return None
        if frame[23] == 1 and frame[34] == 8:
            size = struct.unpack_from("!H", frame, 16)[0]
            payload = frame[34:14 + size]
            reply = b"\0" * 4 + payload[4:]
            reply = reply[:2] + struct.pack("!H", self.checksum(reply)) + reply[4:]
            return self.datagram(hardware, frame[26:30], address, 1, reply)
        if frame[23] != 17:
            return None

        source, destination, length = struct.unpack("!HHH", frame[34:40])
        data = frame[42:34 + length]
        labels = b"".join(bytes([len(label)]) + label.encode() for label in self.name.split("."))
        question = labels + b"\0\0\1\0\1"
        if destination != 53 or len(data) < 12 or data[12:].lower() != question:
            return None

        result = ipaddress.ip_address(self.result).packed
        dns = data[:2] + struct.pack("!5H", 0x8180, 1, 1, 0, 0) + question
        dns += struct.pack("!HHHIH", 0xc00c, 1, 1, 60, len(result)) + result
        udp = struct.pack("!4H", 53, source, 8 + len(dns), 0) + dns
        self.log.write_text(f"{self.name} => {self.result}\n")
        return self.datagram(hardware, frame[26:30], address, 17, udp)

    def datagram(self, hardware, destination, address, protocol, payload):
        ip = struct.pack("!BBHHHBBH", 0x45, 0, 20 + len(payload), 0, 0, 64, protocol, 0)
        ip += address + destination
        ip = ip[:10] + struct.pack("!H", self.checksum(ip)) + ip[12:]
        return hardware + self.mac + b"\x08\x00" + ip + payload

    def serve(self):
        while self.running:
            try:
                packet, sender = self.sock.recvfrom(2048)
            except socket.timeout:
                continue
            if sender == self.peer:
                response = self.response(packet)
                if response is not None:
                    self.sock.sendto(response, sender)

    def close(self):
        self.running = False
        self.thread.join()
        self.sock.close()

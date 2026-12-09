"""Read a tcpdump capture and list the hosts a browser contacted (task 3.5).

Only names and addresses are read: DNS questions and answers, the server
name (SNI) in TLS ClientHello messages, the Host header of plain HTTP
requests, and the target of each new TCP connection or QUIC flow. No content
is decrypted or kept.

The capture is made with `tcpdump -i any`, so frames use Linux "cooked"
headers (SLL or SLL2); plain Ethernet and raw IP are read too.
"""
from __future__ import annotations

import ipaddress
import json
import struct
import urllib.parse
from dataclasses import dataclass, field
from pathlib import Path

LINKTYPE_ETHERNET = 1
LINKTYPE_RAW = 101
LINKTYPE_LINUX_SLL = 113
LINKTYPE_LINUX_SLL2 = 276
ETHERTYPE_IPV4 = 0x0800
ETHERTYPE_IPV6 = 0x86DD
TLS_HANDSHAKE = 0x16
CLIENT_HELLO = 0x01
SNI_EXTENSION = 0x0000
HTTP_METHODS = (b"GET ", b"POST ", b"HEAD ", b"PUT ", b"OPTIONS ", b"CONNECT ")


@dataclass
class Packet:
    time: float
    src: str
    dst: str
    protocol: str  # "tcp" or "udp"
    sport: int
    dport: int
    payload: bytes
    syn: bool = False
    seq: int = 0


@dataclass
class Contact:
    """One host, with how and when it was seen."""
    host: str
    first_seen: float
    sources: set[str] = field(default_factory=set)  # dns, tls-sni, http, tcp, quic
    ports: set[int] = field(default_factory=set)


def read_pcap(path: Path) -> tuple[int, list[tuple[float, bytes]]]:
    """Returns the link type and (time, frame) pairs of a classic pcap file."""
    data = path.read_bytes()
    if len(data) < 24:
        raise ValueError(f"{path}: not a pcap file (too short)")
    magic = data[:4]
    if magic in (b"\xd4\xc3\xb2\xa1", b"\x4d\x3c\xb2\xa1"):
        endian = "<"
    elif magic in (b"\xa1\xb2\xc3\xd4", b"\xa1\xb2\x3c\x4d"):
        endian = ">"
    else:
        raise ValueError(f"{path}: not a classic pcap file")
    nano = magic in (b"\x4d\x3c\xb2\xa1", b"\xa1\xb2\x3c\x4d")
    linktype = struct.unpack(endian + "I", data[20:24])[0]
    frames = []
    offset = 24
    while offset + 16 <= len(data):
        seconds, fraction, captured, _ = struct.unpack(endian + "IIII", data[offset:offset + 16])
        offset += 16
        frames.append((seconds + fraction / (1e9 if nano else 1e6), data[offset:offset + captured]))
        offset += captured
    return linktype, frames


def ip_payload(linktype: int, frame: bytes) -> tuple[int, bytes] | None:
    """Returns (ethertype, IP packet) for a frame, or None for other frames."""
    if linktype == LINKTYPE_LINUX_SLL2:
        if len(frame) < 20:
            return None
        return struct.unpack(">H", frame[0:2])[0], frame[20:]
    if linktype == LINKTYPE_LINUX_SLL:
        if len(frame) < 16:
            return None
        return struct.unpack(">H", frame[14:16])[0], frame[16:]
    if linktype == LINKTYPE_ETHERNET:
        if len(frame) < 14:
            return None
        return struct.unpack(">H", frame[12:14])[0], frame[14:]
    if linktype == LINKTYPE_RAW and frame:
        version = frame[0] >> 4
        return (ETHERTYPE_IPV4 if version == 4 else ETHERTYPE_IPV6), frame
    return None


def parse_packet(time: float, ethertype: int, packet: bytes) -> Packet | None:
    if ethertype == ETHERTYPE_IPV4 and len(packet) >= 20:
        header = (packet[0] & 0x0F) * 4
        total = struct.unpack(">H", packet[2:4])[0] or len(packet)
        proto = packet[9]
        src = str(ipaddress.IPv4Address(packet[12:16]))
        dst = str(ipaddress.IPv4Address(packet[16:20]))
        body = packet[header:total]
    elif ethertype == ETHERTYPE_IPV6 and len(packet) >= 40:
        proto = packet[6]
        src = str(ipaddress.IPv6Address(packet[8:24]))
        dst = str(ipaddress.IPv6Address(packet[24:40]))
        body = packet[40:40 + struct.unpack(">H", packet[4:6])[0]]
    else:
        return None
    if proto == 6 and len(body) >= 20:
        sport, dport, seq = struct.unpack(">HHI", body[0:8])
        offset = (body[12] >> 4) * 4
        flags = body[13]
        syn = bool(flags & 0x02) and not flags & 0x10
        return Packet(time, src, dst, "tcp", sport, dport, body[offset:], syn, seq)
    if proto == 17 and len(body) >= 8:
        sport, dport = struct.unpack(">HH", body[0:4])
        return Packet(time, src, dst, "udp", sport, dport, body[8:])
    return None


def _read_name(message: bytes, offset: int, depth: int = 0) -> tuple[str, int]:
    labels = []
    while offset < len(message):
        length = message[offset]
        if length == 0:
            return ".".join(labels), offset + 1
        if length & 0xC0 == 0xC0:
            if depth > 10 or offset + 1 >= len(message):
                raise ValueError("bad DNS name pointer")
            pointer = ((length & 0x3F) << 8) | message[offset + 1]
            name, _ = _read_name(message, pointer, depth + 1)
            labels.append(name)
            return ".".join(label for label in labels if label), offset + 2
        labels.append(message[offset + 1:offset + 1 + length].decode("ascii", "replace"))
        offset += 1 + length
    raise ValueError("DNS name runs past the message")


def parse_dns(message: bytes) -> tuple[bool, list[str], list[tuple[str, str]]]:
    """Returns (is_response, question names, (name, address) answers).

    Each answer's name is the question's name, not the record's: after a
    CNAME, the address belongs to the name the browser asked for.
    """
    if len(message) < 12:
        raise ValueError("DNS message too short")
    flags, questions, answers = struct.unpack(">HHH", message[2:8])
    offset = 12
    names = []
    for _ in range(questions):
        name, offset = _read_name(message, offset)
        offset += 4
        names.append(name.lower().rstrip("."))
    records = []
    for _ in range(answers):
        name, offset = _read_name(message, offset)
        rtype, _, _, length = struct.unpack(">HHIH", message[offset:offset + 10])
        offset += 10
        rdata = message[offset:offset + length]
        offset += length
        asked = names[0] if names else name.lower()
        if rtype == 1 and length == 4:
            records.append((asked, str(ipaddress.IPv4Address(rdata))))
        elif rtype == 28 and length == 16:
            records.append((asked, str(ipaddress.IPv6Address(rdata))))
    return bool(flags & 0x8000), names, records


def client_hello_sni(stream: bytes) -> str | None:
    """Returns the SNI of a TLS ClientHello at the start of `stream`, if any.

    `stream` is the client's first bytes on the connection, reassembled: a
    ClientHello with a post-quantum key share spans more than one segment.
    """
    if len(stream) < 5 or stream[0] != TLS_HANDSHAKE:
        return None
    record_length = struct.unpack(">H", stream[3:5])[0]
    body = stream[5:5 + record_length]
    if len(body) < 4 or body[0] != CLIENT_HELLO:
        return None
    offset = 4 + 2 + 32  # handshake header, version, random
    if offset >= len(body):
        return None
    offset += 1 + body[offset]  # session id
    if offset + 2 > len(body):
        return None
    offset += 2 + struct.unpack(">H", body[offset:offset + 2])[0]  # cipher suites
    if offset >= len(body):
        return None
    offset += 1 + body[offset]  # compression methods
    if offset + 2 > len(body):
        return None
    end = min(len(body), offset + 2 + struct.unpack(">H", body[offset:offset + 2])[0])
    offset += 2
    while offset + 4 <= end:
        ext_type, ext_length = struct.unpack(">HH", body[offset:offset + 4])
        offset += 4
        if ext_type == SNI_EXTENSION and ext_length >= 5:
            name_length = struct.unpack(">H", body[offset + 3:offset + 5])[0]
            return body[offset + 5:offset + 5 + name_length].decode("ascii", "replace").lower()
        offset += ext_length
    return None


def http_host(stream: bytes) -> str | None:
    if not stream.startswith(HTTP_METHODS):
        return None
    for line in stream.split(b"\r\n")[1:]:
        if not line:
            break
        if line.lower().startswith(b"host:"):
            host = line[5:].strip().decode("ascii", "replace").lower()
            return host.rsplit(":", 1)[0] if host.count(":") == 1 else host
    return None


def is_local(address: str) -> bool:
    return ipaddress.ip_address(address).is_loopback


# Docker's embedded resolver, used on user-defined networks. It redirects
# queries to another port, so DNS is recognised by this address as well.
DNS_SERVERS = ("127.0.0.11",)


def contacts(path: Path, dns_ports: tuple[int, ...] = (53,),
             dns_servers: tuple[str, ...] = DNS_SERVERS) -> dict[str, Contact]:
    """Lists the hosts the capture shows being contacted, keyed by host name.

    A connection whose address no DNS answer explains is listed by address.
    Traffic between local addresses (the local test server) is ignored,
    except DNS, which goes to the container's resolver on a loopback address.
    Only flows the browser opens count: a TCP connection from its SYN, a QUIC
    flow from its first packet to port 443.
    """
    linktype, frames = read_pcap(path)
    packets = []
    for time, frame in frames:
        layer = ip_payload(linktype, frame)
        if layer:
            packet = parse_packet(time, *layer)
            if packet:
                packets.append(packet)

    found: dict[str, Contact] = {}
    names_of: dict[str, str] = {}

    def note(host: str, time: float, source: str, port: int | None = None) -> None:
        contact = found.setdefault(host, Contact(host, time))
        contact.first_seen = min(contact.first_seen, time)
        contact.sources.add(source)
        if port:
            contact.ports.add(port)

    streams: dict[tuple, dict[int, bytes]] = {}
    first_time: dict[tuple, float] = {}
    for packet in packets:
        if packet.protocol == "udp" and (packet.dport in dns_ports or packet.sport in dns_ports
                                         or packet.dst in dns_servers
                                         or packet.src in dns_servers):
            try:
                response, names, answers = parse_dns(packet.payload)
            except (ValueError, struct.error):
                continue
            if response:
                for name, address in answers:
                    names_of.setdefault(address, name.rstrip("."))
            else:
                for name in names:
                    note(name, packet.time, "dns")
            continue
        if is_local(packet.src) and is_local(packet.dst):
            continue
        if packet.protocol == "tcp":
            key = (packet.src, packet.sport, packet.dst, packet.dport)
            if packet.syn:
                first_time.setdefault(key, packet.time)
            elif packet.payload and key in first_time:
                streams.setdefault(key, {}).setdefault(packet.seq, packet.payload)
        elif packet.protocol == "udp" and not is_local(packet.dst) and packet.dport == 443:
            key = (packet.src, packet.sport, packet.dst, packet.dport, "quic")
            first_time.setdefault(key, packet.time)

    for key, time in sorted(first_time.items(), key=lambda item: item[1]):
        dst, dport = key[2], key[3]
        if is_local(dst):
            continue
        if len(key) == 5:
            note(names_of.get(dst, dst), time, "quic", dport)
            continue
        segments = streams.get(key, {})
        stream = b"".join(segments[seq] for seq in sorted(segments))[:16384]
        name = client_hello_sni(stream) or http_host(stream)
        if name:
            note(name, time, "tls-sni" if stream[:1] == bytes([TLS_HANDSHAKE]) else "http", dport)
        else:
            note(names_of.get(dst, dst), time, "tcp", dport)
    return found


def netlog_requests(path: Path) -> dict[str, set[str]]:
    """Reads a Chromium net log: host -> {"METHOD scheme://host/path"}.

    Query strings are dropped. A host that was only preconnected (a socket
    opened ahead of a likely request, with no request sent) gets
    "preconnect scheme://host". A net log cut short by a crash is read as far
    as it goes.
    """
    text = Path(path).read_text(errors="replace")
    try:
        log = json.loads(text)
    except json.JSONDecodeError:
        log = json.loads(text.rstrip().rstrip(",") + "]}")
    names = {number: name for name, number in log["constants"]["logEventTypes"].items()}
    found: dict[str, set[str]] = {}
    for event in log.get("events", []):
        params = event.get("params") or {}
        url = params.get("url")
        if not isinstance(url, str) or "://" not in url:
            continue
        parts = urllib.parse.urlsplit(url)
        if parts.scheme not in ("http", "https", "ws", "wss") or not parts.hostname:
            continue
        name = names.get(event.get("type"), "")
        if name == "URL_REQUEST_START_JOB":
            label = f"{params.get('method', 'GET')} {parts.scheme}://{parts.hostname}{parts.path}"
        elif params.get("is_preconnect") or "PRECONNECT" in name:
            label = f"preconnect {parts.scheme}://{parts.hostname}"
        else:
            continue
        found.setdefault(parts.hostname.lower(), set()).add(label)
    return found


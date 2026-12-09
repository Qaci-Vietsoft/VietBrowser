"""Tests for the traffic test's capture reader and host list (task 3.5)."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import traffic_capture  # noqa: E402
import traffic_test  # noqa: E402

CLIENT, SERVER, RESOLVER = "172.19.0.2", "142.250.1.1", "127.0.0.11"


def ip4(text: str) -> bytes:
    return bytes(int(part) for part in text.split("."))


def ipv4_packet(src: str, dst: str, proto: int, body: bytes) -> bytes:
    header = struct.pack(">BBHHHBBH4s4s", 0x45, 0, 20 + len(body), 0, 0, 64, proto, 0,
                         ip4(src), ip4(dst))
    return header + body


def udp(src, sport, dst, dport, payload):
    return ipv4_packet(src, dst, 17, struct.pack(">HHHH", sport, dport, 8 + len(payload), 0)
                       + payload)


def tcp(src, sport, dst, dport, seq, payload=b"", syn=False):
    flags = 0x02 if syn else 0x18
    return ipv4_packet(src, dst, 6, struct.pack(">HHIIBBHHH", sport, dport, seq, 0, 0x50, flags,
                                                65535, 0, 0) + payload)


def dns_name(name: str) -> bytes:
    return b"".join(bytes([len(label)]) + label.encode() for label in name.split(".")) + b"\0"


def dns_query(name: str) -> bytes:
    return struct.pack(">HHHHHH", 1, 0x0100, 1, 0, 0, 0) + dns_name(name) + struct.pack(">HH", 1, 1)


def dns_answer(name: str, canonical: str, address: str) -> bytes:
    question = dns_name(name) + struct.pack(">HH", 1, 1)
    cname = struct.pack(">HHHIH", 0xC00C, 5, 1, 60, len(dns_name(canonical))) + dns_name(canonical)
    a_record = dns_name(canonical) + struct.pack(">HHIH", 1, 1, 60, 4) + ip4(address)
    return struct.pack(">HHHHHH", 1, 0x8180, 1, 2, 0, 0) + question + cname + a_record


def client_hello(server_name: str) -> bytes:
    name = server_name.encode()
    sni = struct.pack(">HHHBH", 0, len(name) + 5, len(name) + 3, 0, len(name)) + name
    padding = struct.pack(">HH", 21, 1500) + b"\0" * 1500  # spans two segments
    extensions = padding + sni  # SNI last, as extension order is randomised
    hello = (b"\x03\x03" + b"\0" * 32 + b"\0" + struct.pack(">H", 2) + b"\x13\x01" + b"\x01\0"
             + struct.pack(">H", len(extensions)) + extensions)
    handshake = b"\x01" + struct.pack(">I", len(hello))[1:] + hello
    return b"\x16\x03\x01" + struct.pack(">H", len(handshake)) + handshake


def write_pcap(packets: list[bytes]) -> Path:
    """Writes raw-IP frames (link type 101), one per second."""
    data = struct.pack("<IHHiIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, traffic_capture.LINKTYPE_RAW)
    for index, packet in enumerate(packets):
        data += struct.pack("<IIII", 1000 + index, 0, len(packet), len(packet)) + packet
    path = Path(tempfile.mkdtemp()) / "capture.pcap"
    path.write_bytes(data)
    return path


class CaptureTest(unittest.TestCase):
    def test_dns_tls_sni_split_across_segments_and_http(self):
        hello = client_hello("update.googleapis.com")
        path = write_pcap([
            udp(CLIENT, 40000, RESOLVER, 53, dns_query("update.googleapis.com")),
            udp(RESOLVER, 53, CLIENT, 40000,
                dns_answer("update.googleapis.com", "update.l.google.com", SERVER)),
            tcp(CLIENT, 50000, SERVER, 443, 1, syn=True),
            tcp(CLIENT, 50000, SERVER, 443, 2, hello[:1000]),
            tcp(CLIENT, 50000, SERVER, 443, 1002, hello[1000:]),
            tcp(SERVER, 443, CLIENT, 50000, 9, b"\x16\x03\x03server hello"),
            tcp(CLIENT, 50001, "93.184.215.14", 80, 1, syn=True),
            tcp(CLIENT, 50001, "93.184.215.14", 80, 2,
                b"GET /time HTTP/1.1\r\nHost: clients2.google.com\r\n\r\n"),
        ])
        found = traffic_capture.contacts(path)
        self.assertEqual({"update.googleapis.com", "clients2.google.com"}, set(found))
        self.assertEqual({"dns", "tls-sni"}, found["update.googleapis.com"].sources)
        self.assertEqual({"http"}, found["clients2.google.com"].sources)

    def test_quic_flow_is_named_after_the_question_not_the_cname(self):
        path = write_pcap([
            udp(RESOLVER, 53, CLIENT, 40000,
                dns_answer("rr4---sn-x.gvt1.com", "rr4.sn-x.gvt1.com", SERVER)),
            udp(CLIENT, 51000, SERVER, 443, b"\xc0quic initial"),
            udp(SERVER, 443, CLIENT, 51000, b"\xc0quic reply"),
        ])
        found = traffic_capture.contacts(path)
        self.assertEqual({"rr4---sn-x.gvt1.com"}, set(found))
        self.assertEqual({"quic"}, found["rr4---sn-x.gvt1.com"].sources)

    def test_replies_and_local_traffic_are_not_contacts(self):
        path = write_pcap([
            tcp(SERVER, 443, CLIENT, 50000, 9, b"\x16\x03\x03reply without our SYN"),
            tcp("127.0.0.1", 50002, "127.0.0.1", 8000, 1, syn=True),
        ])
        self.assertEqual({}, traffic_capture.contacts(path))

    def test_connection_without_name_is_listed_by_address(self):
        path = write_pcap([tcp(CLIENT, 50003, "203.0.113.7", 8443, 1, syn=True)])
        found = traffic_capture.contacts(path)
        self.assertEqual({"203.0.113.7"}, set(found))
        self.assertEqual({8443}, found["203.0.113.7"].ports)


class ClassifyTest(unittest.TestCase):
    ENTRIES = [
        {"host": "update.googleapis.com", "status": "listed"},
        {"host": "*.gvt1.com", "status": "pending", "decision": "0.4(d)"},
    ]

    def test_listed_pending_and_unlisted(self):
        self.assertEqual("listed", traffic_test.classify("update.googleapis.com", self.ENTRIES)[0])
        status, entry = traffic_test.classify("redirector.gvt1.com", self.ENTRIES)
        self.assertEqual(("pending", "0.4(d)"), (status, entry["decision"]))
        self.assertEqual("unlisted", traffic_test.classify("planted.example", self.ENTRIES)[0])

    def test_the_connection_list_is_valid(self):
        entries = traffic_test.load_list(traffic_test.CONNECTION_LIST)
        for entry in entries:
            self.assertIn(entry["status"], ("listed", "pending"), entry)
            for key in ("host", "purpose", "feature", "data_sent"):
                self.assertTrue(entry.get(key), (key, entry))
            if entry["status"] == "pending":
                self.assertTrue(entry.get("decision"), entry)
        self.assertEqual(len(entries), len({entry["host"] for entry in entries}))


if __name__ == "__main__":
    unittest.main()

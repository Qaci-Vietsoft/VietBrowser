"""Unit tests of the security server (add-scam-and-login-protection, tasks 4.2
and 5.1). Run: python3 -m unittest discover -s services/security-server/tests
"""
from __future__ import annotations

import base64
import hashlib
import importlib
import io
import json
import os
import random
import shutil
import subprocess
import sys
import tempfile
import unittest
import urllib.request
from contextlib import redirect_stderr
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from vbsecurity import breach, lists, proto, server, urlhash  # noqa: E402

CHROMIUM_PROTO = Path(os.environ.get("VB_CHROMIUM_ROOT", Path.home() / "vb-chromium")) / \
    "src/components/safe_browsing/core/browser/db/safebrowsing.proto"


def load_reference_protos():
    """safebrowsing_pb2 compiled from Chromium's .proto, or None."""
    if not CHROMIUM_PROTO.exists() or not shutil.which("protoc"):
        return None
    try:
        import google.protobuf  # noqa: F401
    except ImportError:
        return None
    out = Path(tempfile.mkdtemp(prefix="vbsecurity-pb2-"))
    subprocess.run(["protoc", f"-I{CHROMIUM_PROTO.parent}", f"--python_out={out}",
                    CHROMIUM_PROTO.name], check=True, cwd=CHROMIUM_PROTO.parent)
    sys.path.insert(0, str(out))
    return importlib.import_module("safebrowsing_pb2")


PB2 = load_reference_protos()


class ProtoTest(unittest.TestCase):
    def test_varints(self):
        for value in (0, 1, 127, 128, 300, 2**31, 2**63 - 1):
            encoded = proto.encode_varint(value)
            self.assertEqual(proto.decode_varint(encoded, 0), (value, len(encoded)))

    @unittest.skipIf(PB2 is None, "protoc or the protobuf library is not available")
    def test_update_request_from_the_reference_encoder(self):
        request = PB2.FetchThreatListUpdatesRequest()
        request.client.client_id = "vietbrowser"
        request.client.client_version = "156.0"
        item = request.list_update_requests.add()
        item.threat_type = PB2.SOCIAL_ENGINEERING
        item.platform_type = PB2.LINUX_PLATFORM
        item.threat_entry_type = PB2.URL
        item.state = b"\x01\x02"
        item.constraints.supported_compressions.extend([PB2.RAW, PB2.RICE])
        parsed = proto.parse_update_request(request.SerializeToString())
        self.assertEqual(parsed.client_id, "vietbrowser")
        self.assertEqual(len(parsed.lists), 1)
        self.assertEqual(parsed.lists[0].key, (5, 2, 1))
        self.assertEqual(parsed.lists[0].state, b"\x01\x02")
        self.assertEqual(parsed.lists[0].supported_compressions, [1, 2])

    @unittest.skipIf(PB2 is None, "protoc or the protobuf library is not available")
    def test_update_response_read_by_the_reference_decoder(self):
        prefixes = [b"aaaa", b"bbbb"]
        data = proto.update_response([proto.ListResponse(
            5, 2, 1, proto.FULL_UPDATE, b"state", hashlib.sha256(b"".join(prefixes)).digest(),
            additions=b"".join(prefixes))], 1800)
        response = PB2.FetchThreatListUpdatesResponse.FromString(data)
        self.assertEqual(response.minimum_wait_duration.seconds, 1800)
        item = response.list_update_responses[0]
        self.assertEqual((item.threat_type, item.platform_type, item.threat_entry_type),
                         (PB2.SOCIAL_ENGINEERING, PB2.LINUX_PLATFORM, PB2.URL))
        self.assertEqual(item.response_type, item.FULL_UPDATE)
        self.assertEqual(item.additions[0].compression_type, PB2.RAW)
        self.assertEqual(item.additions[0].raw_hashes.prefix_size, 4)
        self.assertEqual(item.additions[0].raw_hashes.raw_hashes, b"aaaabbbb")
        self.assertEqual(item.new_client_state, b"state")
        self.assertEqual(len(item.checksum.sha256), 32)

    @unittest.skipIf(PB2 is None, "protoc or the protobuf library is not available")
    def test_full_hash_round_trip(self):
        request = PB2.FindFullHashesRequest()
        request.client_states.append(b"s")
        request.threat_info.threat_types.append(PB2.SOCIAL_ENGINEERING)
        request.threat_info.platform_types.append(PB2.LINUX_PLATFORM)
        request.threat_info.threat_entry_types.append(PB2.URL)
        request.threat_info.threat_entries.add().hash = b"abcd"
        parsed = proto.parse_full_hash_request(request.SerializeToString())
        self.assertEqual(parsed.prefixes, [b"abcd"])
        self.assertEqual(parsed.threat_types, [5])
        self.assertEqual(parsed.platform_types, [2])
        data = proto.full_hash_response([proto.Match(5, 2, 1, b"x" * 32)], 0, 300)
        response = PB2.FindFullHashesResponse.FromString(data)
        self.assertEqual(response.matches[0].threat.hash, b"x" * 32)
        self.assertEqual(response.matches[0].threat_entry_type, PB2.URL)
        self.assertEqual(response.matches[0].cache_duration.seconds, 300)
        self.assertEqual(response.negative_cache_duration.seconds, 300)


class UrlHashTest(unittest.TestCase):
    def test_canonicalization(self):
        # Cases from the Safe Browsing v4 "URLs and hashing" documentation.
        cases = {
            "http://host/%25%32%35": ("host", "/%25", ""),
            "http://www.GOOgle.com/": ("www.google.com", "/", ""),
            "http://www.google.com/blah/..": ("www.google.com", "/", ""),
            "http://www.google.com/foo\tbar\rbaz\n2": ("www.google.com", "/foobarbaz2", ""),
            "http://www.google.com/q?r?": ("www.google.com", "/q", "?r?"),
            "http://...www.google.com.../": ("www.google.com", "/", ""),
            "http://www.google.com/#frag": ("www.google.com", "/", ""),
            "http://user:pass@host:8080/a//b": ("host", "/a/b", ""),
        }
        for url, expected in cases.items():
            self.assertEqual(urlhash.canonicalize(url), expected, url)

    def test_expressions(self):
        # From the documentation: http://a.b.c/1/2.html?param=1
        self.assertEqual(urlhash.expressions("http://a.b.c/1/2.html?param=1"), [
            "a.b.c/1/2.html?param=1", "a.b.c/1/2.html", "a.b.c/", "a.b.c/1/",
            "b.c/1/2.html?param=1", "b.c/1/2.html", "b.c/", "b.c/1/"])
        self.assertIn("scam.test/", urlhash.expressions("https://scam.test:8443/login?x=1"))


class ListStoreTest(unittest.TestCase):
    def setUp(self):
        self.store = lists.ListStore()
        self.scam = urlhash.full_hash("scam.test/")
        self.store.add(5, 1, [self.scam], "test")

    def request(self, state=b""):
        return proto.UpdateRequest(lists=[proto.ListRequest(5, 2, 1, state)])

    def first_list(self, data):
        listed = [v for n, w, v in proto.fields(data) if n == 1]
        return {n: v for n, w, v in proto.fields(listed[0])}

    def test_full_then_partial_update(self):
        first = self.first_list(self.store.update_response(self.request(), 60))
        self.assertEqual(first[4], proto.FULL_UPDATE)
        state = first[7]
        again = self.first_list(self.store.update_response(self.request(state), 60))
        self.assertEqual(again[4], proto.PARTIAL_UPDATE)
        self.assertNotIn(5, again)  # no additions

    def test_full_hash_matches_only_listed(self):
        request = proto.FullHashRequest(threat_types=[5], platform_types=[2],
                                        threat_entry_types=[1],
                                        prefixes=[self.scam[:4], b"zzzz"])
        matches = self.store.matches(request)
        self.assertEqual([m.full_hash for m in matches], [self.scam])

    def test_allowlist_removes_from_served(self):
        self.store.allow([self.scam])
        self.assertEqual(self.store.served_hashes(5, 1), [])


class BreachTest(unittest.TestCase):
    def test_padded_answer(self):
        data = breach.BreachData()
        data.add_password("password", 9)
        answer = data.range_answer("5BAA6", pad=True, rng=random.Random(1))
        lines = answer.split("\r\n")
        self.assertTrue(800 <= len(lines) <= 1000)
        self.assertIn("1E4C9B93F3F0682250B6CF8331B7EE68FD8:9", lines)
        self.assertEqual(sum(1 for l in lines if not l.endswith(":0")), 1)

    def test_unpadded_and_bad_prefix(self):
        data = breach.BreachData()
        self.assertEqual(data.range_answer("ABCDE", pad=False), "")
        with self.assertRaises(ValueError):
            data.range_answer("ABCD", pad=False)


class ServerTest(unittest.TestCase):
    def setUp(self):
        self.service = server.Service(test_mode=True, minimum_wait_seconds=60)
        self.stderr = io.StringIO()
        self._redirect = redirect_stderr(self.stderr)
        self._redirect.__enter__()
        self.httpd, _ = server.serve_in_thread(self.service)
        self.base = f"http://127.0.0.1:{self.httpd.server_port}"

    def tearDown(self):
        self.httpd.shutdown()
        self.httpd.server_close()
        self._redirect.__exit__(None, None, None)

    def get(self, path, headers=None):
        with urllib.request.urlopen(urllib.request.Request(self.base + path,
                                                           headers=headers or {})) as r:
            return r.status, r.read()

    def test_v4_update_over_http(self):
        self.service.add_urls("SOCIAL_ENGINEERING", "URL", ["http://scam.test/"], "site", "t")
        body = proto.Writer().message(3, proto.Writer().varint(1, 5).varint(2, 2)
                                      .varint(5, 1)).done()
        req = base64.urlsafe_b64encode(body).decode()
        status, data = self.get(f"/v4/threatListUpdates:fetch?$req={req}&$ct=application/x-protobuf",
                                {"X-HTTP-Method-Override": "POST"})
        self.assertEqual(status, 200)
        self.assertTrue(data)
        log = self.service.requests()
        self.assertEqual(log[-1]["endpoint"], "update")
        self.assertEqual(log[-1]["lists"][0]["threat_type"], 5)

    def test_breach_range_over_http(self):
        self.service.breach.add_password("password", 2)
        status, data = self.get("/breach/range/5BAA6", {"Add-Padding": "true"})
        self.assertEqual(status, 200)
        self.assertIn(b"1E4C9B93F3F0682250B6CF8331B7EE68FD8:2", data)
        self.assertGreaterEqual(data.count(b"\r\n") + 1, 800)

    # covers: phishing-protection/checks-reveal-no-visited-address (server side: D8 logging)
    def test_access_log_has_no_client_data(self):
        self.get("/breach/range/5BAA6", {"Add-Padding": "true"})
        try:
            self.get("/nothing?secret=1")
        except urllib.error.HTTPError:
            pass
        log = self.stderr.getvalue()
        self.assertIn("breach-range 200", log)
        self.assertNotIn("127.0.0.1", log)
        self.assertNotIn("5BAA6", log)
        self.assertNotIn("secret", log)

    def test_production_mode_records_nothing(self):
        self.service.test_mode = False
        self.get("/breach/range/5BAA6", {"Add-Padding": "true"})
        self.assertEqual(self.service.requests(), [])
        with self.assertRaises(urllib.error.HTTPError):
            self.get("/test/requests")


if __name__ == "__main__":
    unittest.main()

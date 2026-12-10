"""Unit tests of the security server (add-scam-and-login-protection, tasks 4.2
and 5.1). Run: python3 services/security-server/tests/test_vbsecurity.py
(or python3 -m unittest discover -s services/security-server/tests).
"""
from __future__ import annotations

import base64
import hashlib
import http.client
import importlib
import io
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
import urllib.error
import urllib.parse
import urllib.request
from contextlib import redirect_stderr
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from vbsecurity import breach, builder, feeds, lists, pages, proto, server, urlhash  # noqa: E402

REPO = ROOT.parents[1]
TOKENS = REPO / "design/vietsoft/tokens.json"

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


class ServerTestCase(unittest.TestCase):
    """A test-mode server in a thread, with its stderr captured."""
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


class ServerTest(ServerTestCase):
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



# --- Task 5.1: feeds, allowlist, clean set, schedule, logging ---------------------

SE_URL = (proto.THREAT_TYPES["SOCIAL_ENGINEERING"], proto.ENTRY_TYPES["URL"])


def site_hash(host: str) -> bytes:
    return urlhash.full_hash(host + "/")


def update_request(state: bytes = b"") -> bytes:
    """A v4 update request for SOCIAL_ENGINEERING/LINUX/URL, as Chromium's
    client builds it."""
    item = proto.Writer().varint(1, 5).varint(2, 2).varint(5, 1)
    if state:
        item.bytes(3, state)
    client = proto.Writer().bytes(1, b"vietbrowser").bytes(2, b"156.0")
    return proto.Writer().message(1, client).message(3, item).done()


def decode_update(data: bytes) -> tuple[dict, int]:
    """({(threat type, entry type): (response type, new state, prefixes)},
    minimum wait in seconds) of a v4 update response."""
    lists, wait = {}, 0
    for number, _, value in proto.fields(data):
        if number == 2:
            wait = {n: v for n, _, v in proto.fields(value)}.get(1, 0)
        if number != 1:
            continue
        item, prefixes = {}, set()
        for n, _, v in proto.fields(value):
            item[n] = v
            if n == 5:  # additions
                for an, _, av in proto.fields(v):
                    if an == 2:  # raw hashes
                        raw = {rn: rv for rn, _, rv in proto.fields(av)}
                        size, blob = raw.get(1, 4), raw.get(2, b"")
                        prefixes |= {blob[i:i + size] for i in range(0, len(blob), size)}
        lists[(item[1], item[2])] = (item.get(4), item.get(7, b""), prefixes)
    return lists, wait


def full_hash_request(prefixes) -> bytes:
    info = proto.Writer().varint(1, 5).varint(2, 2).varint(4, 1)
    for prefix in prefixes:
        info.message(3, proto.Writer().bytes(1, prefix))
    return proto.Writer().message(3, info).done()


def decode_full_hashes(data: bytes) -> list[bytes]:
    out = []
    for number, _, value in proto.fields(data):
        if number == 1:
            for n, _, v in proto.fields(value):
                if n == 3:
                    out += [tv for tn, _, tv in proto.fields(v) if tn == 1]
    return out


def write_feed(path: Path, entries: list) -> None:
    """Replaces a file feed's content in one step, as a source publishing."""
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps({"entries": entries}), encoding="utf-8")
    os.replace(temporary, path)


class FeedServerTestCase(unittest.TestCase):
    """A server in test mode, with the production minimum wait, and a list
    builder over two test feeds: a global one in memory and a Vietnamese one
    in a JSON file. stderr, where the server and the builder log, is
    captured."""

    CLEAN = ["https://vietcombank.com.vn/", "https://dichvucong.gov.vn/"]

    def setUp(self):
        self.stderr = io.StringIO()
        self._redirect = redirect_stderr(self.stderr)
        self._redirect.__enter__()
        self.addCleanup(self._redirect.__exit__, None, None, None)
        folder = Path(tempfile.mkdtemp(prefix="vbsecurity-feeds-"))
        self.addCleanup(shutil.rmtree, folder, True)
        self.vn_file = folder / "vn-feed.json"
        write_feed(self.vn_file, [])
        self.global_feed = feeds.MemoryFeed("test-global")
        self.global_feed.add("http://global-scam.test/")
        self.alerts_seen = []
        self.service = server.Service(test_mode=True)
        self.list_builder = builder.ListBuilder(
            self.service.lists, [self.global_feed, feeds.FileFeed("test-vn", self.vn_file)],
            builder.CleanSet(self.CLEAN), on_alert=[self.alerts_seen.append])
        self.service.builder = self.list_builder
        self.httpd, _ = server.serve_in_thread(self.service)
        self.port = self.httpd.server_port
        # Cleanups run last first: builder, server, files, stderr.
        self.addCleanup(self.httpd.server_close)
        self.addCleanup(self.httpd.shutdown)
        self.addCleanup(self.list_builder.stop)

    def get(self, path: str, headers=None) -> bytes:
        request = urllib.request.Request(f"http://127.0.0.1:{self.port}{path}",
                                         headers=headers or {})
        with urllib.request.urlopen(request, timeout=5) as answer:
            return answer.read()

    def call(self, endpoint: str, raw: bytes) -> bytes:
        """A v4 call as Chromium makes it: GET, with the request in "$req"."""
        req = base64.urlsafe_b64encode(raw).decode()
        return self.get(f"/v4/{endpoint}?$req={req}&$ct=application/x-protobuf",
                        {"X-HTTP-Method-Override": "POST"})

    def update(self, state: bytes = b"") -> tuple[dict, int]:
        return decode_update(self.call("threatListUpdates:fetch", update_request(state)))

    def full_hashes(self, prefixes) -> list[bytes]:
        return decode_full_hashes(self.call("fullHashes:find", full_hash_request(prefixes)))

    def served(self) -> set[bytes]:
        return set(self.service.lists.served_hashes(*SE_URL))


class VietnameseFeedTest(FeedServerTestCase):
    # covers: phishing-protection/vietnamese-scam-sites-covered#site-only-on-a-vietnamese-source
    # On a shortened schedule: one hour is scaled to one second. The builder
    # rebuilds every 0.25 s (15 minutes in production), and the spec's 2-hour
    # bound becomes 2 s. A browser updates at least every 60 minutes (1 s
    # here), so the server must serve the site within the remaining 1 s. The
    # test counts from when the source published the site, which is before
    # the server first received it, so it is stricter than the spec.
    def test_site_only_on_a_vietnamese_source(self):
        hour = 1.0
        self.list_builder.build()
        self.list_builder.start(builder.DEFAULT_REBUILD_SECONDS / 3600 * hour,
                                build_now=False)
        # A browser with up-to-date lists.
        _, state, prefixes = self.update()[0][SE_URL]
        global_prefix = site_hash("global-scam.test")[:4]
        scam = site_hash("lua-dao-vn.test")
        self.assertIn(global_prefix, prefixes)
        self.assertNotIn(scam[:4], prefixes)

        published = time.monotonic()
        write_feed(self.vn_file, [{"url": "https://lua-dao-vn.test/dang-nhap",
                                   "threat_type": "SOCIAL_ENGINEERING"}])
        while True:  # the browser asks for an update with its list state
            lists, wait = self.update(state)
            response_type, _, prefixes = lists[SE_URL]
            if scam[:4] in prefixes or time.monotonic() - published > 2 * hour:
                break
            time.sleep(0.02)
        served_after = time.monotonic() - published

        self.assertIn(scam[:4], prefixes, "the site never reached a v4 update")
        self.assertEqual(response_type, proto.FULL_UPDATE)
        self.assertIn(global_prefix, prefixes)
        self.assertLessEqual(served_after, 2 * hour - 1 * hour,
                             f"served {served_after:.2f} s after publication")
        self.assertLessEqual(wait, 3600)  # the browser is asked back within 60 minutes
        # The browser's full-hash lookup of the prefix confirms the warning.
        self.assertEqual(self.full_hashes([scam[:4]]), [scam])
        # The site is on the Vietnamese source only.
        self.assertEqual(self.service.lists.sources(*SE_URL, scam), {"test-vn"})
        # The production schedule fits the bound: one rebuild interval, then
        # at most 60 minutes until the browser's next update.
        self.assertLessEqual(builder.DEFAULT_REBUILD_SECONDS + 3600, 2 * 3600)
        self.assertLessEqual(server.DEFAULT_MINIMUM_WAIT, 3600)


class CleanSetTest(FeedServerTestCase):
    def test_clean_set_address_in_a_feed_is_held_back_with_an_alert(self):
        self.global_feed.add("http://scam-one.test/")
        self.list_builder.build()
        self.assertIn(site_hash("scam-one.test"), self.served())
        # The global feed's next update lists a real bank and a new scam site;
        # the Vietnamese feed's lists another scam site.
        self.global_feed.add("https://vietcombank.com.vn/")
        self.global_feed.add("http://scam-two.test/")
        write_feed(self.vn_file, ["http://vn-scam.test/"])
        report = self.list_builder.build()

        served = self.served()
        self.assertNotIn(site_hash("vietcombank.com.vn"), served)
        self.assertIn(site_hash("scam-one.test"), served)  # the feed's previous good list
        self.assertNotIn(site_hash("scam-two.test"), served)  # held back with its update
        self.assertIn(site_hash("vn-scam.test"), served)  # other feeds' updates go out
        prefixes = self.update()[0][SE_URL][2]
        self.assertNotIn(site_hash("vietcombank.com.vn")[:4], prefixes)
        self.assertIn(site_hash("vn-scam.test")[:4], prefixes)

        alerts = self.list_builder.alerts()
        self.assertEqual(report["alerts"], 1)
        self.assertEqual([(a.kind, a.source, a.list, a.listed, a.clean_address) for a in alerts],
                         [("clean-set", "test-global", "SOCIAL_ENGINEERING/URL",
                           "vietcombank.com.vn/", "https://vietcombank.com.vn/")])
        self.assertEqual(self.alerts_seen, alerts)  # the alert hook
        self.assertIn("ALERT clean-set: feed test-global lists vietcombank.com.vn/",
                      self.stderr.getvalue())
        health = json.loads(self.get("/health"))["builder"]
        self.assertEqual(health["alerts"], 1)
        self.assertTrue(health["feeds"]["test-global"]["held_back"])

        # Once the feed drops the address, its update goes out, with no new alert.
        self.global_feed.remove("https://vietcombank.com.vn/")
        self.list_builder.build()
        self.assertIn(site_hash("scam-two.test"), self.served())
        self.assertEqual(len(self.list_builder.alerts()), 1)
        self.assertFalse(self.list_builder.status()["feeds"]["test-global"]["held_back"])

    def test_broader_entry_that_would_warn_about_a_clean_address(self):
        # "com.vn/" would make the browser warn about every .com.vn site.
        write_feed(self.vn_file, ["http://com.vn/", "http://vn-scam.test/"])
        self.list_builder.build()
        self.assertEqual([(a.source, a.listed, a.clean_address)
                          for a in self.list_builder.alerts()],
                         [("test-vn", "com.vn/", "https://vietcombank.com.vn/")])
        self.assertNotIn(site_hash("com.vn"), self.served())
        # The feed had no good update before, so nothing of it is served yet.
        self.assertNotIn(site_hash("vn-scam.test"), self.served())
        self.assertIn(site_hash("global-scam.test"), self.served())


class AllowlistTest(FeedServerTestCase):
    def test_allowlisted_address_is_never_served(self):
        self.global_feed.add("http://cua-hang.test/")  # the whole shop, wrongly
        self.global_feed.add("http://cua-hang.test/khuyen-mai.html", scope="page")  # wrongly
        self.global_feed.add("http://cua-hang.test/lua-dao.html", scope="page")  # a scam page
        self.list_builder.build()
        state = self.update()[0][SE_URL][1]

        self.service.allow_urls(["http://cua-hang.test/khuyen-mai.html"])
        # The next update drops every entry that would warn about the
        # address, and nothing else.
        response_type, _, prefixes = self.update(state)[0][SE_URL]
        self.assertEqual(response_type, proto.FULL_UPDATE)
        self.assertNotIn(site_hash("cua-hang.test")[:4], prefixes)
        self.assertNotIn(urlhash.full_hash("cua-hang.test/khuyen-mai.html")[:4], prefixes)
        self.assertIn(urlhash.full_hash("cua-hang.test/lua-dao.html")[:4], prefixes)
        self.assertIn(site_hash("global-scam.test")[:4], prefixes)
        self.assertEqual(self.full_hashes([site_hash("cua-hang.test")[:4]]), [])

        # The builder applies it before the clean-set check: allowlisted
        # entries raise no alert, and allowlisting a clean-set address that a
        # feed lists releases that feed's held-back update.
        self.list_builder.build()
        self.assertEqual(self.list_builder.alerts(), [])
        self.global_feed.add("https://dichvucong.gov.vn/")
        self.global_feed.add("http://scam-three.test/")
        self.list_builder.build()
        self.assertNotIn(site_hash("scam-three.test"), self.served())
        self.assertEqual(len(self.list_builder.alerts()), 1)
        self.service.allow_urls(["https://dichvucong.gov.vn/"])
        self.list_builder.build()
        self.assertIn(site_hash("scam-three.test"), self.served())
        self.assertNotIn(site_hash("dichvucong.gov.vn"), self.served())
        self.assertEqual(len(self.list_builder.alerts()), 1)


class FeedTest(FeedServerTestCase):
    def test_failed_fetch_keeps_the_previous_entries_and_logs_no_message(self):
        self.list_builder.build()
        self.global_feed.fail = OSError("https://feed.example/v1?key=SECRET-KEY")
        report = self.list_builder.build()
        self.assertEqual(report["errors"], 1)
        self.assertIn(site_hash("global-scam.test"), self.served())
        self.assertEqual(self.list_builder.status()["feeds"]["test-global"]["last_error"],
                         "OSError")
        log = self.stderr.getvalue()
        self.assertIn("feed test-global: fetch failed (OSError)", log)
        self.assertNotIn("SECRET-KEY", log)
        self.assertNotIn("feed.example", log)

    def test_file_feed_entries_and_bad_entries(self):
        malware = proto.THREAT_TYPES["MALWARE_THREAT"]
        write_feed(self.vn_file, [
            "http://mot.test/",
            {"url": "http://hai.test/tai-ve.exe", "threat_type": "MALWARE_THREAT",
             "scope": "page"},
            {"url": "http://ba.test/", "threat_type": "NO_SUCH_LIST"},
            {"url": "http://bon.test/", "scope": "everything"},
            {"url": ""},
        ])
        self.list_builder.build()
        self.assertIn(site_hash("mot.test"), self.served())
        self.assertEqual(self.service.lists.served_hashes(malware, 1),
                         [urlhash.full_hash("hai.test/tai-ve.exe")])
        self.assertEqual(self.list_builder.status()["feeds"]["test-vn"]["bad_entries"], 3)
        # An entry the feed drops leaves the lists; entries added otherwise stay.
        self.service.add_urls("SOCIAL_ENGINEERING", "URL", ["http://mot.test/"], "site", "test")
        write_feed(self.vn_file, [])
        self.list_builder.build()
        self.assertEqual(self.service.lists.sources(*SE_URL, site_hash("mot.test")), {"test"})
        self.assertEqual(self.service.lists.served_hashes(malware, 1), [])


class NoAddressLoggedTest(FeedServerTestCase):
    # covers: phishing-protection/checks-reveal-no-visited-address (server side: D8
    # logging, "logs no IP addresses")
    def test_request_address_in_no_log(self):
        forwarded = "203.0.113.7"  # what a proxy in front would pass on
        client_ports = []

        def request(method, path, body=None, headers=None):
            connection = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
            connection.connect()
            client_ports.append(connection.sock.getsockname()[1])
            # The Host header names the server, which is also at 127.0.0.1
            # here: name it as the browser does, so that "127.0.0.1" in a log
            # can only be the client's address.
            sent = {"Host": "vbsecurity.test", "X-Forwarded-For": forwarded,
                    "Forwarded": f"for={forwarded}", "X-Real-IP": forwarded,
                    **(headers or {})}
            try:
                connection.request(method, path, body=body, headers=sent)
                answer = connection.getresponse()
                answer.read()
                return answer.status
            except (http.client.HTTPException, ConnectionError):
                return None  # the server dropped the connection
            finally:
                connection.close()

        def req(raw: bytes) -> str:
            return "?$req=" + base64.urlsafe_b64encode(raw).decode() + "&$ct=application/x-protobuf"

        self.list_builder.start(0.05)
        scam = site_hash("global-scam.test")
        statuses = {}
        for test_mode in (True, False):
            self.service.test_mode = test_mode
            statuses[test_mode] = [
                request("GET", "/v4/threatListUpdates:fetch" + req(update_request()),
                        headers={"X-HTTP-Method-Override": "POST"}),
                request("POST", "/v4/fullHashes:find", body=full_hash_request([scam[:4]])),
                request("GET", "/breach/range/5BAA6"),
                request("GET", "/health"),
                request("GET", "/nothing?secret=1"),
                request("POST", "/v4/fullHashes:find", headers={"Content-Length": "abc"}),
                request("POST", "/v4/fullHashes:find", headers={"Content-Length": "-1"}),
                request("POST", "/test/lists", body=b"[]"),  # test mode: an unexpected error
            ]
            # An error that escapes the handler reaches socketserver's report.
            with mock.patch.object(server.Handler, "_dispatch",
                                   side_effect=RuntimeError(f"from {forwarded}")):
                statuses[test_mode].append(request("GET", "/health"))
        self.list_builder.stop()
        self.assertEqual(statuses[True], [200, 200, 200, 200, 404, 400, 400, 500, None])
        self.assertEqual(statuses[False], [200, 200, 200, 200, 404, 400, 400, 404, None])

        stderr = self.stderr.getvalue()
        records = self.service.requests()
        # The logs did record the requests and errors...
        for line in ("GET v4-update 200", "POST v4-full-hashes 200", "GET breach-range 200",
                     "POST v4-full-hashes 400", "POST test/lists error AttributeError at ",
                     " error RuntimeError at ", " entries from feeds, "):
            self.assertIn(line, stderr)
        self.assertEqual([r["endpoint"] for r in records],
                         ["update", "full_hash", "breach", "other", "bad-request",
                          "bad-request", "error"])
        self.assertTrue(all(r["headers"]["X-Forwarded-For"] == "[removed]"
                            for r in records if "headers" in r))
        # ...and no client address, in either mode.
        everything = "\n".join([stderr, json.dumps(records), json.dumps(self.service.health()),
                                repr(self.list_builder.alerts())])
        self.assertNotIn("127.0.0.1", everything)
        self.assertNotIn(forwarded, everything)
        self.assertEqual(len(client_ports), 18)
        for port in client_ports:
            self.assertIsNone(re.search(rf"(?<!\d){port}(?!\d)", everything), port)


# --- Task 4.4: the pages a warning links to ---------------------------------------

class PagesTest(ServerTestCase):
    def page(self, path, data=None):
        request = urllib.request.Request(self.base + path, data=data)
        try:
            with urllib.request.urlopen(request) as r:
                return r.status, dict(r.headers), r.read().decode("utf-8")
        except urllib.error.HTTPError as error:
            return error.code, dict(error.headers), error.read().decode("utf-8")

    def test_help_page_in_the_interface_language(self):
        for hl, lang, heading in (("vi", "vi", "<h1>Bảo vệ"), ("vi-VN", "vi", "<h1>Bảo vệ"),
                                  ("en-US", "en", "<h1>Protection"), ("", "en", "<h1>Protection"),
                                  ("fr", "en", "<h1>Protection")):
            status, headers, text = self.page(f"/help/safe-browsing?hl={hl}")
            self.assertEqual(status, 200, hl)
            self.assertIn(f'<html lang="{lang}">', text, hl)
            self.assertIn(heading, text, hl)
            self.assertIn("default-src 'none'", headers["Content-Security-Policy"])
            self.assertNotIn("<script", text)
        # The other language's file is linked by its address here.
        _, _, english = self.page("/help/safe-browsing?hl=en")
        self.assertIn('href="/help/safe-browsing?hl=vi"', english)
        self.assertNotIn(".md", english)

    def test_help_page_names_are_checked(self):
        for path in ("/help/nothing", "/help/..%2F..%2FREADME", "/help/Safe-Browsing",
                     "/help/safe-browsing.en.md"):
            status, _, _ = self.page(path)
            self.assertEqual(status, 404, path)

    # covers: phishing-protection/warning-pages-link-to-vietbrowser-and-the-data-provider (server side: the report page names the list's source)
    def test_report_page_names_the_list_and_its_source(self):
        self.service.add_urls("SOCIAL_ENGINEERING", "URL", ["http://scam.test/"], "site",
                              "test-feed-vn")
        url = urllib.parse.quote("http://scam.test/dang-nhap", safe="")
        status, _, text = self.page(f"/report?url={url}&hl=en-US")
        self.assertEqual(status, 200)
        self.assertIn("http://scam.test/dang-nhap", text)
        self.assertIn("scam and phishing sites. Source: test-feed-vn.", text)
        _, _, vietnamese = self.page(f"/report?url={url}&hl=vi")
        self.assertIn("danh sách trang web lừa đảo của VietBrowser. Nguồn: test-feed-vn.",
                      vietnamese)
        _, _, clean = self.page("/report?url=" + urllib.parse.quote("http://ok.test/", safe=""))
        self.assertIn("not on VietBrowser's lists now", clean)
        # Allowlisted: no longer said to be listed.
        self.service.allow_urls(["http://scam.test/"])
        _, _, allowed = self.page(f"/report?url={url}")
        self.assertIn("not on VietBrowser's lists now", allowed)

    def test_report_page_escapes_the_address(self):
        url = urllib.parse.quote('http://x.test/"><script>alert(1)</script>', safe="")
        _, _, text = self.page(f"/report?url={url}")
        self.assertNotIn("<script>", text)
        self.assertIn("&lt;script&gt;", text)
        for bad in ("javascript:alert(1)", "ftp://x.test/", "x" * 3000):
            _, _, text = self.page("/report?url=" + urllib.parse.quote(bad, safe=""))
            self.assertIn("No address was given.", text, bad[:20])

    def test_report_received_without_the_address_in_any_log(self):
        reported = "http://wrongly-listed.test/trang"
        for test_mode in (True, False):
            self.service.test_mode = test_mode
            form = urllib.parse.urlencode({"url": reported, "comment": "Trang của tôi",
                                           "hl": "vi"}).encode()
            status, _, text = self.page("/report", data=form)
            self.assertEqual(status, 200)
            self.assertIn("Cảm ơn bạn", text)
        self.assertEqual([r["url"] for r in self.service.reports], [reported, reported])
        self.assertEqual(self.service.reports[0]["comment"], "Trang của tôi")
        self.assertNotIn("127.0.0.1", json.dumps(self.service.reports))
        self.assertEqual(self.service.health()["reports"], 2)
        log = self.stderr.getvalue()
        self.assertIn("POST report 200", log)
        self.assertNotIn("wrongly-listed", log)
        self.assertNotIn("127.0.0.1", log)
        # A form without a usable address is refused and kept nowhere.
        status, _, _ = self.page("/report", data=b"url=javascript%3Ax&comment=x")
        self.assertEqual(status, 400)
        self.assertEqual(len(self.service.reports), 2)

    def test_report_form_size_is_capped(self):
        status, _, _ = self.page("/report", data=b"url=http%3A%2F%2Fa.test%2F&comment=" +
                                 b"x" * 10000)
        self.assertEqual(status, 400)
        self.assertEqual(self.service.reports, [])

    def test_production_mode_keeps_no_page_visits(self):
        self.service.test_mode = False
        self.page("/help/safe-browsing?hl=vi")
        self.page("/report?url=" + urllib.parse.quote("http://scam.test/", safe=""))
        self.assertEqual(self.service.requests(), [])
        log = self.stderr.getvalue()
        self.assertIn("GET help 200", log)
        self.assertIn("GET report 200", log)
        self.assertNotIn("scam.test", log)


def relative_luminance(colour: str) -> float:
    channels = [int(colour.lstrip("#")[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    r, g, b = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in channels]
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def contrast_ratio(a: str, b: str) -> float:
    high, low = sorted((relative_luminance(a), relative_luminance(b)), reverse=True)
    return (high + 0.05) / (low + 0.05)


class PageStyleTest(PagesTest):
    """The pages in the VietSoft style (add-vietsoft-visual-identity, D6)."""

    EXPECTED_CSP = ("default-src 'none'; style-src 'self'; font-src 'self'; img-src 'self'; "
                    "form-action 'self'; base-uri 'none'; frame-ancestors 'none'")

    def every_page(self):
        """(name, status, headers, html) of every page the server shows."""
        self.service.add_urls("SOCIAL_ENGINEERING", "URL", ["http://scam.test/"], "site",
                              "test-feed-vn")
        url = urllib.parse.quote("http://scam.test/dang-nhap", safe="")
        form = urllib.parse.urlencode({"url": "http://scam.test/", "hl": "vi"}).encode()
        for name, path, data in (
                ("help vi", "/help/safe-browsing?hl=vi", None),
                ("help en", "/help/safe-browsing?hl=en", None),
                ("help not found", "/help/nothing?hl=vi", None),
                ("report", f"/report?url={url}&hl=vi", None),
                ("report without address", "/report?hl=en", None),
                ("report received", "/report", form),
                ("report refused", "/report", b"url=javascript%3Ax")):
            yield (name, *self.page(path, data))

    # covers: visual-identity/page-resources-from-vietbrowsers-own-server#strict-content-policy
    def test_strict_content_policy_and_no_inline_style_or_script(self):
        for name, status, headers, text in self.every_page():
            with self.subTest(page=name, status=status):
                self.assertEqual(headers["Content-Security-Policy"], self.EXPECTED_CSP)
                self.assertNotIn("unsafe-inline", headers["Content-Security-Policy"])
                self.assertEqual(headers["X-Content-Type-Options"], "nosniff")
                for inline in (r"<script", r"<style", r"\sstyle=", r"javascript:",
                               r"<[^>]*\son[a-z]+="):  # event-handler attributes
                    self.assertIsNone(re.search(inline, text), inline)
                # Every resource the page loads is one of this server's assets.
                resources = re.findall(r'<(?:link|img)\b[^>]*?(?:href|src)="([^"]+)"', text)
                self.assertEqual(len(resources), 2, resources)
                for resource in resources:
                    self.assertTrue(resource.startswith("/assets/"), resource)
                    self.assertIn(resource[len("/assets/"):], pages.assets().values())

    def test_pages_use_the_vietsoft_markup(self):
        pages_by_name = {name: text for name, _, _, text in self.every_page()}
        for name, text in pages_by_name.items():
            with self.subTest(page=name):
                self.assertIn('<header class="topbar"><span class="brand"><img class="brand-logo"',
                              text)
                self.assertIn('alt="" width="32" height="32">VietBrowser</span></header>', text)
                self.assertIn('<main><div class="card">', text)
                self.assertNotIn("<blockquote", text)
        self.assertIn('<p class="msg warn"><span>', pages_by_name["report"])
        self.assertIn('<p class="msg warn"><span><strong>', pages_by_name["help vi"])
        self.assertIn('<label for="comment">', pages_by_name["report"])
        self.assertIn('<button type="submit">', pages_by_name["report"])

    def fetch(self, path, data=None):
        """status, headers and body bytes."""
        request = urllib.request.Request(self.base + path, data=data)
        try:
            with urllib.request.urlopen(request) as r:
                return r.status, dict(r.headers), r.read()
        except urllib.error.HTTPError as error:
            return error.code, dict(error.headers), error.read()

    def test_assets_are_the_generated_files_with_their_types_and_caching(self):
        files = pages.assets()
        self.assertEqual(len(files), 12, sorted(files))  # 9 fonts, stylesheet, logo, licence
        self.assertEqual(sorted(n for n in files if n.endswith(".woff2")),
                         sorted(f"be-vietnam-pro-{subset}-{weight}-normal.woff2"
                                for subset in ("latin", "latin-ext", "vietnamese")
                                for weight in (400, 500, 700)))
        types = {".css": "text/css; charset=utf-8", ".woff2": "font/woff2",
                 ".svg": "image/svg+xml", ".txt": "text/plain; charset=utf-8"}
        for name, file in files.items():
            with self.subTest(file=file):
                status, headers, body = self.fetch(f"/assets/{file}")
                self.assertEqual(status, 200)
                self.assertEqual(headers["Content-Type"], types[Path(file).suffix])
                self.assertEqual(headers["Content-Security-Policy"], "default-src 'none'")
                self.assertEqual(headers["X-Content-Type-Options"], "nosniff")
                hashed = file != name
                self.assertEqual(headers["Cache-Control"],
                                 "public, max-age=31536000, immutable" if hashed else "no-cache")
                self.assertTrue(body == (pages.STATIC_DIR / file).read_bytes())
                if hashed:
                    self.assertIn(hashlib.sha256(body).hexdigest()[:10], file)
                if file.endswith(".woff2"):  # copied byte for byte from the pack
                    self.assertTrue(body == (REPO / "design/vietsoft/fonts" / name).read_bytes())
        self.assertEqual(files["OFL-be-vietnam-pro.txt"], "OFL-be-vietnam-pro.txt")
        self.assertEqual((pages.STATIC_DIR / "OFL-be-vietnam-pro.txt").read_bytes(),
                         (REPO / "design/vietsoft/licenses/OFL-be-vietnam-pro.txt").read_bytes())

    def test_only_the_listed_assets_are_served(self):
        weight_800 = "be-vietnam-pro-latin-800-normal.woff2"
        for path in ("/assets/", "/assets/assets.json", "/assets/page.css",
                     "/assets/vietbrowser.svg", f"/assets/{weight_800}",
                     "/assets/../pages.py", "/assets/%2e%2e/pages.py",
                     "/assets/..%2Fpages.py", "/assets/static/assets.json"):
            with self.subTest(path=path):
                status, headers, _ = self.fetch(path)
                self.assertEqual(status, 404)
                self.assertEqual(headers["Cache-Control"], "no-store")
        stylesheet = pages.assets()["page.css"]
        status, _, _ = self.fetch(f"/assets/{stylesheet}", data=b"x")  # POST
        self.assertEqual(status, 404)

    def test_stylesheet_has_the_dark_block_and_vietbrowsers_departures(self):
        css = (pages.STATIC_DIR / pages.assets()["page.css"]).read_text(encoding="utf-8")
        rules = re.sub(r"/\*.*?\*/", "", css, flags=re.S)  # without comments
        for present in ("@media (prefers-color-scheme: dark) {\n  :root {",
                        "input[type=text], textarea { border-color: var(--vs-muted-fg); }",
                        "input:focus-visible, textarea:focus-visible { outline: 3px solid "
                        "var(--vs-ring); outline-offset: 3px;",
                        ":focus-visible { outline:3px solid var(--vs-ring); outline-offset:3px;",
                        "a:not([class]) { color: var(--vs-secondary); }"):
            self.assertTrue(present in rules, present)
        for absent in ("data-theme", "outline:none", "url(http", "@import", "//fonts."):
            self.assertFalse(absent in rules, absent)
        for file in pages.assets().values():
            if file.endswith(".woff2"):
                self.assertTrue(f'url("/assets/{file}")' in rules, file)

    # covers: visual-identity/accessible-vietbrowser-pages#form-field-boundary
    def test_page_colours_meet_wcag_aa_in_light_and_dark(self):
        """Every colour pair the stylesheet uses, from design/vietsoft/tokens.json."""
        entries = {e["name"]: e["value"] for e in json.loads(TOKENS.read_text())["color"]["tokens"]}

        def colour(name, theme):
            if name.startswith("#"):
                return name
            value = entries[name]
            return value[theme] if isinstance(value, dict) else value

        text, boundary = 4.5, 3.0
        pairs = {  # what: (foreground, background, minimum), per theme where they differ
            "body text on the card": ("vs-fg", "vs-card", text),
            "headings and labels on the card": ("vs-heading", "vs-card", text),
            "the name in the top bar": ("vs-heading", "vs-bg", text),
            "secondary text (.muted) on the card": ("vs-muted-fg", "vs-card", text),
            "code and the address box": ("vs-heading", "vs-muted", text),
            "button text": ("vs-on-primary", "vs-primary-strong", text),
            "text in the comment field": ("vs-heading", "vs-bg", text),
            "notice text (.msg.warn)": ("vs-wait-fg", "vs-wait-bg", text),
            "comment field border on the card": ("vs-muted-fg", "vs-card", boundary),
            "comment field border on its own background": ("vs-muted-fg", "vs-bg", boundary),
            "comment field border when hovered": ("vs-secondary", "vs-card", boundary),
            "focus outline on the card": ("vs-ring", "vs-card", boundary),
        }
        themed = {
            # In light mode a link in a notice takes the notice's text colour
            # (.msg a); in dark mode the dark link colour wins, as in the pack.
            "light": {"links on the card": ("vs-primary-strong", "vs-card", text),
                      "button text when hovered": ("#ffffff", "vs-heading", text)},
            "dark": {"links on the card": ("vs-secondary", "vs-card", text),
                     "links in a notice": ("vs-secondary", "vs-wait-bg", text),
                     "button text when hovered": ("#0e0c29", "vs-primary", text)},
        }
        for theme in ("light", "dark"):
            for what, (fg, bg, minimum) in {**pairs, **themed[theme]}.items():
                with self.subTest(theme=theme, pair=what):
                    ratio = contrast_ratio(colour(fg, theme), colour(bg, theme))
                    self.assertGreaterEqual(
                        ratio, minimum,
                        f"{theme}: {what}: {colour(fg, theme)} on {colour(bg, theme)} "
                        f"is {ratio:.2f}:1")
        # The pack's own field border would fail: the reason for the departure.
        self.assertLess(contrast_ratio(colour("vs-border", "light"), colour("vs-card", "light")),
                        boundary)


if __name__ == "__main__":
    unittest.main()

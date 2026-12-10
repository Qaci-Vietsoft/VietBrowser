"""Tests for fork/scripts/security_test.py (add-scam-and-login-protection,
task 4.2).

Run: python3 -m unittest discover -s fork/scripts/tests

These cover the parts that need no browser: the DevTools-protocol client over
a pipe (against a stand-in browser process that answers on fd 4), the page
server, the synthetic lists, and the check that looks for addresses in the
list server's request log. The test itself runs against a build:
security_test.py --target linux-dev.
"""

from __future__ import annotations

import base64
import json
import sys
import tempfile
import textwrap
import unittest
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import security_test  # noqa: E402
from vbsecurity import urlhash  # noqa: E402  (path set by security_test)

# A stand-in for the browser: reads NUL-separated DevTools messages on fd 3
# and answers each on fd 4, as --remote-debugging-pipe does.
FAKE_BROWSER = textwrap.dedent("""
    import json, os, sys
    buffer = b""
    while True:
        chunk = os.read(3, 65536)
        if not chunk:
            break
        buffer += chunk
        while b"\\0" in buffer:
            raw, buffer = buffer.split(b"\\0", 1)
            message = json.loads(raw)
            method = message["method"]
            if method == "Browser.close":
                os.write(4, json.dumps({"id": message["id"], "result": {}}).encode() + b"\\0")
                sys.exit(0)
            if method == "Fail.me":
                answer = {"id": message["id"], "error": {"message": "no such method"}}
            else:
                # An event first, which the client must skip.
                os.write(4, json.dumps({"method": "Some.event", "params": {}}).encode() + b"\\0")
                answer = {"id": message["id"],
                          "result": {"echo": method, "session": message.get("sessionId")}}
            os.write(4, json.dumps(answer).encode() + b"\\0")
""")


class BrowserPipeTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        # An executable script, since Browser passes --remote-debugging-pipe as
        # the first argument, which the stand-in ignores.
        script = Path(self.tmp.name) / "fake_browser"
        script.write_text(f"#!{sys.executable}\n" + FAKE_BROWSER)
        script.chmod(0o755)
        self.browser = security_test.Browser(script, [], {},
                                             Path(self.tmp.name) / "log")

    def tearDown(self) -> None:
        self.browser.close()
        self.tmp.cleanup()

    def test_answers_are_matched_to_requests_and_events_skipped(self) -> None:
        self.assertEqual(self.browser.send("Target.getTargets")["echo"], "Target.getTargets")
        result = self.browser.send("Runtime.evaluate", {"expression": "1"}, session="S1")
        self.assertEqual(result, {"echo": "Runtime.evaluate", "session": "S1"})

    def test_events_are_kept_in_order(self) -> None:
        self.browser.send("Target.getTargets")
        self.browser.send("Page.enable")
        self.assertEqual([e["method"] for e in self.browser.events], ["Some.event"] * 2)

    def test_an_error_answer_raises(self) -> None:
        with self.assertRaisesRegex(security_test.TestFailure, "no such method"):
            self.browser.send("Fail.me")

    def test_close_ends_the_process(self) -> None:
        self.browser.close()
        self.assertEqual(self.browser.process.returncode, 0)


class PageServerTest(unittest.TestCase):
    def test_pages_and_downloads(self) -> None:
        server = security_test.PageServer()
        try:
            base = f"http://127.0.0.1:{server.port}"
            request = urllib.request.Request(base + "/trang", headers={"Host": "ok.test"})
            with urllib.request.urlopen(request, timeout=10) as answer:
                self.assertIn(b"<title>ok.test</title>", answer.read())
            request = urllib.request.Request(base + "/cai-dat.exe",
                                             headers={"Host": "files.test"})
            with urllib.request.urlopen(request, timeout=10) as answer:
                self.assertIn("attachment", answer.headers["Content-Disposition"])
                self.assertTrue(answer.read().startswith(b"MZ"))
            self.assertEqual(server.requests, ["ok.test/trang", "files.test/cai-dat.exe"])
        finally:
            server.close()


class ListsTest(unittest.TestCase):
    def test_colliding_hash_shares_only_the_prefix(self) -> None:
        test = security_test.SecurityTest(Path("/nonexistent"), Path(tempfile.gettempdir()),
                                          set())
        try:
            test.seed_lists()
            real = urlhash.full_hash(urlhash.site_expression(security_test.COLLIDE_URL))
            self.assertEqual(test.collide_fake[:4], real[:4])
            self.assertTrue(all(a != b for a, b in zip(test.collide_fake[4:], real[4:])))
            served = test.service.lists.served_hashes(5, 1)
            self.assertIn(test.collide_fake, served)
            self.assertNotIn(real, served)
            scam = urlhash.full_hash(urlhash.site_expression(security_test.SCAM_URL))
            self.assertIn(scam, served)
            download = urlhash.full_hash(urlhash.site_expression(security_test.DOWNLOAD_URL))
            self.assertIn(download, test.service.lists.served_hashes(7, 1))
        finally:
            test.close()


class RequestTextTest(unittest.TestCase):
    def test_finds_an_address_in_the_decoded_bytes_not_the_base64(self) -> None:
        entry = {"endpoint": "update", "time": "x",
                 "raw": base64.b64encode(b"\x0a\x05scam.test").decode()}
        self.assertIn("scam.test", security_test.request_text(entry))
        clean = {"endpoint": "update", "raw": base64.b64encode(b"\x08\x05").decode()}
        self.assertNotIn("test", security_test.request_text(clean))
        self.assertEqual(json.loads(security_test.request_text({"endpoint": "e"})),
                         {"endpoint": "e"})


if __name__ == "__main__":
    unittest.main()

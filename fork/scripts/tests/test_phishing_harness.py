"""Unit tests of phishing_harness.py's liveness check (task 1.3). The harness
itself is exercised against a built browser by `phishing_harness.py selftest`."""
from __future__ import annotations

import socket
import sys
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import phishing_harness  # noqa: E402


class Answer(BaseHTTPRequestHandler):
    def do_GET(self):  # noqa: N802
        self.server.hosts.append(self.headers.get("Host"))
        self.send_response(404)  # any answer means the site is live
        self.send_header("Content-Length", "0")
        self.end_headers()

    def log_message(self, *args):
        pass


class LivenessTest(unittest.TestCase):
    def setUp(self):
        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0), Answer)
        self.httpd.hosts = []
        Thread(target=self.httpd.serve_forever, daemon=True).start()
        self.port = self.httpd.server_address[1]

    def tearDown(self):
        self.httpd.shutdown()
        self.httpd.server_close()

    def test_any_answer_is_live(self):
        live, detail = phishing_harness.liveness(f"http://127.0.0.1:{self.port}/x")
        self.assertEqual((live, detail), (True, "HTTP 404"))

    def test_connect_to_keeps_the_site_name(self):
        live, _ = phishing_harness.liveness("http://scam.test/dang-nhap",
                                            ("127.0.0.1", self.port))
        self.assertTrue(live)
        self.assertEqual(self.httpd.hosts, ["scam.test"])

    def test_closed_port_and_unknown_name_are_dead(self):
        with socket.socket() as s:  # a port nobody listens on
            s.bind(("127.0.0.1", 0))
            closed = s.getsockname()[1]
        self.assertEqual(phishing_harness.liveness(f"http://127.0.0.1:{closed}/")[0], False)
        live, detail = phishing_harness.liveness("http://no-such-host.invalid/", timeout=5)
        self.assertFalse(live)
        self.assertTrue(detail)

    def test_tls_failure_on_a_plain_server_is_dead(self):
        live, detail = phishing_harness.liveness("https://x.test/", ("127.0.0.1", self.port),
                                                 timeout=5)
        self.assertFalse(live)
        self.assertIn("Error", detail)


if __name__ == "__main__":
    unittest.main()

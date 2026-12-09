"""Tests for fork/scripts/smoke_test.py (task 2.6).

Run: python3 -m unittest discover -s fork/scripts/tests

These cover the parts that need no browser: the HTTPS test server and its
certificate, the process lookup, and crash detection in the log. The smoke
test itself runs against a build: smoke_test.py --target linux-dev.
"""

from __future__ import annotations

import base64
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import smoke_test  # noqa: E402


@unittest.skipUnless(shutil.which("openssl"), "needs openssl")
class ServerTest(unittest.TestCase):
    def test_serves_pages_over_tls_with_the_test_certificate(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            cert, key, spki = smoke_test.make_certificate(Path(tmp))
            self.assertEqual(len(base64.b64decode(spki)), 32)  # a SHA-256 hash
            server = smoke_test.Server(cert, key)
            self.addCleanup(server.close)
            context = ssl.create_default_context(cafile=str(cert))  # trust only this certificate
            port = int(server.url.rsplit(":", 1)[1])
            with socket.create_connection(("127.0.0.1", port), timeout=5) as raw, \
                    context.wrap_socket(raw, server_hostname="127.0.0.1") as tls:
                tls.sendall(b"GET /tab HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n")
                reply = b""
                while chunk := tls.recv(4096):
                    reply += chunk
            self.assertIn(b"200", reply.split(b"\r\n")[0])
            self.assertIn(smoke_test.PAGES["/tab"].encode(), reply)
            self.assertEqual(server.requests, [{"path": "/tab", "tls": "TLSv1.3", "status": 200}])


class ProcessAndCrashTest(unittest.TestCase):
    def test_finds_processes_by_profile(self) -> None:
        profile = Path(tempfile.gettempdir()) / "vb-smoke-test-profile-marker"
        proc = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(30)",
                                 f"--user-data-dir={profile}"])
        self.addCleanup(proc.wait)
        self.addCleanup(proc.kill)
        self.assertIn(proc.pid, smoke_test.browser_processes(profile))
        proc.kill()
        proc.wait()
        self.assertNotIn(proc.pid, smoke_test.browser_processes(profile))

    def test_crash_lines_are_detected(self) -> None:
        crashed = ("[1:1:1209/195448.124585:ERROR:chrome_debug_urls.cc:167] Intentionally crashing\n"
                   "Received signal 11 SEGV_MAPERR 000000000000\n")
        quiet = "[1:1:1209/195418.766289:ERROR:ui/gl/egl_util.cc:92] eglInitialize: no X display\n"
        self.assertEqual(smoke_test.CRASH_RE.findall(crashed), ["Received signal 11"])
        self.assertEqual(smoke_test.CRASH_RE.findall(quiet), [])


if __name__ == "__main__":
    unittest.main()

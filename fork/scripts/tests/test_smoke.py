"""Tests for fork/scripts/smoke_test.py (task 2.6).

Run: python3 -m unittest discover -s fork/scripts/tests

These cover the parts that need no browser: the HTTPS test server and its
certificate, the process lookup (with the processes a browser process starts),
crash detection in the log, and the history lookup of the quit step. The smoke
test itself runs against a build: smoke_test.py --target linux-dev.
"""

from __future__ import annotations

import base64
import hashlib
import shutil
import socket
import sqlite3
import ssl
import subprocess
import sys
import tempfile
import time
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


class CertificateTest(unittest.TestCase):
    def test_spki_hash_matches_openssl(self) -> None:
        if not shutil.which("openssl"):
            self.skipTest("openssl is not installed")
        with tempfile.TemporaryDirectory() as tmp:
            cert, key, spki = smoke_test.make_certificate(Path(tmp))
            public = subprocess.run(["openssl", "x509", "-in", str(cert), "-pubkey", "-noout"],
                                    check=True, capture_output=True).stdout
            der = subprocess.run(["openssl", "pkey", "-pubin", "-outform", "der"], input=public,
                                 check=True, capture_output=True).stdout
            self.assertEqual(spki, base64.b64encode(hashlib.sha256(der).digest()).decode())
            # A certificate made beforehand gives the same hash.
            self.assertEqual(smoke_test.certificate_from(Path(tmp)), (cert, key, spki))

    def test_certificate_from_needs_both_files(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(smoke_test.SetupError):
                smoke_test.certificate_from(Path(tmp))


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

    @unittest.skipUnless(Path("/proc/self/stat").exists(), "needs /proc")
    def test_process_tree_includes_children_without_the_marker(self) -> None:
        # A parent with the profile marker starts a child without it, as the
        # GPU process starts its broker.
        profile = Path(tempfile.gettempdir()) / "vb-smoke-test-profile-tree"
        parent = subprocess.Popen(
            [sys.executable, "-c",
             "import subprocess, sys, time;"
             "child = subprocess.Popen([sys.executable, '-c', 'import time; time.sleep(30)']);"
             "print(child.pid, flush=True); time.sleep(30)",
             f"--user-data-dir={profile}"], stdout=subprocess.PIPE, text=True)
        self.addCleanup(parent.stdout.close)
        self.addCleanup(parent.wait)
        self.addCleanup(parent.kill)
        child = int(parent.stdout.readline())
        self.addCleanup(lambda: subprocess.run(["kill", "-9", str(child)], capture_output=True))
        marked = smoke_test.browser_processes(profile)
        self.assertEqual(marked, [parent.pid])
        tree = smoke_test.process_tree(marked)
        self.assertEqual(tree, sorted([parent.pid, child]))
        self.assertEqual(smoke_test.still_running(tree), tree)
        subprocess.run(["kill", "-9", str(child)], capture_output=True)
        for _ in range(50):
            if child not in smoke_test.still_running(tree):
                break
            time.sleep(0.1)
        self.assertEqual(smoke_test.still_running(tree), [parent.pid])

    def test_crash_lines_are_detected(self) -> None:
        crashed = ("[1:1:1209/195448.124585:ERROR:chrome_debug_urls.cc:167] Intentionally crashing\n"
                   "Received signal 11 SEGV_MAPERR 000000000000\n")
        quiet = "[1:1:1209/195418.766289:ERROR:ui/gl/egl_util.cc:92] eglInitialize: no X display\n"
        self.assertEqual(smoke_test.CRASH_RE.findall(crashed), ["Received signal 11"])
        self.assertEqual(smoke_test.CRASH_RE.findall(quiet), [])


class HistoryTest(unittest.TestCase):
    def test_visit_found_by_exact_address(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            profile = Path(tmp)
            self.assertFalse(smoke_test.visited(profile, "https://127.0.0.1:1/last"))
            (profile / "Default").mkdir()
            db = sqlite3.connect(profile / "Default" / "History")
            # The two tables and columns the lookup reads, as Chromium names them.
            db.executescript(
                "CREATE TABLE urls (id INTEGER PRIMARY KEY, url TEXT);"
                "CREATE TABLE visits (id INTEGER PRIMARY KEY, url INTEGER);"
                "INSERT INTO urls VALUES (1, 'https://127.0.0.1:1/last'),"
                "  (2, 'https://127.0.0.1:1/tab');"
                "INSERT INTO visits VALUES (1, 2);")
            db.commit()
            self.assertFalse(smoke_test.visited(profile, "https://127.0.0.1:1/last"))
            db.execute("INSERT INTO visits VALUES (2, 1)")
            db.commit()
            db.close()
            self.assertTrue(smoke_test.visited(profile, "https://127.0.0.1:1/last"))
            self.assertFalse(smoke_test.visited(profile, "https://127.0.0.1:1/las"))


if __name__ == "__main__":
    unittest.main()

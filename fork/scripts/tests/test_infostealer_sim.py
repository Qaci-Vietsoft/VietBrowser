"""Tests for fork/scripts/infostealer_sim.py (add-scam-and-login-protection,
task 7.2), on fixture profiles (tests/fixture_profiles.py) with a fake
CryptUnprotectData, on Linux.

These test the program's logic only. Whether the user's DPAPI really fails on
VietBrowser's app-bound key is what its real runs on Windows show (task 7.4,
#same-user-program-tries-the-users-data-protection and
#elevation-service-missing).

Run: python3 -m unittest discover -s fork/scripts/tests
"""

from __future__ import annotations

import contextlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import infostealer_sim as sim  # noqa: E402
from fixture_profiles import PLAINTEXT_PASSWORD, FixtureProfile, dpapi_blob, gcm  # noqa: E402

ERROR_INVALID_DATA = 13
KEY = b"K" * 32   # what a successful unwrap would hand over; must never be printed


class FakeDpapi:
    """Stands in for CryptUnprotectData: blobs it 'owns' unwrap, others fail."""

    def __init__(self, opens: dict[bytes, sim.UnwrapResult]) -> None:
        self.opens = opens
        self.calls: list[bytes] = []

    def __call__(self, blob: bytes) -> sim.UnwrapResult:
        self.calls.append(blob)
        return self.opens.get(blob, sim.UnwrapResult(False, error=ERROR_INVALID_DATA))


def opened(length: int = 32, still_blob: bool = False) -> sim.UnwrapResult:
    return sim.UnwrapResult(True, output_length=length, output_is_dpapi_blob=still_blob)


class InfostealerSimTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.fixture = FixtureProfile(Path(self.tmp.name))

    def run_main(self, fake=None, *extra: str) -> tuple[int, dict, str]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = sim.main(["--profile", str(self.fixture.profile), *extra], unprotect=fake)
        return code, json.loads(out.getvalue()), out.getvalue()

    def assert_nothing_secret(self, text: str) -> None:
        for secret in (self.fixture.app_bound_key_b64, self.fixture.legacy_key_b64):
            if secret:
                self.assertNotIn(secret, text)
                self.assertNotIn(secret[8:40], text)
        self.assertNotIn(KEY.decode(), text)
        self.assertNotIn(PLAINTEXT_PASSWORD, text)

    def test_system_wide_install_is_protected(self) -> None:
        # The expected outcome of the real run: the app-bound blob's outer
        # layer is SYSTEM's, so the user's DPAPI fails on it; the legacy key
        # unwraps but protects no value.
        self.fixture.local_state().logins(gcm("v20")).cookies(gcm("v20"), gcm("v20"))
        fake = FakeDpapi({self.fixture.legacy_blob: opened()})
        code, report, text = self.run_main(fake)
        self.assertEqual((code, report["result"]), (0, "protected"))
        self.assertEqual(fake.calls, [self.fixture.app_bound_blob, self.fixture.legacy_blob])
        attempt = report["unwrap_attempts"]["app_bound_encrypted_key"]
        self.assertEqual((attempt["attempted"], attempt["succeeded"], attempt["error"]),
                         (True, False, ERROR_INVALID_DATA))
        self.assertTrue(report["unwrap_attempts"]["encrypted_key"]["succeeded"])
        self.assertEqual(report["v20_values"], {"passwords": 1, "cookies": 2, "all": 3})
        self.assertTrue(report["app_bound_active"])
        self.assert_nothing_secret(text)

    def test_app_bound_key_opened_by_user_dpapi_is_exposed(self) -> None:
        self.fixture.local_state().logins(gcm("v20")).cookies(gcm("v20"))
        fake = FakeDpapi({self.fixture.app_bound_blob: opened(),
                          self.fixture.legacy_blob: opened()})
        code, report, text = self.run_main(fake)
        self.assertEqual((code, report["result"]), (1, "exposed"))
        self.assertIn("app-bound key unwrapped", report["exposed"][0])
        self.assert_nothing_secret(text)

    def test_unwrap_to_another_dpapi_blob_does_not_count_as_the_key(self) -> None:
        self.fixture.local_state().logins(gcm("v20")).cookies(gcm("v20"))
        fake = FakeDpapi({self.fixture.app_bound_blob: opened(250, still_blob=True)})
        code, report, _ = self.run_main(fake)
        self.assertEqual((code, report["result"]), (0, "protected"))

    def test_elevation_service_missing_reports_app_bound_not_active(self) -> None:
        # #elevation-service-missing expects this report (real run: 7.4).
        self.fixture.local_state(app_bound=False).logins(gcm("v10")).cookies(gcm("v10"))
        fake = FakeDpapi({self.fixture.legacy_blob: opened()})
        code, report, text = self.run_main(fake)
        self.assertEqual(code, 1)
        self.assertFalse(report["app_bound_active"])
        self.assertEqual(report["unwrap_attempts"]["app_bound_encrypted_key"],
                         {"present": False, "attempted": False, "why": "absent"})
        self.assertEqual(report["result"], "exposed")   # v10 values open with the legacy key
        self.assertIn("2 v10 values", report["exposed"][0])
        self.assert_nothing_secret(text)

    def test_no_app_bound_key_and_no_readable_values(self) -> None:
        self.fixture.local_state(app_bound=False).logins(gcm("v10")).cookies(gcm("v10"))
        code, report, _ = self.run_main(FakeDpapi({}))   # legacy key does not unwrap either
        self.assertEqual((code, report["result"]), (1, "app-bound encryption not active"))

    def test_bare_dpapi_and_plaintext_values_are_exposed(self) -> None:
        self.fixture.local_state().logins(gcm("v20"), dpapi_blob(),
                                          PLAINTEXT_PASSWORD.encode()).cookies(gcm("v20"))
        code, report, text = self.run_main(FakeDpapi({}))
        self.assertEqual(report["result"], "exposed")
        self.assertEqual(len(report["exposed"]), 2)
        self.assert_nothing_secret(text)

    def test_missing_cookie_is_incomplete(self) -> None:
        self.fixture.local_state().logins(gcm("v20")).cookies()
        code, report, _ = self.run_main(FakeDpapi({}))
        self.assertEqual((code, report["result"]), (1, "incomplete"))

    @unittest.skipIf(sys.platform.startswith("win"), "checks the non-Windows refusal")
    def test_windows_only(self) -> None:
        self.fixture.local_state().logins(gcm("v20")).cookies(gcm("v20"))
        code, report, _ = self.run_main(None)
        self.assertEqual(code, 2)
        self.assertEqual((report["result"], report["reason"]), ("not run", "Windows only"))

    def test_refuses_anything_but_an_explicit_profile(self) -> None:
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as exit_:
            sim.main([], unprotect=FakeDpapi({}))
        self.assertEqual(exit_.exception.code, 2)
        fake = FakeDpapi({})
        empty = Path(self.tmp.name) / "User Data" / "Empty"
        empty.mkdir()
        self.fixture.local_state()
        for folder in (empty, Path(self.tmp.name) / "missing"):
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(sim.main(["--profile", str(folder)], unprotect=fake), 2)
            self.assertIn("not run", out.getvalue())
        self.fixture.logins(gcm("v20"))
        (self.fixture.user_data / "Local State").unlink()
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(sim.main(["--profile", str(self.fixture.profile)], unprotect=fake), 2)
        self.assertIn("no Local State", out.getvalue())
        self.assertEqual(fake.calls, [])

    def test_out_file(self) -> None:
        self.fixture.local_state().logins(gcm("v20")).cookies(gcm("v20"))
        out_file = Path(self.tmp.name) / "sim.json"
        code, _, _ = self.run_main(FakeDpapi({}), "--out", str(out_file))
        self.assertEqual(code, 0)
        self.assertEqual(json.loads(out_file.read_text())["result"], "protected")
        self.assert_nothing_secret(out_file.read_text())


if __name__ == "__main__":
    unittest.main()

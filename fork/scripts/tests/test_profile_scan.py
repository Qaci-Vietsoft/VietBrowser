"""Tests for fork/scripts/profile_scan.py (add-scam-and-login-protection, task 7.2),
on fixture profiles built here (tests/fixture_profiles.py), on Linux.

The real runs are task 7.4 (Windows) and task 7.5 (macOS), on test profiles
with a saved synthetic password.

Run: python3 -m unittest discover -s fork/scripts/tests
"""

from __future__ import annotations

import contextlib
import io
import json
import sqlite3
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import profile_scan as ps  # noqa: E402
from fixture_profiles import (PLAINTEXT_PASSWORD, FixtureProfile, cbc, dpapi_blob,  # noqa: E402
                              gcm)


def checks(report: dict) -> dict[str, str]:
    return {c["name"]: c["result"] for c in report["checks"]}


class ClassifyTest(unittest.TestCase):
    def test_version_tags_and_layouts(self) -> None:
        cases = [
            (None, "windows", "empty"), (b"", "windows", "empty"), ("", "mac", "empty"),
            (gcm("v20"), "windows", "v20"), (gcm("v10"), "windows", "v10"),
            (cbc("v10"), "mac", "v10"), (cbc("v11"), "linux", "v11"), (gcm("v12"), "linux", "v12"),
            (cbc("v10", 1)[:-1], "mac", "malformed"),        # not whole AES blocks
            (b"v20" + b"short", "windows", "malformed"),      # too short for GCM
            (b"v10abc", "linux", "malformed"),                # a plaintext that looks tagged
            (gcm("v13"), "windows", "v13"),                   # unknown version: kept as is
            (dpapi_blob(), "windows", "dpapi"),
            (PLAINTEXT_PASSWORD.encode(), "windows", "unencrypted"),
            (PLAINTEXT_PASSWORD, "mac", "unencrypted"),
            (memoryview(gcm("v20")), "windows", "v20"),
        ]
        for value, platform, expected in cases:
            with self.subTest(expected=expected, platform=platform):
                self.assertEqual(ps.classify(value, platform), expected)

    def test_plaintext_column_is_never_encrypted(self) -> None:
        self.assertEqual(ps.classify("v10" + "x" * 31, "windows", plaintext_column=True),
                         "unencrypted")
        self.assertEqual(ps.classify("", "windows", plaintext_column=True), "empty")


class ProfileScanTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.fixture = FixtureProfile(Path(self.tmp.name))

    def scan(self, platform: str, search: str | None = PLAINTEXT_PASSWORD) -> dict:
        return ps.scan(self.fixture.profile, None, platform, search)

    def assert_no_secret_in(self, text: str) -> None:
        self.assertNotIn(PLAINTEXT_PASSWORD, text)
        for key in (self.fixture.app_bound_key_b64, self.fixture.legacy_key_b64):
            if key:
                self.assertNotIn(key, text)
                self.assertNotIn(key[10:40], text)

    # covers: stored-login-protection/no-unencrypted-saved-passwords-on-release-platforms#profile-files-inspected
    # Fixture-profile test on Linux of the tool; the real runs are tasks 7.4
    # (Windows) and 7.5 (macOS).
    def test_windows_app_bound_profile_passes(self) -> None:
        self.fixture.local_state().logins(gcm("v20"), gcm("v20"), notes=[gcm("v20")])
        self.fixture.cookies(gcm("v20"), gcm("v20"), gcm("v20"))
        self.fixture.web_data(cards=[gcm("v20")], tokens=[gcm("v20")])
        report = self.scan("windows")
        self.assertEqual(report["result"], "pass", report["checks"])
        self.assertEqual(report["protection"], "app-bound")
        self.assertEqual(report["totals"], {"v20": 8})
        self.assertEqual(report["local_state"]["app_bound_encrypted_key"],
                         {"present": True, "format": "APPB"})
        self.assertEqual(report["search"]["found_in"], [])
        self.assertIn("Login Data For Account", report["missing_files"])
        stores = {(s["file"], s["table"], s["column"]): s for s in report["stores"]}
        self.assertEqual(stores[("Login Data", "logins", "password_value")]["counts"],
                         {"v20": 2})
        self.assertEqual(stores[("Network/Cookies", "cookies", "value")]["counts"],
                         {"empty": 3})
        self.assert_no_secret_in(json.dumps(report))

    # covers: stored-login-protection/no-unencrypted-saved-passwords-on-release-platforms#profile-files-inspected
    # Fixture-profile test on Linux of the tool; the real runs are tasks 7.4
    # (Windows) and 7.5 (macOS).
    def test_plaintext_password_fails_without_being_printed(self) -> None:
        self.fixture.local_state().logins(gcm("v20"), PLAINTEXT_PASSWORD.encode()).cookies(
            gcm("v20"))
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = ps.main(["--profile", str(self.fixture.profile), "--platform", "windows",
                            "--search-text", PLAINTEXT_PASSWORD])
        self.assertEqual(code, 1)
        report = json.loads(out.getvalue())
        self.assertEqual(report["result"], "fail")
        self.assertEqual(checks(report)["no unencrypted stored secrets"], "fail")
        self.assertEqual(checks(report)["password text not found in any file"], "fail")
        self.assertEqual(report["search"]["found_in"], ["Default/Login Data"])
        self.assert_no_secret_in(out.getvalue())

    # covers: stored-login-protection/no-unencrypted-saved-passwords-on-release-platforms#profile-files-inspected
    # Fixture-profile test on Linux of the tool; the real runs are tasks 7.4
    # (Windows) and 7.5 (macOS).
    def test_password_text_found_in_any_file_fails(self) -> None:
        self.fixture.local_state().logins(gcm("v20")).cookies(gcm("v20"))
        self.fixture.file("Sessions/Session_1",
                          b"\x00" * 100 + PLAINTEXT_PASSWORD.encode("utf-16-le"))
        self.fixture.file("Login Data-journal", b"x" * 50 + PLAINTEXT_PASSWORD.encode())
        with mock.patch.object(ps, "SEARCH_CHUNK", 7):   # the text spans chunk boundaries
            report = self.scan("windows")
        self.assertEqual(checks(report)["no unencrypted stored secrets"], "pass")
        self.assertEqual(checks(report)["password text not found in any file"], "fail")
        self.assertEqual(report["search"]["found_in"],
                         ["Default/Login Data-journal", "Default/Sessions/Session_1"])
        self.assertEqual(report["result"], "fail")
        self.assert_no_secret_in(json.dumps(report))

    def test_plaintext_cookie_value_fails(self) -> None:
        self.fixture.local_state().logins(gcm("v20")).cookies(gcm("v20"),
                                                              plain_values=["session=abc123"])
        report = self.scan("windows", search=None)
        self.assertEqual(checks(report)["no unencrypted stored secrets"], "fail")
        bad = next(c for c in report["checks"] if c["name"] == "no unencrypted stored secrets")
        self.assertEqual(bad["detail"]["where"], ["Network/Cookies: cookies.value"])
        self.assertNotIn("abc123", json.dumps(report))

    def test_windows_user_bound_only_fails_the_expectation(self) -> None:
        # What a per-user install, or a missing elevation service, leaves.
        self.fixture.local_state(app_bound=False).logins(gcm("v10")).cookies(gcm("v10"))
        report = self.scan("windows")
        self.assertEqual(report["protection"], "user-bound (DPAPI key)")
        self.assertEqual(checks(report)["no unencrypted stored secrets"], "pass")
        self.assertEqual(checks(report)["expected protection"], "fail")
        detail = next(c["detail"] for c in report["checks"] if c["name"] == "expected protection")
        self.assertEqual(detail["local_state_app_bound_key"], "absent")
        self.assertEqual(report["result"], "fail")

    def test_windows_per_user_install_expects_user_bound(self) -> None:
        self.fixture.local_state(app_bound=False).logins(gcm("v10")).cookies(gcm("v10"))
        report = ps.scan(self.fixture.profile, None, "windows", PLAINTEXT_PASSWORD, "user-bound")
        self.assertEqual(report["result"], "pass", report["checks"])
        self.assertEqual(report["expectation"], "user-bound")
        app_bound = FixtureProfile(Path(self.tmp.name) / "b").local_state()
        app_bound.logins(gcm("v20")).cookies(gcm("v20"))
        self.assertEqual(checks(ps.scan(app_bound.profile, None, "windows", None, "user-bound"))
                         ["expected protection"], "fail")
        with self.assertRaises(ps.ScanError):
            ps.scan(self.fixture.profile, None, "mac", None, "app-bound")

    def test_windows_mixed_or_missing_app_bound_key_fails(self) -> None:
        self.fixture.local_state().logins(gcm("v20"), gcm("v10"), dpapi_blob()).cookies(gcm("v20"))
        report = self.scan("windows")
        self.assertTrue(report["protection"].startswith("mixed: "), report["protection"])
        self.assertEqual(checks(report)["expected protection"], "fail")
        other = FixtureProfile(Path(self.tmp.name) / "b").local_state(app_bound=False)
        other.logins(gcm("v20")).cookies(gcm("v20"))
        self.assertEqual(checks(ps.scan(other.profile, None, "windows"))["expected protection"],
                         "fail")

    def test_macos_keychain_profile_passes(self) -> None:
        self.fixture.local_state(app_bound=False, legacy=False).logins(cbc("v10")).cookies(
            cbc("v10"), cbc("v10", 3))
        report = self.scan("mac")
        self.assertEqual(report["result"], "pass", report["checks"])
        self.assertEqual(report["protection"], "Keychain key")

    def test_linux_secret_service_passes_and_built_in_key_fails(self) -> None:
        self.fixture.local_state(app_bound=False, legacy=False).logins(cbc("v11")).cookies(
            cbc("v11"))
        self.assertEqual(self.scan("linux")["result"], "pass")
        basic = FixtureProfile(Path(self.tmp.name) / "basic").local_state(False, False)
        basic.logins(cbc("v10")).cookies(cbc("v10"))
        report = ps.scan(basic.profile, None, "linux", PLAINTEXT_PASSWORD)
        self.assertEqual(checks(report)["no key built into the browser"], "fail")
        self.assertEqual(report["protection"], "key built into the browser")
        self.assertEqual(report["result"], "fail")

    def test_malformed_tagged_value_fails(self) -> None:
        self.fixture.local_state(False, False).logins(cbc("v10"), b"v10" + b"hunter2").cookies(
            cbc("v10"))
        report = self.scan("mac")
        self.assertEqual(report["totals"], {"malformed": 1, "v10": 2})
        self.assertEqual(checks(report)["no unencrypted stored secrets"], "fail")

    def test_missing_password_or_search_is_incomplete(self) -> None:
        self.fixture.local_state().logins().cookies(gcm("v20"))
        report = self.scan("windows", search=None)
        self.assertEqual(checks(report)["the profile has a saved password"], "not run")
        self.assertEqual(checks(report)["password text not found in any file"], "not run")
        self.assertEqual(report["result"], "incomplete")

    def test_locked_database_is_reported_not_skipped(self) -> None:
        self.fixture.local_state().logins(gcm("v20")).cookies(gcm("v20"))
        holder = sqlite3.connect(self.fixture.profile / "Login Data", isolation_level=None)
        self.addCleanup(holder.close)
        holder.execute("BEGIN EXCLUSIVE")
        with mock.patch.object(ps, "OPEN_TIMEOUT", 0.05):
            report = self.scan("windows")
        holder.execute("ROLLBACK")
        self.assertEqual(checks(report)["every store file could be read"], "not run")
        self.assertIn("close the browser", json.dumps(report["checks"]))
        self.assertEqual(report["result"], "incomplete")

    def test_cli_out_file_search_file_and_errors(self) -> None:
        self.fixture.local_state().logins(gcm("v20")).cookies(gcm("v20"))
        secret_file = Path(self.tmp.name) / "password.txt"
        secret_file.write_text(PLAINTEXT_PASSWORD + "\n")
        out_file = Path(self.tmp.name) / "report.json"
        with contextlib.redirect_stdout(io.StringIO()):
            code = ps.main(["--profile", str(self.fixture.profile), "--platform", "windows",
                            "--search-text-file", str(secret_file), "--out", str(out_file)])
        self.assertEqual(code, 0)
        self.assertEqual(json.loads(out_file.read_text())["result"], "pass")
        self.assert_no_secret_in(out_file.read_text())
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(ps.main(["--profile", str(Path(self.tmp.name) / "none")]), 2)
            with self.assertRaises(SystemExit):
                ps.main(["--profile", str(self.fixture.profile), "--search-text", "abc"])


if __name__ == "__main__":
    unittest.main()

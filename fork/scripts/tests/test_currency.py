"""Tests for the release record and version-currency checks (task 5.1).

The fixture is the Chromium release dashboard's answer for Extended Stable on
Windows, saved on 2026-12-09 (30 releases, M150 to M156, including the M152 to
M156 changeover in October 2026).
"""
import datetime as dt
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import currency  # noqa: E402

FIXTURE = Path(__file__).resolve().parent / "fixtures" / "extended-releases-2026-12-09.json"
RELEASES = currency.parse_releases(json.loads(FIXTURE.read_text()))


def record(version: str) -> dict:
    return {"chromium_version": version, "chromium_branch": version.split(".")[2],
            "chromium_channel": "Extended"}


def results(version: str, today: str) -> dict:
    found = currency.check(record(version), RELEASES, dt.date.fromisoformat(today))
    return {r.check: r for r in found}


class CurrencyTest(unittest.TestCase):
    # engine-security-currency/release-blocked-when-security-fixes-are-missing
    # #current-chromium-version
    def test_current_version_passes(self):
        found = results("156.0.8078.149", "2026-12-09")
        self.assertTrue(all(r.passed for r in found.values()), found)

    # ...#out-of-date-chromium-version: a security release published 10 days ago.
    def test_out_of_date_version_fails_and_names_the_missing_release(self):
        found = results("156.0.8078.114", "2026-12-11")
        self.assertFalse(found["security-fixes"].passed)
        self.assertEqual(["156.0.8078.129"],
                         [f["missing"] for f in found["security-fixes"].findings])
        self.assertEqual(10, found["security-fixes"].findings[0]["days_ago"])
        self.assertIn("156.0.8078.129", found["security-fixes"].summary)

    def test_a_release_within_seven_days_is_not_yet_missing(self):
        found = results("156.0.8078.129", "2026-12-09")
        self.assertTrue(found["security-fixes"].passed)
        self.assertIn("156.0.8078.149", found["security-fixes"].summary)

    # engine-security-currency/supported-branch-only#branch-out-of-support
    def test_branch_out_of_support_fails_and_names_the_oldest_supported_branch(self):
        found = results("152.0.7977.169", "2026-12-09")
        self.assertFalse(found["supported-branch"].passed)
        self.assertIn("oldest supported branch is M156 (branch 8078)",
                      found["supported-branch"].summary)

    def test_both_branches_are_supported_during_the_changeover(self):
        # M156 had its first Extended release on 2026-10-14, M152 its last on 2026-10-15.
        found = results("152.0.7977.169", "2026-10-15")
        self.assertTrue(found["supported-branch"].passed, found["supported-branch"].summary)
        found = results("152.0.7977.169", "2026-10-21")
        self.assertFalse(found["supported-branch"].passed)

    # engine-security-currency/built-from-a-tracked-chromium-branch#release-record
    def test_unpublished_version_fails_the_release_record_check(self):
        found = results("156.0.8078.150", "2026-12-09")
        self.assertFalse(found["release-record"].passed)

    def test_release_record_names_version_branch_and_channel(self):
        src = currency.chromium_root() / "src"
        if not (src / "chrome" / "VERSION").exists():
            self.skipTest("no Chromium checkout")
        made = currency.make_record("linux-dev", src, dt.datetime(2026, 12, 9))
        for key in ("chromium_version", "chromium_branch", "chromium_channel",
                    "vietbrowser_version", "vietbrowser_commit"):
            self.assertTrue(made[key], key)
        self.assertEqual(made["chromium_branch"], made["chromium_version"].split(".")[2])


if __name__ == "__main__":
    unittest.main()

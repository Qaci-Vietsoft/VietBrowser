"""Tests for fork/scripts/scorecard.py (add-scam-and-login-protection, task
1.1), on recorded results.

Run: python3 -m unittest discover -s fork/scripts/tests
"""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import scorecard  # noqa: E402

THRESHOLDS = json.loads(scorecard.DEFAULT_THRESHOLDS.read_text())
COMMON = {"method": "recorded fixture", "data": "fixture-set-1", "seconds": 12.5,
          "date": "2026-12-10T05:00:00Z", "against": "real", "platform": "linux-x64"}


def counts(detected, live, clean_warned=0, dead=0, clean=250):
    return {"detected": detected, "dangerous_live": live, "dead_left_out": dead,
            "clean": clean, "clean_warned": clean_warned}


def full_results(**overrides) -> dict[str, dict]:
    """A recorded result for every measure, all passing, against real services."""
    results = {
        "patch_gap": {"result": "pass", "missing": [], "days": 0},
        "phishing": {
            "sets": {"vietnamese": {"independent": True, "sources": ["reports"],
                                    "gathered": "2026-12-09", "size": 300},
                     "global": {"independent": True, "sources": ["feed-x"],
                                "gathered": "2026-12-09", "size": 500}},
            "browsers": [
                {"name": "VietBrowser", "version": "156.0.1",
                 "sets": {"vietnamese": counts(90, 100, dead=20),
                          "global": counts(450, 500)}},
                {"name": "Chrome", "version": "156.0.2",
                 "sets": {"vietnamese": counts(70, 100), "global": counts(480, 500)}},
            ]},
        "time_to_block": {"addresses": [
            {"reported": "2026-12-01T00:00:00Z", "first_warned": "2026-12-01T00:30:00Z"},
            {"reported": "2026-12-02T00:00:00Z", "first_warned": "2026-12-02T02:00:00Z"},
            {"reported": "2026-12-03T00:00:00Z", "first_warned": None}]},
        "lookalike": {"generated": 400, "warned": 380, "genuine": 40, "genuine_warned": 0},
        "breach_check_privacy": {"result": "pass", "detail": "prefix only"},
        "stored_login": {"platforms": {p: {"result": "pass"}
                                       for p in scorecard.RELEASE_PLATFORMS}},
        "feature_parity": {"differences": 0},
        "ct_data_age": {"days": 12, "update_source": False},
        "connection_list": {"result": "pass", "unlisted": []},
    }
    results.update(overrides)
    return {k: (None if v is None else {**COMMON, **v}) for k, v in results.items()}


def write_results(folder: Path, results: dict[str, dict | None]) -> None:
    for measure, result in results.items():
        if result is not None:
            (folder / f"{measure}.json").write_text(json.dumps(result))


class ScorecardTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.folder = Path(self.tmp.name)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def card(self, results, previous=None) -> dict:
        write_results(self.folder, results)
        return scorecard.build(self.folder, "rc1", THRESHOLDS, previous,
                               today="2026-12-10T06:00:00+00:00")

    def measure(self, card, measure_id) -> dict:
        return next(m for m in card["measures"] if m["id"] == measure_id)

    # covers: security-scorecard/scorecard-for-every-release-candidate#scorecard-produced
    def test_scorecard_produced_with_every_measure(self) -> None:
        card = self.card(full_results())
        ids = [m["id"] for m in card["measures"]]
        self.assertEqual(ids, [m[0] for m in scorecard.MEASURES])
        self.assertEqual(len(ids), 9)
        for m in card["measures"]:
            self.assertEqual(m["status"], "measured", m["id"])
            for field in ("value", "method", "data", "date", "seconds"):
                self.assertIn(field, m, f"{m['id']} has no {field}")
            self.assertTrue(m["counts_for_release"], m)
        phishing = self.measure(card, "phishing")
        self.assertEqual(phishing["value"]["vietnamese"]["detection_percent"], 90.0)
        self.assertTrue(phishing["meets_threshold"])
        self.assertEqual(card["thresholds"]["status"], "proposed, not agreed")

    def test_missing_result_is_not_measured_with_its_reason(self) -> None:
        card = self.card(full_results(lookalike=None))
        lookalike = self.measure(card, "lookalike")
        self.assertEqual(lookalike["status"], "not measured")
        self.assertEqual(lookalike["reason"], "no result recorded")
        self.assertFalse(lookalike["counts_for_release"])
        self.assertIn("lookalike", card["not_measured"])

    def test_lookalike_matcher_alone_does_not_count(self) -> None:
        results = full_results()
        results["lookalike"].update(warnings_shown_by_the_browser=False,
                                    why_not_shown="no Safety Tips configuration")
        lookalike = self.measure(self.card(results), "lookalike")
        self.assertEqual(lookalike["status"], "measured")
        self.assertFalse(lookalike["counts_for_release"])
        self.assertIn("no Safety Tips configuration",
                      " ".join(lookalike["not_counted_because"]))

    def test_incomplete_or_skipped_result_is_not_measured(self) -> None:
        results = full_results()
        del results["feature_parity"]["method"]
        results["ct_data_age"]["status"] = "skipped"
        results["ct_data_age"]["reason"] = "no build"
        card = self.card(results)
        self.assertEqual(self.measure(card, "feature_parity")["reason"],
                         "result file incomplete (no method)")
        self.assertEqual(self.measure(card, "ct_data_age")["reason"], "skipped: no build")

    # covers: security-scorecard/scorecard-for-every-release-candidate#scorecard-kept
    def test_scorecard_kept_and_compared_with_the_previous_one(self) -> None:
        first = self.card(full_results(feature_parity={"differences": 2}))
        scorecard.write(first, self.folder)
        self.assertTrue((self.folder / "scorecard.json").is_file())
        self.assertIn("| Feature-parity differences | measured | 2 differences |",
                      (self.folder / "scorecard.md").read_text())
        second = self.card(full_results(), previous=json.loads(
            (self.folder / "scorecard.json").read_text()))
        parity = self.measure(second, "feature_parity")
        self.assertEqual(parity["previous"]["summary"], "2 differences")
        self.assertTrue(parity["changed"])
        self.assertFalse(self.measure(second, "lookalike")["changed"])
        self.assertEqual(second["previous_candidate"], "rc1")
        self.assertIsNone(first["measures"][0]["previous"])

    # covers: security-scorecard/unmeasured-is-never-passed#windows-machine-unavailable
    def test_windows_machine_unavailable(self) -> None:
        card = self.card(full_results(stored_login={"platforms": {
            "macos-arm64": {"result": "pass"}, "macos-x64": {"result": "pass"},
            "linux-x64": {"result": "pass"}}}))
        stored = self.measure(card, "stored_login")
        self.assertEqual(stored["value"]["windows-x64"],
                         {"status": "not measured", "reason": "no Windows machine"})
        self.assertIn("windows-x64: not measured: no Windows machine", stored["summary"])
        self.assertFalse(stored["meets_threshold"])     # treated as failing
        self.assertFalse(stored["counts_for_release"])
        self.assertEqual(stored["value"]["linux-x64"]["note"], "not a release platform")

    # covers: security-scorecard/unmeasured-is-never-passed#mock-provider
    def test_mock_provider(self) -> None:
        results = full_results()
        results["phishing"]["against"] = "test server"
        card = self.card(results)
        phishing = self.measure(card, "phishing")
        self.assertEqual(phishing["status"], "measured against a test server")
        self.assertFalse(phishing["counts_for_release"])
        self.assertIn("measured against test server, not the real services",
                      phishing["not_counted_because"])
        self.assertIn("measured against a test server",
                      scorecard.markdown(card))

    def test_set_built_from_the_feeds_only_does_not_count(self) -> None:
        results = full_results()
        results["phishing"]["sets"]["global"]["independent"] = False
        phishing = self.measure(self.card(results), "phishing")
        self.assertFalse(phishing["counts_for_release"])
        self.assertTrue(any("not independent" in r for r in phishing["not_counted_because"]))

    def test_dead_addresses_left_out_and_counted(self) -> None:
        phishing = self.measure(self.card(full_results()), "phishing")
        self.assertEqual(phishing["value"]["vietnamese"]["dead_left_out"], 20)
        self.assertEqual(phishing["value"]["vietnamese"]["dangerous_live"], 100)

    def test_detection_below_threshold_and_clean_warning(self) -> None:
        results = full_results()
        results["phishing"]["browsers"][0]["sets"]["vietnamese"] = counts(80, 100)
        self.assertFalse(self.measure(self.card(results), "phishing")["meets_threshold"])
        results = full_results()
        results["phishing"]["browsers"][0]["sets"]["global"] = counts(500, 500, 1)
        self.assertFalse(self.measure(self.card(results), "phishing")["meets_threshold"])

    def test_comparison_with_other_browsers(self) -> None:
        card = self.card(full_results())
        comparison = self.measure(card, "phishing")["comparison"]
        self.assertEqual([(r["name"], r["version"]) for r in comparison],
                         [("VietBrowser", "156.0.1"), ("Chrome", "156.0.2")])
        self.assertEqual(comparison[1]["vietnamese"]["detection_percent"], 70.0)
        self.assertIn("| Chrome | 156.0.2 |", scorecard.markdown(card))

    def test_time_to_block_median_and_slowest(self) -> None:
        value = self.measure(self.card(full_results()), "time_to_block")
        self.assertEqual(value["value"]["median_minutes"], 120.0)
        self.assertIsNone(value["value"]["slowest_minutes"])   # one never warned
        self.assertIn("slowest over 48 h", value["summary"])

    def test_certificate_data_age(self) -> None:
        old = full_results(ct_data_age={"days": 45, "update_source": False})
        self.assertFalse(self.measure(self.card(old), "ct_data_age")["meets_threshold"])
        updated = full_results(ct_data_age={"days": 45, "update_source": True})
        self.assertTrue(self.measure(self.card(updated), "ct_data_age")["meets_threshold"])

    def test_command_line(self) -> None:
        write_results(self.folder, full_results(phishing=None))
        self.assertEqual(scorecard.main(["--results", str(self.folder),
                                         "--candidate", "rc2"]), 0)
        card = json.loads((self.folder / "scorecard.json").read_text())
        self.assertEqual(card["not_measured"], ["phishing"])
        self.assertEqual(scorecard.main(["--results", str(self.folder / "none"),
                                         "--candidate", "x"]), 2)


if __name__ == "__main__":
    unittest.main()

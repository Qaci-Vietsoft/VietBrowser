"""Unit tests of testsets.py on fixture sets (add-scam-and-login-protection,
task 1.2). The fixture addresses are made-up *.test names."""
from __future__ import annotations

import io
import json
import shutil
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import scorecard  # noqa: E402
import testsets  # noqa: E402

CATEGORIES = ("bank", "e-wallet", "government", "shop", "news")


def write_lines(path: Path, lines) -> Path:
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return path


class FixtureSets(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="vb-testsets-"))
        self.out = self.tmp / "sets"
        self.manifest = self.tmp / "manifest.json"
        src = self.tmp / "sources"
        src.mkdir()
        # The Vietnamese set mixes reports nobody uses as a feed (held out)
        # with entries of feed-a, which the list server uses.
        self.vn_reports = write_lines(src / "vn-reports.txt", [
            "# synthetic scam reports", "http://vcb-dangnhap.test/login",
            "https://MOMO-khuyenmai.test/", "lua-dao-3.test", "not an address", "ftp://x.test/"])
        self.feed_a = write_lines(src / "feed-a.txt", [
            "http://vcb-dangnhap.test/login", "http://global-1.test/a", "http://global-2.test/b",
            "http://global-3.test/c#fragment"])
        clean_lines = [f"https://site-{i}.test/\t{CATEGORIES[i % len(CATEGORIES)]}"
                       for i in range(260)]
        self.clean = write_lines(src / "clean.txt", clean_lines)

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def build(self, sources=None, server_feeds=("feed-a",)):
        sources = sources or [("vn-reports", "vietnamese", self.vn_reports),
                              ("feed-a", "vietnamese", self.feed_a),
                              ("feed-a", "global", self.feed_a),
                              ("clean-list", "clean", self.clean)]
        with redirect_stderr(io.StringIO()):
            entries = testsets.build(sources, self.out, set(server_feeds), "2026-12-10")
        testsets.write_manifest(self.manifest, entries)
        return {e["name"]: e for e in entries}

    def results(self, overrides=None):
        """Harness results: every address live and warned about if dangerous,
        live and not warned if clean, with overrides by address."""
        lines = []
        for name in ("vietnamese", "global", "clean"):
            data = json.loads((self.out / f"{name}.json").read_text())
            for entry in data["addresses"]:
                item = {"url": entry["url"], "live": True, "warned": name != "clean"}
                item.update((overrides or {}).get(entry["url"], {}))
                lines.append(json.dumps(item))
        path = self.tmp / "results.jsonl"
        path.write_text("\n".join(lines) + "\n")
        return testsets.read_results(path)

    def scorecard_entry(self, fragment):
        result = {"method": "harness", "data": str(self.out), "date": "2026-12-10T06:00:00Z",
                  "seconds": 60, "against": "real", **fragment}
        thresholds = {"phishing_detection_min_percent": 80, "clean_address_warnings_max": 0}
        return scorecard.evaluate("phishing", result, thresholds)


class BuildTest(FixtureSets):
    def test_sets_and_manifest(self):
        entries = self.build()
        vn, glob, clean = entries["vietnamese"], entries["global"], entries["clean"]
        self.assertEqual(vn["size"], 6)  # 3 reports + 4 feed entries, 1 shared
        self.assertEqual(glob["size"], 4)
        self.assertEqual(clean["size"], 260)
        self.assertEqual(vn["sources"], [{"name": "vn-reports", "addresses": 3},
                                         {"name": "feed-a", "addresses": 4}])
        self.assertEqual(clean["categories"]["bank"], 52)
        for entry in entries.values():
            path = self.out / entry["file"]
            self.assertEqual(entry["sha256"], testsets.sha256(path))
            self.assertEqual(entry["gathered"], "2026-12-10")
            self.assertEqual(entry["folder"], str(self.out.resolve()))
        data = json.loads((self.out / "vietnamese.json").read_text())
        urls = [a["url"] for a in data["addresses"]]
        self.assertIn("https://momo-khuyenmai.test/", urls)  # host lowercased
        self.assertIn("https://lua-dao-3.test/", urls)  # bare domain
        self.assertIn("http://global-3.test/c", json.dumps(glob) + (self.out / "global.json")
                      .read_text())  # fragment dropped
        shared = next(a for a in data["addresses"] if a["url"] == "http://vcb-dangnhap.test/login")
        self.assertEqual(shared["sources"], ["vn-reports", "feed-a"])

    def test_address_files_stay_outside_the_repository(self):
        with self.assertRaisesRegex(testsets.SetError, "inside the repository"):
            testsets.build([("a", "clean", self.clean)], testsets.FORK / "tmp-sets",
                           set(), "2026-12-10")
        self.assertFalse((testsets.FORK / "tmp-sets").exists())

    def test_clean_set_needs_250_addresses_and_the_vietnamese_categories(self):
        short = write_lines(self.tmp / "short.txt", [f"https://s{i}.test/\tbank"
                                                     for i in range(249)])
        with self.assertRaisesRegex(testsets.SetError, "249 addresses"):
            self.build([("c", "clean", short)])
        no_shops = write_lines(self.tmp / "no-shops.txt", [
            f"https://s{i}.test/\t{('bank', 'e-wallet', 'government')[i % 3]}"
            for i in range(300)])
        with self.assertRaisesRegex(testsets.SetError, "no shop"):
            self.build([("c", "clean", no_shops)])

    def test_an_address_cannot_be_clean_and_dangerous(self):
        both = write_lines(self.tmp / "both.txt", ["https://site-1.test/"])
        with self.assertRaisesRegex(testsets.SetError, "both clean and dangerous"):
            self.build([("x", "global", both), ("clean-list", "clean", self.clean)])

    def test_reads_the_lookalike_domain_list(self):
        pairs = testsets.read_source(testsets.FORK / "lookalike" / "vn-domains.json")
        self.assertGreaterEqual(len(pairs), 90)
        categories = {c for _, c in pairs}
        self.assertTrue({"bank", "e-wallet", "government", "shop"} <= categories)
        self.assertTrue(all(testsets.normalize(a).startswith("https://") for a, _ in pairs))


class ManifestCheckTest(FixtureSets):
    def test_check_passes_then_fails_on_a_changed_file(self):
        self.build()
        manifest = testsets.load_manifest(self.manifest)
        self.assertEqual(testsets.check(manifest, None), [])
        path = self.out / "global.json"
        data = json.loads(path.read_text())
        data["addresses"].append({"url": "http://added.test/", "sources": ["x"]})
        path.write_text(json.dumps(data))
        problems = testsets.check(manifest, None)
        self.assertEqual(len(problems), 1)
        self.assertIn("global: SHA-256", problems[0])
        with redirect_stderr(io.StringIO()) as err:
            code = testsets.main(["check", "--manifest", str(self.manifest)])
        self.assertEqual(code, 1)
        self.assertIn("not the manifest's", err.getvalue())

    def test_check_fails_on_a_missing_file(self):
        self.build()
        (self.out / "clean.json").unlink()
        problems = testsets.check(testsets.load_manifest(self.manifest), None)
        self.assertEqual(len(problems), 1)
        self.assertIn("clean:", problems[0])
        self.assertIn("missing", problems[0])

    def test_check_from_the_command_line(self):
        self.build()
        with redirect_stdout(io.StringIO()) as out:
            code = testsets.main(["check", "--manifest", str(self.manifest),
                                  "--dir", str(self.out)])
        self.assertEqual(code, 0)
        self.assertIn("3 sets match", out.getvalue())


class SummarizeTest(FixtureSets):
    # covers: security-scorecard/independent-phishing-test-sets#set-built-from-the-feeds-only
    def test_set_built_from_the_feeds_only(self):
        entries = self.build()
        self.assertTrue(entries["vietnamese"]["independent"])
        self.assertEqual(entries["vietnamese"]["held_out"], 3)
        self.assertFalse(entries["global"]["independent"])
        self.assertEqual(entries["global"]["held_out"], 0)
        fragment = testsets.summarize(testsets.load_manifest(self.manifest), None,
                                      self.results(), "VietBrowser", "156.0.8078.149")
        self.assertFalse(fragment["sets"]["global"]["independent"])
        entry = self.scorecard_entry(fragment)
        self.assertTrue(entry["meets_threshold"])  # every address warned about...
        self.assertFalse(entry["counts_for_release"])  # ...but it does not count
        self.assertTrue(any("global set is not independent" in r
                            for r in entry["not_counted_because"]))
        # The same addresses with no feed in use by the server: independent.
        entries = self.build(server_feeds=())
        self.assertTrue(entries["global"]["independent"])

    # covers: security-scorecard/independent-phishing-test-sets#dead-addresses
    def test_dead_addresses(self):
        self.build()
        dead = {"http://global-1.test/a": {"live": False, "warned": False},
                "http://global-2.test/b": {"live": False, "warned": True}}
        missed = {"http://global-3.test/c": {"warned": False}}
        fragment = testsets.summarize(testsets.load_manifest(self.manifest), None,
                                      self.results({**dead, **missed}), "VietBrowser", "156")
        counts = fragment["browsers"][0]["sets"]["global"]
        self.assertEqual(counts, {"dangerous_live": 2, "detected": 1, "dead_left_out": 2,
                                  "clean": 260, "clean_warned": 0})
        entry = self.scorecard_entry(fragment)
        self.assertEqual(entry["value"]["global"]["detection_percent"], 50.0)
        self.assertEqual(entry["value"]["global"]["dead_left_out"], 2)
        self.assertIn("2 dead left out", entry["summary"])

    def test_clean_address_warned_is_counted(self):
        self.build()
        fragment = testsets.summarize(
            testsets.load_manifest(self.manifest), None,
            self.results({"https://site-7.test/": {"warned": True}}), "Chrome", "156")
        self.assertEqual(fragment["browsers"][0]["sets"]["vietnamese"]["clean_warned"], 1)
        self.assertEqual(fragment["browsers"][0]["name"], "Chrome")

    def test_incomplete_run_is_refused(self):
        self.build()
        results = self.results()
        del results["https://site-3.test/"]
        with self.assertRaisesRegex(testsets.SetError, "incomplete"):
            testsets.summarize(testsets.load_manifest(self.manifest), None, results, "V", "1")

    def test_changed_set_file_is_refused(self):
        self.build()
        results = self.results()
        (self.out / "vietnamese.json").write_text("{}")
        with self.assertRaisesRegex(testsets.SetError, "SHA-256"):
            testsets.summarize(testsets.load_manifest(self.manifest), None, results, "V", "1")

    def test_results_must_say_live_and_warned(self):
        path = self.tmp / "bad.jsonl"
        path.write_text(json.dumps({"url": "http://a.test/", "live": "yes", "warned": False}))
        with self.assertRaisesRegex(testsets.SetError, "true or false"):
            testsets.read_results(path)


class NormalizeTest(unittest.TestCase):
    def test_addresses(self):
        self.assertEqual(testsets.normalize("HTTP://Ex.TEST:8080/a?b=1#c"),
                         "http://ex.test:8080/a?b=1")
        self.assertEqual(testsets.normalize("vietcombank.com.vn"), "https://vietcombank.com.vn/")
        for bad in ("", "ftp://x.test/", "javascript:alert(1)", "two words", "http:///path"):
            self.assertEqual(testsets.normalize(bad), "", bad)


if __name__ == "__main__":
    unittest.main()

"""Tests for fork/scripts/lookalike.py (add-scam-and-login-protection, task
3.2), on fixture lists, and of the repository's generated files.

Run: python3 -m unittest discover -s fork/scripts/tests
"""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import lookalike  # noqa: E402

UPSTREAM = """# This list was generated from chrome-ux-report.
alpha.com
beta.vn
###END_TOP_BUCKET###
gamma.com
sc.com
"""


def entry(domain: str, category: str = "bank", **extra) -> dict:
    data = {"domain": domain, "category": category, "source": "fixture",
            "reviewed": "2026-12-11"}
    data.update(extra)
    return data


def listing(domains: list[dict], categories=("bank", "e-wallet")) -> dict:
    return {"in_build": {"categories": list(categories)}, "domains": domains}


class SelectedDomainsTest(unittest.TestCase):
    def test_only_the_categories_in_the_build_sorted(self):
        data = listing([entry("zbank.vn"), entry("shop.vn", "shop"),
                        entry("awallet.vn", "e-wallet")])
        self.assertEqual(lookalike.selected_domains(data), ["awallet.vn", "zbank.vn"])

    def test_refusals(self):
        cases = {
            "no in_build": {"domains": [entry("a.vn")]},
            "unknown category": listing([entry("a.vn")], categories=("bank", "bakery")),
            "uppercase": listing([entry("Bank.vn")]),
            "not a domain": listing([entry("bank")]),
            "no source": listing([entry("a.vn", source="")]),
            "no review date": listing([entry("a.vn", reviewed=None)]),
            "listed twice": listing([entry("a.vn"), entry("a.vn", "e-wallet")]),
        }
        for name, data in cases.items():
            with self.subTest(name), self.assertRaises(lookalike.LookalikeError):
                lookalike.selected_domains(data)


class DomainsListTest(unittest.TestCase):
    def test_sites_at_the_end_of_the_top_bucket(self):
        lines = lookalike.domains_list_with(UPSTREAM, ["sc.com", "vcb.com.vn"]).splitlines()
        end = lines.index(lookalike.TOP_BUCKET_END)
        self.assertEqual(lines[end - 3:end], ["sc.com", "vcb.com.vn", lookalike.BLOCK_END])
        self.assertTrue(lines[end - 4].startswith(lookalike.BLOCK_START))
        # A site Chromium listed below the top bucket moves up: it is there once.
        self.assertEqual(lines.count("sc.com"), 1)
        self.assertEqual(lines[:3], UPSTREAM.splitlines()[:3])
        self.assertEqual(lines[-1], "gamma.com")

    def test_site_already_in_the_top_bucket_appears_once(self):
        text = lookalike.domains_list_with(UPSTREAM, ["beta.vn"])
        self.assertEqual(text.splitlines().count("beta.vn"), 1)

    def test_refuses_a_generated_or_odd_list(self):
        generated = lookalike.domains_list_with(UPSTREAM, ["a.vn"])
        for text in (generated, UPSTREAM.replace(lookalike.TOP_BUCKET_END, "x"),
                     UPSTREAM + lookalike.TOP_BUCKET_END + "\n"):
            with self.assertRaises(lookalike.LookalikeError):
                lookalike.domains_list_with(text, ["a.vn"])


PATCH = f"""header

diff --git a/{lookalike.DOMAINS_LIST} b/{lookalike.DOMAINS_LIST}
--- a/{lookalike.DOMAINS_LIST}
+++ b/{lookalike.DOMAINS_LIST}
@@ -1,3 +1,6 @@
 alpha.com
+{lookalike.BLOCK_START} (fork/lookalike/vn-domains.json).
+a.vn
+b.com.vn
+{lookalike.BLOCK_END}
 ###END_TOP_BUCKET###
-sc.com
diff --git a/{lookalike.DOMAINS_SKELETONS} b/{lookalike.DOMAINS_SKELETONS}
--- a/{lookalike.DOMAINS_SKELETONS}
+++ b/{lookalike.DOMAINS_SKELETONS}
@@ -1,2 +1,4 @@
+a.vn, avn, a.vn
+b.corn.vn, bcornvn, b.com.vn
"""


class PatchParsingTest(unittest.TestCase):
    def test_domains_and_skeletons_in_a_patch(self):
        self.assertEqual(lookalike.domains_in_patch(PATCH), ["a.vn", "b.com.vn"])
        rows = lookalike.skeleton_rows(PATCH)
        self.assertEqual(sorted(rows), ["a.vn", "b.com.vn"])
        self.assertEqual(rows["b.com.vn"], ["b.corn.vn, bcornvn, b.com.vn"])

    def test_compiled_list_is_sorted_cpp(self):
        text = lookalike.compiled_list(["a.vn", "b.com.vn"])
        self.assertIn('    "a.vn",\n    "b.com.vn",\n', text)
        self.assertIn("IsProtectedVietnameseDomain", text)


class RepositoryTest(unittest.TestCase):
    """The checked-in compiled list and patch match fork/lookalike/vn-domains.json."""

    def test_generated_files_are_current(self):
        self.assertEqual(lookalike.check(lookalike.load_list(), src=None), [])

    def test_every_site_in_the_patch_has_a_skeleton(self):
        data = lookalike.load_list()
        rows = lookalike.skeleton_rows(lookalike.PATCH.read_text())
        for domain in lookalike.selected_domains(data):
            with self.subTest(domain):
                self.assertIn(domain, rows)
                # Top-bucket rows have three columns.
                self.assertEqual(len(rows[domain][0].split(",")), 3)


if __name__ == "__main__":
    unittest.main()

"""Tests for fork/scripts/apply.py on a small git checkout (task 2.1).

Run: python3 -m unittest discover -s fork/scripts/tests
"""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import apply  # noqa: E402

PATCH_A = """--- a/chrome/a.txt
+++ b/chrome/a.txt
@@ -1,2 +1,3 @@
 line one
+vietbrowser hook
 line two
"""
PATCH_B = """--- a/components/b.txt
+++ b/components/b.txt
@@ -1 +1 @@
-old value
+new value
"""
PATCH_CONFLICT = """--- a/components/b.txt
+++ b/components/b.txt
@@ -1 +1 @@
-a line that is not there
+replacement
"""


def sh(cwd: Path, *cmd: str) -> str:
    return subprocess.run(cmd, cwd=cwd, check=True, capture_output=True, text=True).stdout


class ApplyTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        self.src = base / "src"
        (self.src / "chrome").mkdir(parents=True)
        (self.src / "components").mkdir()
        (self.src / "chrome" / "a.txt").write_text("line one\nline two\n")
        (self.src / "components" / "b.txt").write_text("old value\n")
        (self.src / "chrome" / "logo.png").write_bytes(b"chromium logo")
        sh(self.src, "git", "init", "-q")
        sh(self.src, "git", "add", ".")
        sh(self.src, "git", "-c", "user.name=t", "-c", "user.email=t@example.invalid",
           "commit", "-q", "-m", "base")

        self.fork = base / "fork"
        (self.fork / "src" / "vietbrowser").mkdir(parents=True)
        (self.fork / "src" / "vietbrowser" / "BUILD.gn").write_text("group(\"vietbrowser\") {}\n")
        (self.fork / "patches").mkdir()
        (self.fork / "patches" / "0001-hook.patch").write_text(PATCH_A)
        (self.fork / "patches" / "0002-value.patch").write_text(PATCH_B)
        (self.fork / "patches" / "series").write_text("# order matters\n0001-hook.patch\n0002-value.patch\n")
        (self.fork / "branding").mkdir()
        (self.fork / "branding" / "logo.png").write_bytes(b"vietbrowser logo")
        (self.fork / "branding" / "branding.json").write_text(
            json.dumps({"copy": {"logo.png": "chrome/logo.png"}}))

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def state(self) -> str:
        return sh(self.src, "git", "status", "--porcelain") + sh(self.src, "git", "diff")

    def test_apply_then_reapply_changes_nothing(self) -> None:
        first = apply.apply(self.src, self.fork, check=False)
        self.assertEqual(first.link, "linked")
        self.assertEqual([p["state"] for p in first.patches], ["applied", "applied"])
        self.assertEqual(first.branding[0]["state"], "copied")
        self.assertEqual((self.src / "chrome" / "logo.png").read_bytes(), b"vietbrowser logo")
        self.assertTrue((self.src / "vietbrowser" / "BUILD.gn").exists())
        after_first = self.state()

        second = apply.apply(self.src, self.fork, check=False)
        self.assertEqual(second.link, "unchanged")
        self.assertEqual([p["state"] for p in second.patches], ["already applied"] * 2)
        self.assertEqual(second.branding[0]["state"], "unchanged")
        self.assertEqual(self.state(), after_first, "second apply changed the checkout")

    def test_check_changes_nothing_and_reports_footprint(self) -> None:
        before = self.state()
        report = apply.apply(self.src, self.fork, check=True)
        self.assertEqual(self.state(), before)
        self.assertFalse((self.src / "vietbrowser").exists())
        self.assertEqual([p["state"] for p in report.patches], ["would apply"] * 2)
        self.assertEqual(report.footprint(), {
            "patches": 2, "patched_files": 2, "lines_added": 2, "lines_removed": 1,
            "branding_files": 1, "generated_files": 0, "rebranded_in_place": 0,
            "chromium_files_touched": 3,
        })

    def test_patch_that_does_not_apply_stops_the_run(self) -> None:
        (self.fork / "patches" / "0003-conflict.patch").write_text(PATCH_CONFLICT)
        (self.fork / "patches" / "0004-never.patch").write_text(PATCH_A.replace("hook", "late"))
        (self.fork / "patches" / "series").write_text(
            "0001-hook.patch\n0003-conflict.patch\n0004-never.patch\n")
        report = apply.apply(self.src, self.fork, check=False)
        self.assertEqual(report.failed_patch, "0003-conflict.patch")
        self.assertEqual([p["state"] for p in report.patches], ["applied", "does not apply"])
        self.assertIn("patch failed", report.failure)
        self.assertEqual((self.src / "components" / "b.txt").read_text(), "old value\n")
        self.assertEqual(report.branding, [], "branding must not run after a failed patch")
        exit_code = apply.main(["--src", str(self.src), "--fork", str(self.fork)])
        self.assertEqual(exit_code, 1)

    def test_branding_must_not_overlap_a_patch(self) -> None:
        (self.fork / "branding" / "branding.json").write_text(
            json.dumps({"copy": {"logo.png": "chrome/a.txt"}}))
        with self.assertRaises(apply.ApplyError):
            apply.apply(self.src, self.fork, check=False)


if __name__ == "__main__":
    unittest.main()

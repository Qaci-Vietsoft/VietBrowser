"""Tests for fork/scripts/rebase.py on a small git checkout (task 5.2).

The release dashboard and sync.py are not used here; the live run on the
current tag is recorded in docs/architecture/fork-gates.md.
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
import rebase  # noqa: E402

PATCH_A = """Purpose: add a hook.
diff --git a/chrome/a.txt b/chrome/a.txt
--- a/chrome/a.txt
+++ b/chrome/a.txt
@@ -1,2 +1,3 @@
 line one
+vietbrowser hook
 line two
"""
PATCH_B = """Purpose: change two files; the second hunk will not fit after upstream moves.
diff --git a/components/b.txt b/components/b.txt
--- a/components/b.txt
+++ b/components/b.txt
@@ -1 +1 @@
-old value
+new value
diff --git a/components/c.txt b/components/c.txt
--- a/components/c.txt
+++ b/components/c.txt
@@ -1,3 +1,3 @@
 first
-second
+second, changed
 third
"""


def sh(cwd: Path, *cmd: str) -> str:
    return subprocess.run(cmd, cwd=cwd, check=True, capture_output=True, text=True).stdout


def commit(repo: Path, message: str) -> None:
    sh(repo, "git", "add", ".")
    sh(repo, "git", "-c", "user.name=t", "-c", "user.email=t@example.invalid",
       "commit", "-q", "-m", message)


class RebaseTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        self.src = base / "src"
        (self.src / "chrome").mkdir(parents=True)
        (self.src / "components").mkdir()
        (self.src / "chrome" / "a.txt").write_text("line one\nline two\n")
        (self.src / "components" / "b.txt").write_text("old value\n")
        (self.src / "components" / "c.txt").write_text("first\nsecond\nthird\n")
        sh(self.src, "git", "init", "-q")
        commit(self.src, "base")
        self.fork = base / "fork"
        (self.fork / "src" / "vietbrowser").mkdir(parents=True)
        (self.fork / "patches").mkdir()
        (self.fork / "patches" / "0001-hook.patch").write_text(PATCH_A)
        (self.fork / "patches" / "0002-values.patch").write_text(PATCH_B)
        (self.fork / "patches" / "series").write_text("0001-hook.patch\n0002-values.patch\n")
        (self.fork / "branding").mkdir()
        (self.fork / "branding" / "branding.json").write_text(json.dumps({"copy": {}}))
        report = apply.apply(self.src, self.fork, check=False)
        self.assertIsNone(report.failed_patch)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_unapply_leaves_a_clean_checkout(self):
        result = rebase.unapply(self.src, self.fork)
        self.assertEqual(2, result["patches_reversed"])
        self.assertEqual([], rebase.modified(self.src))

    def test_unapply_refuses_work_that_is_in_no_patch_and_puts_the_overlay_back(self):
        with (self.src / "components" / "b.txt").open("a") as f:
            f.write("an edit no patch holds\n")
        with self.assertRaises(rebase.RebaseError) as raised:
            rebase.unapply(self.src, self.fork)
        self.assertIn("components/b.txt", str(raised.exception))
        self.assertIn("vietbrowser hook", (self.src / "chrome" / "a.txt").read_text())
        self.assertIn("an edit no patch holds", (self.src / "components" / "b.txt").read_text())

    def test_rejected_hunks_are_reported_and_the_rest_applied(self):
        rebase.unapply(self.src, self.fork)
        # Upstream changes c.txt so the second file's hunk no longer fits.
        (self.src / "components" / "c.txt").write_text("first\nsecond, upstream\nthird\n")
        commit(self.src, "upstream moves on")
        results = {r["patch"]: r for r in rebase.apply_with_rejects(self.src, self.fork)}
        self.assertEqual("applied", results["0001-hook.patch"]["result"])
        rejected = results["0002-values.patch"]
        self.assertEqual("rejected hunks", rejected["result"])
        self.assertEqual([{"file": "components/c.txt", "hunks": [1],
                           "rej": "components/c.txt.rej"}], rejected["files"])
        self.assertEqual("new value\n", (self.src / "components" / "b.txt").read_text())
        self.assertTrue((self.src / "components" / "c.txt.rej").exists())

    def test_refresh_rewrites_the_patch_from_the_checkout(self):
        (self.src / "chrome" / "a.txt").write_text("line one\nvietbrowser hook, fixed\nline two\n")
        patch = self.fork / "patches" / "0001-hook.patch"
        rebase.refresh(patch, self.src)
        text = patch.read_text()
        self.assertTrue(text.startswith("Purpose: add a hook.\n"))
        self.assertIn("+vietbrowser hook, fixed", text)

    def test_write_pin_keeps_comments(self):
        pin = Path(self.tmp.name) / "chromium.version"
        pin.write_text("# comment\nversion=1.0.0.1\nbranch=0\nchannel=Extended\n")
        values = rebase.write_pin({"version": "156.0.8078.149", "time": 1765152000000,
                                   "hashes": {"chromium": "abc"}}, "Extended", pin)
        self.assertEqual("8078", values["branch"])
        self.assertTrue(pin.read_text().startswith("# comment\nversion=156.0.8078.149\n"))


if __name__ == "__main__":
    unittest.main()

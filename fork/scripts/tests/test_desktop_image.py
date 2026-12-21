"""Tests for fork/scripts/desktop_image.py, the desktop image's file staging.

Run: python3 -m unittest discover -s fork/scripts/tests

These tests use a fake out/ folder. They do not build or run the image
(desktop_image.py smoke does that).
"""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import desktop_image  # noqa: E402


def fake_out(root: Path, skip: set[str] = frozenset(), locales=("en-US", "vi")) -> Path:
    out = root / "out" / "linux-dev"
    for name, _ in desktop_image.FILES:
        if name not in skip:
            (out / name).parent.mkdir(parents=True, exist_ok=True)
            (out / name).write_bytes(b"x")
    (out / "locales").mkdir(parents=True)
    for lang in locales:
        (out / "locales" / f"{lang}.pak").write_bytes(b"x")
        (out / "locales" / f"{lang}.pak.info").write_text("info")
    (out / "obj").mkdir()
    (out / "obj" / "big.o").write_bytes(b"x")
    return out


class FilesToStageTest(unittest.TestCase):
    def test_runtime_files_and_locale_packs_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = fake_out(Path(tmp))
            staged = {str(p) for p in desktop_image.files_to_stage(out)}
        self.assertIn("vietbrowser", staged)
        self.assertNotIn("chrome", staged)
        self.assertIn("locales/vi.pak", staged)
        self.assertIn("locales/en-US.pak", staged)
        self.assertNotIn("locales/vi.pak.info", staged)
        self.assertNotIn("obj/big.o", staged)

    def test_missing_required_file_is_reported(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = fake_out(Path(tmp), skip={"vietbrowser", "libEGL.so"})
            with self.assertRaisesRegex(desktop_image.ImageError, "vietbrowser, libEGL.so"):
                desktop_image.files_to_stage(out)

    def test_missing_optional_file_is_left_out(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = fake_out(Path(tmp), skip={"snapshot_blob.bin"})
            staged = {str(p) for p in desktop_image.files_to_stage(out)}
        self.assertNotIn("snapshot_blob.bin", staged)

    def test_no_locale_packs_is_reported(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = fake_out(Path(tmp), locales=())
            with self.assertRaisesRegex(desktop_image.ImageError, "locales"):
                desktop_image.files_to_stage(out)

    def test_stage_strips_binaries_and_writes_version(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = fake_out(Path(tmp))
            context = Path(tmp) / "context"
            with mock.patch.object(desktop_image.subprocess, "run") as run:
                desktop_image.stage(out, context, "0.1.0 (test)")
            stripped = {Path(call.args[0][-1]).name for call in run.call_args_list}
            self.assertEqual(stripped, desktop_image.STRIP)
            self.assertEqual((context / "vietbrowser" / "VERSION").read_text(), "0.1.0 (test)\n")
            for name in desktop_image.IMAGE_FILES:
                self.assertTrue((context / name).is_file(), name)

    def test_every_file_the_dockerfile_copies_is_staged(self):
        dockerfile = (desktop_image.IMAGE_DIR / "Dockerfile").read_text()
        copied = {line.split()[-2] for line in dockerfile.splitlines()
                  if line.startswith("COPY ")} - {"vietbrowser/"}
        self.assertEqual(copied, set(desktop_image.IMAGE_FILES) - {"Dockerfile"})


class ImageTagTest(unittest.TestCase):
    def test_clean_and_dirty_commits(self):
        record = {"vietbrowser_version": "0.1.0", "vietbrowser_commit": "0daa847abcdef"}
        self.assertEqual(desktop_image.image_tag(record), "0.1.0-dev-0daa847")
        record["vietbrowser_commit"] = "0daa847abcdef-dirty"
        self.assertEqual(desktop_image.image_tag(record), "0.1.0-dev-0daa847-dirty")


class PushTest(unittest.TestCase):
    def test_push_needs_private_confirmation(self):
        with mock.patch.object(desktop_image, "push") as push:
            code = desktop_image.main(["push", "--image", "vietbrowser-desktop:t",
                                       "--repository", "someone/vietbrowser-dev"])
        self.assertEqual(code, 2)
        push.assert_not_called()


if __name__ == "__main__":
    unittest.main()

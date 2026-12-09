"""Tests for fork/scripts/catalogs.py, the catalog check (task 4.1).

Run: python3 -m unittest discover -s fork/scripts/tests

The catalog tests read a small catalog (.grd) and its Vietnamese translations
(.xtb) with Chromium's grit library, from the checkout ($VB_CHROMIUM_ROOT/src,
default ~/vb-chromium/src). Without a checkout they are skipped, and reported
as skipped. The locale-folder tests need no checkout.
"""

from __future__ import annotations

import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import catalogs  # noqa: E402

CHECKOUT = Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser() / "src"
GRIT = CHECKOUT / "tools" / "grit"

GRD = """<?xml version="1.0" encoding="UTF-8"?>
<grit latest_public_release="0" current_release="1" source_lang_id="en">
  <outputs>
    <output filename="{name}_en-US.pak" type="data_package" lang="en" />
    <output filename="{name}_vi.pak" type="data_package" lang="vi" />
  </outputs>
  <translations>
    <file path="{name}_vi.xtb" lang="vi" />
  </translations>
  <release seq="1" allow_pseudo="false">
    <messages fallback_to_english="true">
      <message name="IDS_TRANSLATED" desc="d">Open a new tab</message>
      <message name="IDS_UNTRANSLATED" desc="d">Close the window</message>
      <message name="IDS_PLACEHOLDER_ONLY" desc="d"><ph name="MESSAGE">$1<ex>Text</ex></ph></message>
      <if expr="is_android">
        <message name="IDS_NOT_BUILT" desc="d">Only on Android</message>
      </if>
      <message name="IDS_NOT_TRANSLATEABLE" desc="d" translateable="false">VietBrowser</message>
    </messages>
  </release>
</grit>
"""

XTB = """<?xml version="1.0" ?>
<!DOCTYPE translationbundle>
<translationbundle lang="vi">
<translation id="{id}">Mở thẻ mới</translation>
</translationbundle>
"""

NINJA = """rule grit_{name}
  command = python3 ../../tools/grit/grit.py -i ../../fixture/{name}.grd build -o gen -D _chromium -D is_android=false -t linux --translate-genders
build gen/{name}_en-US.pak gen/{name}_vi.pak: grit_{name} ../../fixture/{name}.grd
"""


@unittest.skipUnless(GRIT.is_dir(), f"needs Chromium's grit library ({GRIT})")
class CatalogTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.src = Path(self.tmp.name) / "src"
        self.out = self.src / "out" / "test"
        (self.src / "fixture").mkdir(parents=True)
        (self.src / "tools").mkdir()
        (self.src / "tools" / "grit").symlink_to(GRIT)
        self.out.mkdir(parents=True)
        sys.path.insert(0, str(GRIT))
        from grit.extern import tclib
        self.translated_id = tclib.GenerateMessageId("Open a new tab")

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def write_build(self, names: list[str], locales: list[str]) -> None:
        ninja = ""
        for name in names:
            (self.src / "fixture" / f"{name}.grd").write_text(GRD.format(name=name))
            (self.src / "fixture" / f"{name}_vi.xtb").write_text(XTB.format(id=self.translated_id))
            ninja += NINJA.format(name=name)
        for locale in locales:
            inputs = " ".join(f"gen/{name}_{locale}.pak" for name in names)
            ninja += f"build locales/{locale}.pak locales/{locale}.pak.info: repack | {inputs}\n"
        (self.out / "toolchain.ninja").write_text(ninja)

    def test_untranslated_message_is_named_and_the_rest_pass(self) -> None:
        self.write_build(["strings"], ["en-US", "vi"])
        [result] = catalogs.check(self.src, self.out)
        self.assertEqual(result.catalog, "fixture/strings.grd")
        # Translated, untranslated and placeholder-only count; the Android-only
        # message is not built and the untranslatable one needs no translation.
        self.assertEqual(result.messages, 3)
        self.assertEqual(result.missing, [("IDS_UNTRANSLATED", "Close the window")])
        self.assertEqual(result.exempt_placeholder_only, 1)
        self.assertEqual(result.exempt_locale_settings, 0)

    def test_locale_settings_catalog_is_exempt(self) -> None:
        self.write_build(["app_locale_settings"], ["en-US", "vi"])
        [result] = catalogs.check(self.src, self.out)
        self.assertEqual(result.missing, [])
        self.assertEqual(result.exempt_locale_settings, 2)

    def test_every_catalog_of_the_vietnamese_pack_is_read(self) -> None:
        self.write_build(["first", "second"], ["en-US", "vi"])
        self.assertEqual([r.catalog for r in catalogs.check(self.src, self.out)],
                         ["fixture/first.grd", "fixture/second.grd"])

    def test_a_build_without_a_vietnamese_pack_is_an_error(self) -> None:
        self.write_build(["strings"], ["en-US"])
        with self.assertRaises(catalogs.CatalogError):
            catalogs.check(self.src, self.out)


class LocalesTest(unittest.TestCase):
    def check(self, built: list[str], files: list[str]) -> dict:
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            (out / "locales").mkdir()
            for name in files:
                (out / "locales" / f"{name}.pak").write_bytes(b"")
            ninja = "".join(f"build locales/{name}.pak locales/{name}.pak.info: repack | x\n"
                            for name in built)
            return catalogs.check_locales(out, ninja)

    def test_vietnamese_and_english_with_gendered_packs_pass(self) -> None:
        names = ["en-US", "en-US_FEMININE", "vi", "vi_FEMININE", "vi_MASCULINE", "vi_NEUTER"]
        self.assertEqual(self.check(names, names), {"extra": [], "missing": [], "stale": []})

    def test_another_built_locale_fails(self) -> None:
        names = ["en-US", "vi", "fr", "fr_NEUTER"]
        self.assertEqual(self.check(names, names)["extra"], ["fr"])

    def test_a_missing_locale_fails(self) -> None:
        self.assertEqual(self.check(["en-US"], ["en-US"])["missing"], ["vi"])

    def test_files_left_by_an_older_build_are_named(self) -> None:
        result = self.check(["en-US", "vi"], ["en-US", "vi", "fr", "de_FEMININE"])
        self.assertEqual(result["stale"], ["de_FEMININE", "fr"])
        self.assertEqual(result["extra"], [])


if __name__ == "__main__":
    unittest.main()

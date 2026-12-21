"""Tests for fork/scripts/rebrand.py (task 2.2).

Run: python3 -m unittest discover -s fork/scripts/tests

The strings test needs grit from a Chromium checkout ($VB_CHROMIUM_ROOT/src,
default ~/vb-chromium/src); without one it is skipped, and reported as skipped.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import rebrand  # noqa: E402

CHECKOUT = Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser() / "src"

GRD = """<?xml version="1.0" encoding="utf-8"?>
<grit latest_public_release="0" current_release="1" source_lang_id="en" enc_check="möl">
  <outputs>
    <output filename="grit/branded_strings.h" type="rc_header">
      <emit emit_type='prepend'></emit>
    </output>
    <output filename="branded_strings_vi.pak" type="data_package" lang="vi" />
  </outputs>
  <translations>
    <file path="resources/chromium_strings_vi.xtb" lang="vi" />
  </translations>
  <release seq="1">
    <messages fallback_to_english="true">
      <part file="settings_chromium_strings.grdp" />
      <message name="IDS_PRODUCT_NAME" desc="The product name; Chromium in desc stays">
        Chromium
      </message>
      <message name="IDS_ABOUT_VERSION_COPYRIGHT" desc="Copyright">
        Copyright The Chromium Authors.
      </message>
      <message name="IDS_LICENSE" desc="License">
        Chromium is made possible by the <ph name="BEGIN_LINK_CHROMIUM">&lt;a&gt;</ph>Chromium<ph name="END_LINK_CHROMIUM">&lt;/a&gt;</ph> project.
      </message>
      <message name ="IDS_SPACED" desc="Odd spacing before the equals sign">
        Open Gemini in Chromium
      </message>
      <message name="IDS_PLAIN" desc="No product name">
        Open a new tab
      </message>
      <message name="IDS_OS" desc="ChromiumOS is another product">
        Restart ChromiumOS
      </message>
    </messages>
  </release>
</grit>
"""
GRDP = """<?xml version="1.0" encoding="utf-8"?>
<grit-part>
  <message name="IDS_SETTINGS_TITLE" desc="Settings title">
    Chromium settings
  </message>
</grit-part>
"""
VI = {
    "IDS_PRODUCT_NAME": "Chromium",
    "IDS_ABOUT_VERSION_COPYRIGHT": "Bản quyền Tác giả Chromium.",
    "IDS_LICENSE": 'Chromium có được nhờ dự án <ph name="BEGIN_LINK_CHROMIUM" />Chromium<ph name="END_LINK_CHROMIUM" />.',
    "IDS_SPACED": "Mở Gemini trong Chromium",
    "IDS_PLAIN": "Mở thẻ mới",
    "IDS_OS": "Khởi động lại ChromiumOS",
    "IDS_SETTINGS_TITLE": "Cài đặt Chromium",
}
CONFIG = {
    "strings": {
        "replace": ["Chromium", "VietBrowser"],
        "rename": ["chromium_strings", "vietbrowser_strings"],
        "keep_messages": ["IDS_ABOUT_VERSION_COPYRIGHT"],
        "keep_before": ['<ph name="END_LINK_CHROMIUM"'],
        "files": [{"from": "chrome/app/chromium_strings.grd",
                   "to": "chrome/app/vietbrowser_strings.grd"}],
    }
}


def sh(cwd: Path, *cmd: str) -> str:
    return subprocess.run(cmd, cwd=cwd, check=True, capture_output=True, text=True).stdout


def git_repo(path: Path) -> None:
    sh(path, "git", "init", "-q")
    sh(path, "git", "add", ".")
    sh(path, "git", "-c", "user.name=t", "-c", "user.email=t@example.invalid",
       "commit", "-q", "-m", "base")


class MirrorTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        self.src = base / "src"
        theme = self.src / "theme" / "chromium"
        (theme / "linux").mkdir(parents=True)
        (theme / "logo.png").write_bytes(b"chromium logo")
        (theme / "linux" / "logo_16.png").write_bytes(b"chromium small logo")
        (theme / "other.png").write_bytes(b"not a logo")
        (theme / "source.ai").write_bytes(b"artwork")
        git_repo(self.src)
        self.fork = base / "fork"
        override = self.fork / "branding" / "overrides" / "theme" / "vietbrowser"
        (override / "linux").mkdir(parents=True)
        (override / "logo.png").write_bytes(b"vietbrowser logo")
        (override / "linux" / "logo_16.png").write_bytes(b"vietbrowser small logo")
        self.cfg = {"overrides": "overrides", "mirror": [
            {"from": "theme/chromium", "to": "theme/vietbrowser", "skip": ["*.ai"]}]}

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_mirror_copies_overrides_and_is_idempotent(self) -> None:
        first = rebrand.mirror(self.src, self.fork, self.cfg, check=False)
        self.assertEqual(first, [{"to": "theme/vietbrowser", "files": 3, "overridden": 2,
                                  "written": 3, "removed": 0}])
        dest = self.src / "theme" / "vietbrowser"
        self.assertEqual((dest / "logo.png").read_bytes(), b"vietbrowser logo")
        self.assertEqual((dest / "linux" / "logo_16.png").read_bytes(), b"vietbrowser small logo")
        self.assertEqual((dest / "other.png").read_bytes(), b"not a logo")
        self.assertFalse((dest / "source.ai").exists())
        self.assertEqual((self.src / "theme" / "chromium" / "logo.png").read_bytes(),
                         b"chromium logo", "Chromium's own file changed")
        second = rebrand.mirror(self.src, self.fork, self.cfg, check=False)
        self.assertEqual(second[0]["written"], 0)
        self.assertEqual(second[0]["removed"], 0)

    def test_check_mode_writes_nothing(self) -> None:
        report = rebrand.mirror(self.src, self.fork, self.cfg, check=True)
        self.assertEqual(report[0]["written"], 3)
        self.assertFalse((self.src / "theme" / "vietbrowser").exists())

    def test_stale_files_are_removed(self) -> None:
        rebrand.mirror(self.src, self.fork, self.cfg, check=False)
        stale = self.src / "theme" / "vietbrowser" / "gone.png"
        stale.write_bytes(b"left over")
        report = rebrand.mirror(self.src, self.fork, self.cfg, check=False)
        self.assertEqual(report[0]["removed"], 1)
        self.assertFalse(stale.exists())

    def test_override_must_replace_a_chromium_file(self) -> None:
        extra = self.fork / "branding" / "overrides" / "theme" / "vietbrowser" / "typo.png"
        extra.write_bytes(b"?")
        with self.assertRaises(rebrand.BrandingError):
            rebrand.mirror(self.src, self.fork, self.cfg, check=False)

    def test_destination_must_not_hold_chromium_files(self) -> None:
        self.cfg["mirror"][0]["to"] = "theme/chromium"
        with self.assertRaises(rebrand.BrandingError):
            rebrand.mirror(self.src, self.fork, self.cfg, check=False)


@unittest.skipUnless((CHECKOUT / "tools" / "grit" / "grit").is_dir(),
                     f"needs grit from a Chromium checkout at {CHECKOUT}")
class StringsTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.src = Path(self.tmp.name) / "src"
        app = self.src / "chrome" / "app"
        (app / "resources").mkdir(parents=True)
        (app / "chromium_strings.grd").write_text(GRD, encoding="utf-8")
        (app / "settings_chromium_strings.grdp").write_text(GRDP, encoding="utf-8")
        # grit is imported from the real checkout; link it into the fake one.
        (self.src / "tools").mkdir()
        (self.src / "tools" / "grit").symlink_to(CHECKOUT / "tools" / "grit")
        self.ids = dict(rebrand.message_ids(self.src, app / "chromium_strings.grd"))
        entries = "\n".join(f'<translation id="{self.ids[n]}">{t}</translation>' for n, t in VI.items())
        (app / "resources" / "chromium_strings_vi.xtb").write_text(
            '<?xml version="1.0" ?>\n<!DOCTYPE translationbundle>\n'
            f'<translationbundle lang="vi">\n{entries}\n</translationbundle>\n', encoding="utf-8")
        git_repo(self.src)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_catalogs_rebranded_and_translations_moved_to_new_ids(self) -> None:
        app = self.src / "chrome" / "app"
        before = sh(self.src, "git", "status", "--porcelain")
        report = rebrand.strings(self.src, CONFIG, check=False)
        self.assertEqual(report[0]["messages"], 7)
        self.assertEqual(report[0]["messages_changed"], 4)
        self.assertEqual(report[0]["files"], 3)
        self.assertEqual(sh(self.src, "git", "diff"), "", "a Chromium file changed")
        self.assertEqual(before, "")

        grd = (app / "vietbrowser_strings.grd").read_text(encoding="utf-8")
        self.assertIn('<part file="settings_vietbrowser_strings.grdp" />', grd)
        self.assertIn('<file path="resources/vietbrowser_strings_vi.xtb" lang="vi" />', grd)
        self.assertIn("Copyright The Chromium Authors.", grd)
        self.assertIn("VietBrowser is made possible by the", grd)
        self.assertIn('</ph>Chromium<ph name="END_LINK_CHROMIUM">', grd)
        self.assertIn("Open Gemini in VietBrowser", grd)
        self.assertIn("Restart ChromiumOS", grd)
        self.assertIn('desc="The product name; Chromium in desc stays"', grd)
        self.assertIn("VietBrowser settings",
                      (app / "settings_vietbrowser_strings.grdp").read_text(encoding="utf-8"))

        new_ids = dict(rebrand.message_ids(self.src, app / "vietbrowser_strings.grd"))
        xtb = (app / "resources" / "vietbrowser_strings_vi.xtb").read_text(encoding="utf-8")
        expected = {
            "IDS_PRODUCT_NAME": "VietBrowser",
            "IDS_ABOUT_VERSION_COPYRIGHT": "Bản quyền Tác giả Chromium.",
            "IDS_LICENSE": 'VietBrowser có được nhờ dự án <ph name="BEGIN_LINK_CHROMIUM" />Chromium<ph name="END_LINK_CHROMIUM" />.',
            "IDS_SPACED": "Mở Gemini trong VietBrowser",
            "IDS_PLAIN": "Mở thẻ mới",
            "IDS_OS": "Khởi động lại ChromiumOS",
            "IDS_SETTINGS_TITLE": "Cài đặt VietBrowser",
        }
        for name, text in expected.items():
            self.assertIn(f'<translation id="{new_ids[name]}">{text}</translation>', xtb, name)
        self.assertNotEqual(new_ids["IDS_PRODUCT_NAME"], self.ids["IDS_PRODUCT_NAME"])
        self.assertEqual(new_ids["IDS_PLAIN"], self.ids["IDS_PLAIN"])
        self.assertEqual(new_ids["IDS_ABOUT_VERSION_COPYRIGHT"], self.ids["IDS_ABOUT_VERSION_COPYRIGHT"])

        again = rebrand.strings(self.src, CONFIG, check=False)
        self.assertEqual(again[0]["written"], 0, "second run rewrote files")

    def test_generated_paths_must_be_new_files(self) -> None:
        cfg = json.loads(json.dumps(CONFIG))
        cfg["strings"]["files"][0]["to"] = "chrome/app/chromium_strings.grd"
        with self.assertRaises(rebrand.BrandingError):
            rebrand.strings(self.src, cfg, check=False)


class AddressesTest(unittest.TestCase):
    """Built-in page addresses in message text (rebrand-addresses-and-program-name, design D4)."""

    def setUp(self) -> None:
        branding = json.loads((Path(__file__).resolve().parents[2] / "branding" / "branding.json")
                              .read_text(encoding="utf-8"))
        # The shipped rules: product names and the address prefixes.
        self.rebrander = rebrand.Rebrander({}, branding["product_names"])

    def test_shown_address_reads_vietbrowser(self) -> None:
        # covers: builtin-page-addresses/vietbrowser-addresses-in-the-interface-text#text-naming-an-address
        self.assertEqual(self.rebrander.text("Go to chrome://extensions, then chrome://flags"),
                         "Go to vietbrowser://extensions, then vietbrowser://flags")
        self.assertEqual(self.rebrander.text("Mở chrome://extensions trong Chromium"),
                         "Mở vietbrowser://extensions trong VietBrowser")
        self.assertEqual(self.rebrander.text('Link text <a href="$1">chrome://policy</a>'),
                         'Link text <a href="$1">vietbrowser://policy</a>')

    def test_link_target_keeps_chrome(self) -> None:
        # covers: builtin-page-addresses/vietbrowser-addresses-in-the-interface-text#link-inside-a-text
        for text in ['<a href="chrome://extensions">check your extensions</a>',
                     "<a href='chrome://extensions'>x</a>",
                     '<ph name="BEGIN_LINK">&lt;a href="chrome://extensions"&gt;</ph>x',
                     "&lt;a href=&quot;chrome://settings&quot;&gt;x",
                     '<img src="chrome://theme/IDR_X">',
                     '<a href = "chrome://extensions">x</a>']:
            self.assertEqual(self.rebrander.text(text), text)
        self.assertEqual(
            self.rebrander.text('<a href="chrome://extensions">chrome://extensions</a>'),
            '<a href="chrome://extensions">vietbrowser://extensions</a>')

    def test_other_schemes_and_words_unchanged(self) -> None:
        for text in ["chrome-extension://abc/page.html", "Open chrome.exe", "the chrome of a window",
                     "vietbrowser://settings"]:
            self.assertEqual(self.rebrander.text(text), text)

    def test_description_is_not_message_text(self) -> None:
        grd = ('<message name="IDS_X" desc="Shown in tab -> page info and in chrome://apps">\n'
               '  Open chrome://apps in Chromium\n</message>')
        self.assertEqual(self.rebrander.catalog(grd, rename=False),
                         '<message name="IDS_X" desc="Shown in tab -> page info and in chrome://apps">\n'
                         '  Open vietbrowser://apps in VietBrowser\n</message>')

    def test_without_the_rule_nothing_changes(self) -> None:
        plain = rebrand.Rebrander({}, {"replace": ["Chromium", "VietBrowser"]})
        self.assertEqual(plain.text("Go to chrome://extensions"), "Go to chrome://extensions")


if __name__ == "__main__":
    unittest.main()

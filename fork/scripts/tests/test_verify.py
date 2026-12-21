"""Tests for fork/scripts/verify.py, the string audit (task 2.4).

Run: python3 -m unittest discover -s fork/scripts/tests

Most tests build small locale packs with their own writer. Two more need a
Chromium checkout ($VB_CHROMIUM_ROOT/src, default ~/vb-chromium/src): one
writes packs with Chromium's own pack writer (grit), and one plants a
"Google Chrome" string in a copy of the branded build's locale packs
(out/linux-dev). Without them those tests are skipped, and reported as
skipped.
"""

from __future__ import annotations

import contextlib
import io
import json
import os
import shutil
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import verify  # noqa: E402

CHECKOUT = Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser() / "src"
BUILD = CHECKOUT / "out" / "linux-dev"
GRIT = CHECKOUT / "tools" / "grit"

AUDIT = {
    "languages": ["en-US", "vi"],
    "forbidden": [
        {"term": "Google Chrome", "pattern": "Google Chrome"},
        {"term": "Chrome", "pattern": "\\bChrome\\b"},
        {"term": "Chromium", "pattern": "\\bChromium\\b"},
    ],
    "allowed_phrases": [
        {"pattern": "Chrome Web Store", "reason": "store name"},
        {"pattern": "Chrome Extensions and Chrome Web Store skill", "reason": "skill name"},
    ],
    "allowed_messages": [
        {"name": "IDS_ABOUT_VERSION_COMPANY_NAME", "terms": ["Chromium"], "reason": "attribution"},
    ],
}

CLEAN = {
    100: "VietBrowser",
    101: "Get extensions from the Chrome Web Store",
    102: "The Chromium Authors",
    103: "Install the Chrome Extensions and Chrome Web Store skill",
}
HEADER = ("#define IDS_PRODUCT_NAME 100\n#define IDS_WEBSTORE 101\n"
          "#define IDS_ABOUT_VERSION_COMPANY_NAME 102\n#define IDS_SKILL 103\n"
          "#define IDS_PLANTED 104\n")


def write_pak(path: Path, strings: dict[int, str | bytes]) -> None:
    """A format-5, UTF-8 pack without aliases (the layout Chromium writes).
    Values are text, or bytes for resources stored as they are (compressed)."""
    ids = sorted(strings)
    blobs = [v if isinstance(v, bytes) else v.encode("utf-8") for v in (strings[i] for i in ids)]
    offset = 12 + (len(ids) + 1) * 6
    table = b""
    for rid, blob in zip(ids, blobs):
        table += struct.pack("<HI", rid, offset)
        offset += len(blob)
    table += struct.pack("<HI", 0, offset)
    path.write_bytes(struct.pack("<IBxxxHH", 5, 1, len(ids), 0) + table + b"".join(blobs))


def chromium_data_pack():
    """grit's pack module from the checkout. Other tests import grit from
    temporary trees that are gone by now, so forget any grit loaded before."""
    for name in [m for m in sys.modules if m == "grit" or m.startswith("grit.")]:
        del sys.modules[name]
    sys.path.insert(0, str(GRIT))
    try:
        from grit.format import data_pack  # type: ignore
    finally:
        sys.path.pop(0)
    return data_pack


def run(argv: list[str]) -> tuple[int, str, str]:
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = verify.main(argv)
    return code, out.getvalue(), err.getvalue()


class StringAuditTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.audit = self.tmp / "audit.json"
        self.audit.write_text(json.dumps(AUDIT))
        self.header = self.tmp / "strings.h"
        self.header.write_text(HEADER)

    def audit_packs(self, en: dict[int, str], vi: dict[int, str]) -> tuple[int, list[dict]]:
        write_pak(self.tmp / "en-US.pak", en)
        write_pak(self.tmp / "vi.pak", vi)
        code, out, _ = run(["strings", "--pak", f"en-US={self.tmp / 'en-US.pak'}",
                            "--pak", f"vi={self.tmp / 'vi.pak'}", "--names", str(self.header),
                            "--audit-file", str(self.audit), "--json"])
        return code, json.loads(out)[0]["findings"] if out else []

    def test_clean_packs_pass(self) -> None:
        code, findings = self.audit_packs(CLEAN, CLEAN)
        self.assertEqual((code, findings), (0, []))

    def test_planted_google_chrome_fails(self) -> None:
        code, findings = self.audit_packs(CLEAN, {**CLEAN, 104: "Chào mừng bạn đến với Google Chrome"})
        self.assertEqual(code, 1)
        self.assertEqual([(f["lang"], f["resource_id"], f["names"], f["term"]) for f in findings],
                         [("vi", 104, ["IDS_PLANTED"], "Google Chrome")])

    def test_chrome_alone_fails_but_store_name_passes(self) -> None:
        code, findings = self.audit_packs({**CLEAN, 104: "Chrome Web Store opens in Chrome"}, CLEAN)
        self.assertEqual(code, 1)
        self.assertEqual([(f["term"], f["text"]) for f in findings],
                         [("Chrome", "Chrome Web Store opens in Chrome")])

    def test_chromium_is_allowed_only_in_listed_messages(self) -> None:
        code, findings = self.audit_packs(CLEAN, {**CLEAN, 104: "Chromium"})
        self.assertEqual(code, 1)
        self.assertEqual([(f["resource_id"], f["term"]) for f in findings], [(104, "Chromium")])

    def test_finding_shows_text_around_the_name(self) -> None:
        text = "x" * 300 + " Chrome " + "y" * 300
        _, findings = self.audit_packs({**CLEAN, 104: text}, CLEAN)
        excerpt = findings[0]["text"]
        self.assertIn("Chrome", excerpt)
        self.assertTrue(excerpt.startswith("...") and excerpt.endswith("..."))

    def with_shipped_address_rule(self) -> None:
        """Adds fork/string-audit.json's rule for chrome:// addresses to the test audit."""
        shipped = json.loads((Path(__file__).resolve().parents[2] / "string-audit.json")
                             .read_text(encoding="utf-8"))
        rule = next(f for f in shipped["forbidden"] if f["term"] == "chrome:// address")
        self.audit.write_text(json.dumps({**AUDIT, "forbidden": AUDIT["forbidden"] + [rule]}))

    def test_planted_visible_address_fails(self) -> None:
        # covers: builtin-page-addresses/vietbrowser-addresses-in-the-interface-text#string-audit-before-release
        self.with_shipped_address_rule()
        code, findings = self.audit_packs(
            {**CLEAN, 104: 'Type chrome://extensions or <a href="$1">chrome://policy</a>'},
            {**CLEAN, 104: "Nhập chrome://extensions vào thanh địa chỉ"})
        self.assertEqual(code, 1)
        self.assertEqual(sorted((f["lang"], f["resource_id"], f["term"]) for f in findings),
                         [("en-US", 104, "chrome:// address"), ("vi", 104, "chrome:// address")])

    def test_address_as_link_target_passes(self) -> None:
        # covers: builtin-page-addresses/vietbrowser-addresses-in-the-interface-text#string-audit-before-release
        self.with_shipped_address_rule()
        code, findings = self.audit_packs(
            {**CLEAN, 104: '<a href="chrome://extensions">check your extensions</a> at vietbrowser://extensions'},
            {**CLEAN, 104: "<img src='chrome://theme/IDR_X'> chrome-extension://abc/"})
        self.assertEqual((code, findings), (0, []))

    def test_exception_without_reason_is_an_error(self) -> None:
        broken = json.loads(json.dumps(AUDIT))
        broken["allowed_phrases"].append({"pattern": "Chrome"})
        self.audit.write_text(json.dumps(broken))
        write_pak(self.tmp / "en-US.pak", CLEAN)
        write_pak(self.tmp / "vi.pak", CLEAN)
        code, _, err = run(["strings", "--pak", f"en-US={self.tmp / 'en-US.pak'}",
                            "--pak", f"vi={self.tmp / 'vi.pak'}", "--audit-file", str(self.audit)])
        self.assertEqual(code, 2)
        self.assertIn("needs a reason", err)

    def test_missing_language_is_an_error(self) -> None:
        write_pak(self.tmp / "en-US.pak", CLEAN)
        code, _, err = run(["strings", "--pak", f"en-US={self.tmp / 'en-US.pak'}",
                            "--audit-file", str(self.audit)])
        self.assertEqual(code, 2)
        self.assertIn("no locale pack for vi", err)


@unittest.skipUnless((GRIT / "grit").is_dir(), f"needs grit from a Chromium checkout ({GRIT})")
class GritPackTest(unittest.TestCase):
    """verify.py's pack reader agrees with Chromium's writer, aliases included."""

    def test_reader_matches_chromium_writer(self) -> None:
        data_pack = chromium_data_pack()
        strings = {**CLEAN, 104: "Google Chrome", 105: "Google Chrome", 200: "Tiếng Việt có dấu"}
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "vi.pak"
            data_pack.WriteDataPack({k: v.encode("utf-8") for k, v in strings.items()},
                                    str(path), data_pack.UTF8)
            self.assertEqual(data_pack.ReadDataPack(str(path)).aliases, {105: 104})
            self.assertEqual(verify.read_pak(path), strings)


@unittest.skipUnless((BUILD / "locales" / "vi.pak").exists() and (GRIT / "grit").is_dir(),
                     f"needs the branded build's locale packs ({BUILD / 'locales'})")
class BrandedBuildTest(unittest.TestCase):
    """The audit passes on the branded build and fails once "Google Chrome" is planted in it."""

    def setUp(self) -> None:
        self.data_pack = chromium_data_pack()
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.headers = sorted((BUILD / "gen").rglob("grit/*.h"))
        self.names = verify.message_names(self.headers)

    def audit(self, packs: dict[str, Path]) -> tuple[int, list[dict]]:
        argv = ["strings", "--json"]
        for lang, path in packs.items():
            argv += ["--pak", f"{lang}={path}"]
        for header in self.headers:
            argv += ["--names", str(header)]
        code, out, err = run(argv)
        self.assertNotEqual(code, 2, err)
        return code, json.loads(out)[0]["findings"]

    def test_branded_build_passes(self) -> None:
        code, findings = self.audit({lang: BUILD / "locales" / f"{lang}.pak" for lang in ("en-US", "vi")})
        self.assertEqual((code, findings), (0, []))

    def test_planted_google_chrome_in_build_catalog_fails(self) -> None:
        # Replace the vi text of the about page's product name message with a
        # string that names Google Chrome, and write the pack back with
        # Chromium's own writer.
        contents = self.data_pack.ReadDataPack(str(BUILD / "locales" / "vi.pak"))
        target = next(rid for rid, names in sorted(self.names.items())
                      if "IDS_PRODUCT_NAME" in names and rid in contents.resources)
        resources = dict(contents.resources)
        resources[target] = "Trình duyệt Google Chrome".encode("utf-8")
        planted = self.tmp / "vi.pak"
        self.data_pack.WriteDataPack(resources, str(planted), contents.encoding)
        code, findings = self.audit({"en-US": BUILD / "locales" / "en-US.pak", "vi": planted})
        self.assertEqual(code, 1)
        self.assertEqual([(f["lang"], f["resource_id"], f["term"]) for f in findings],
                         [("vi", target, "Google Chrome")])
        self.assertIn("IDS_PRODUCT_NAME", findings[0]["names"])


# Key-shaped test values, assembled at run time so this file holds none.
API_KEY = "AIza" + "Sy" + "A" * 33
CLIENT_ID = "123456789012-" + "a" * 32 + ".apps.googleusercontent.com"
SECRET = "GOCSPX-" + "b" * 28
ANTHROPIC_KEY = "sk-" + "ant-api03-" + "c" * 93 + "AA"


class KeysTest(unittest.TestCase):
    """verify.py keys: build defines and key-shaped strings in shipped files."""

    def setUp(self) -> None:
        self.out = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.out)
        (self.out / "obj" / "google_apis").mkdir(parents=True)
        (self.out / "obj" / "google_apis" / "google_apis.ninja").write_text(
            "defines = -DGOOGLE_PROTOBUF_NO_RTTI -DUSE_UDEV\n")
        (self.out / "vietbrowser").write_bytes(b"\x7fELF binary text without keys")
        (self.out / "locales").mkdir()
        write_pak(self.out / "locales" / "vi.pak", CLEAN)
        write_pak(self.out / "resources.pak", {1: "<svg>data:AIzauJ3rqcTKdeyFSZeDYBRegDwIMMVTXTNQrNCx</svg>"})
        (self.out / "gen" / "grit").mkdir(parents=True)
        (self.out / "gen" / "grit" / "res.h").write_text("#define IDR_CRUX_JS 7\n")
        self.brotli = self.out / "no-brotli"
        self.brotli.write_text("")

    def check(self) -> verify.CheckResult:
        return verify.check_keys(self.out, self.brotli)

    def test_clean_build_passes(self) -> None:
        result = self.check()
        self.assertEqual((result.passed, result.findings), (True, []))
        self.assertIn("3 shipped files (5 pack resources)", result.summary)

    def test_key_defines_fail(self) -> None:
        (self.out / "obj" / "google_apis" / "google_apis.ninja").write_text(
            'defines = -DGOOGLE_API_KEY=\\"x\\" -DUSE_OFFICIAL_GOOGLE_API_KEYS=1\n')
        kinds = sorted(f["kind"] for f in self.check().findings)
        self.assertEqual(kinds, ["build defines GOOGLE_API_KEY", "build defines USE_OFFICIAL_GOOGLE_API_KEYS"])

    def test_planted_keys_in_the_binary_fail(self) -> None:
        (self.out / "vietbrowser").write_bytes(f"\0{API_KEY}\0{CLIENT_ID}\0{SECRET}\0".encode())
        found = sorted((f["kind"], f["where"]) for f in self.check().findings)
        self.assertEqual(found, [("Google API key", "vietbrowser"), ("OAuth client ID", "vietbrowser"),
                                 ("OAuth client secret", "vietbrowser")])

    def test_planted_key_in_a_compressed_pack_resource_fails(self) -> None:
        import gzip
        write_pak(self.out / "resources.pak",
                  {1: "plain", 7: gzip.compress(f"const KEY = '{API_KEY}';".encode())})
        found = [(f["kind"], f["where"]) for f in self.check().findings]
        self.assertEqual(found, [("Google API key", "resources.pak resource 7 (IDR_CRUX_JS)")])

    @unittest.skipUnless((BUILD / "brotli").is_file(), f"needs Chromium's brotli tool ({BUILD / 'brotli'})")
    def test_planted_key_in_a_brotli_resource_fails(self) -> None:
        import subprocess
        packed = subprocess.run([str(BUILD / "brotli"), "-c"], input=f"x{CLIENT_ID}x".encode(),
                                capture_output=True, check=True).stdout
        write_pak(self.out / "resources.pak", {7: b"\x1e\x9b" + b"\0" * 6 + packed})  # grit's brotli header
        found = [(f["kind"], f["where"]) for f in verify.check_keys(self.out, BUILD / "brotli").findings]
        self.assertEqual(found, [("OAuth client ID", "resources.pak resource 7 (IDR_CRUX_JS)")])

    def test_key_shaped_text_inside_a_longer_token_is_not_a_key(self) -> None:
        self.assertEqual(list(verify.key_matches(b"xAIzaSy" + b"A" * 33)), [])
        self.assertEqual(len(list(verify.key_matches(f" {API_KEY} ".encode()))), 1)

    # covers: model-gateway/provider-key-held-by-the-gateway-only#build-and-repository-without-the-key
    def test_planted_anthropic_key_fails_and_is_named(self) -> None:
        (self.out / "vietbrowser").write_bytes(f"\0{ANTHROPIC_KEY}\0".encode())
        findings = self.check().findings
        self.assertEqual([(f["kind"], f["where"]) for f in findings],
                         [("Anthropic API key", "vietbrowser")])
        self.assertNotIn(ANTHROPIC_KEY, json.dumps(findings))  # reported masked
        for not_a_key in (b"sk-ant-test-0000", b"x" + ANTHROPIC_KEY.encode(),
                          b"sk-ant-api03-short"):
            self.assertEqual(list(verify.key_matches(not_a_key)), [], not_a_key)

    # covers: model-gateway/provider-key-held-by-the-gateway-only#build-and-repository-without-the-key
    def test_repository_holds_no_key(self) -> None:
        import subprocess
        repo = Path(__file__).resolve().parents[3]
        names = subprocess.run(["git", "-C", str(repo), "ls-files", "-z"], check=True,
                               capture_output=True).stdout.split(b"\0")
        found = []
        for name in filter(None, names):
            path = repo / name.decode()
            if path.is_file() and not path.is_symlink():
                found += verify.scan_for_keys(path.read_bytes(), name.decode())
        # Patches 0006 and 0007 quote, in the lines they remove, the public
        # Google values Chromium ships; this scan is about provider keys.
        self.assertEqual([f for f in found if f["kind"] == "Anthropic API key"], [])
        self.assertGreater(len(names), 100)


class TrafficCheckTest(unittest.TestCase):
    """verify.py's traffic check reads the traffic test's report (task 3.5)."""

    def run_check(self, scenarios: dict, passed: bool) -> verify.CheckResult:
        from unittest import mock
        with tempfile.TemporaryDirectory() as tmp:
            report_path = Path(tmp) / "report.json"
            report_path.write_text(json.dumps(
                {"target": "linux-dev", "passed": passed, "scenarios": scenarios}))
            run = mock.Mock(returncode=0 if passed else 1, stdout=f"report {report_path}\n",
                            stderr="")
            with mock.patch.object(verify.subprocess, "run", return_value=run):
                return verify.check_traffic("linux-dev", 1)

    @staticmethod
    def host(name: str, status: str, decision: str | None = None) -> dict:
        return {"host": name, "status": status, "decision": decision}

    def test_listed_hosts_pass(self) -> None:
        result = self.run_check({"first-run-idle": {"hosts": [
            self.host("listed.example", "listed")]}}, passed=True)
        self.assertTrue(result.passed)
        self.assertEqual(result.findings, [])

    def test_unlisted_and_pending_hosts_fail_and_are_named_apart(self) -> None:
        result = self.run_check({
            "first-run-idle": {"hosts": [
                self.host("planted.example", "unlisted"),
                self.host("update.example", "pending", "0.4(d)"),
                self.host("listed.example", "listed")]},
            "renderer-crash": {"hosts": [self.host("update.example", "pending", "0.4(d)")]},
        }, passed=False)
        self.assertFalse(result.passed)
        self.assertIn("1 unlisted (planted.example)", result.summary)
        self.assertIn("1 pending (update.example)", result.summary)
        self.assertEqual([f["where"] for f in result.findings], [
            "first-run-idle: planted.example", "first-run-idle: update.example",
            "renderer-crash: update.example"])
        self.assertEqual(result.findings[1]["value"], "(decision 0.4(d))")

    def test_ai_provider_contacted_fails_even_when_listed(self) -> None:
        result = self.run_check({"ai-panel-idle": {
            "hosts": [self.host("claude.ai", "listed")],
            "details": {"chosen_provider": "claude"},
            "provider_hosts_contacted": ["claude.ai"]}}, passed=False)
        self.assertFalse(result.passed)
        self.assertIn("1 AI provider (claude.ai)", result.summary)
        self.assertEqual([f["where"] for f in result.findings], ["ai-panel-idle: claude.ai"])

    def test_ai_panel_idle_without_a_chosen_provider_fails(self) -> None:
        result = self.run_check({"ai-panel-idle": {
            "hosts": [], "details": {"chosen_provider": None},
            "provider_hosts_contacted": []}}, passed=False)
        self.assertFalse(result.passed)
        self.assertEqual([f["kind"] for f in result.findings], ["no chosen provider"])

    def test_a_run_without_a_report_is_an_error_not_a_pass(self) -> None:
        from unittest import mock
        run = mock.Mock(returncode=2, stdout="", stderr="docker: not found")
        with mock.patch.object(verify.subprocess, "run", return_value=run):
            with self.assertRaises(verify.VerifyError):
                verify.check_traffic("linux-dev", 1)



# A stand-in for the browser: writes the dump that FAKE_STATES describes to the
# file given by --vietbrowser-dump-security-features, as the real switch does.
FAKE_BROWSER = """#!/usr/bin/env python3
import json, os, sys
path = next(a.split("=", 1)[1] for a in sys.argv
            if a.startswith("--vietbrowser-dump-security-features="))
assert any(a.startswith("--user-data-dir=") for a in sys.argv)
open(path, "w").write(os.environ["FAKE_STATES"])
"""


class FeaturesCheckTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        work = Path(self.tmp.name)
        self.browser = work / "vietbrowser"
        self.browser.write_text(FAKE_BROWSER)
        self.browser.chmod(0o755)
        self.list = work / "list.json"
        self.list.write_text(json.dumps({"features": [
            {"name": "A", "vietbrowser": "on"}, {"name": "B", "vietbrowser": "off"},
            {"name": "W", "vietbrowser": "on"}]}))

    def tearDown(self) -> None:
        self.tmp.cleanup()
        os.environ.pop("FAKE_STATES", None)

    def run_check(self, a: bool, b: bool) -> verify.CheckResult:
        os.environ["FAKE_STATES"] = json.dumps({
            "platform": "linux", "not_in_this_build": ["W"],
            "features": [{"name": "A", "enabled": a}, {"name": "B", "enabled": b}]})
        return verify.check_features(self.browser, self.list)

    def test_matching_build_records_the_count(self) -> None:
        result = self.run_check(True, False)
        self.assertTrue(result.passed, result.findings)
        self.assertEqual(result.summary, "2 listed features checked on linux, all as listed; "
                                         "1 listed features not in this platform's build")

    def test_feature_marked_on_but_off_names_it(self) -> None:
        result = self.run_check(False, False)
        self.assertFalse(result.passed)
        self.assertEqual(result.findings, [{"kind": "listed as on but off in the build",
                                            "where": "A", "value": ""}])

    def test_browser_that_writes_nothing(self) -> None:
        self.browser.write_text("#!/bin/sh\nexit 3\n")
        with self.assertRaisesRegex(verify.VerifyError, "wrote no feature states"):
            verify.check_features(self.browser, self.list)


class ProgramCheckTest(unittest.TestCase):
    """verify.py program (rebrand-addresses-and-program-name task 4.1, design D6)."""

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.out = Path(self.tmp.name) / "out"
        self.out.mkdir()

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def linux_build(self, answer: str = "VietBrowser 156.0.8078.149", code: int = 0) -> Path:
        (self.out / "args.gn").write_text('is_debug = false\n')
        program = self.out / "vietbrowser"
        program.write_text(f"#!/bin/sh\necho '{answer}'\nexit {code}\n")
        program.chmod(0o755)
        return program

    def windows_build(self) -> Path:
        (self.out / "args.gn").write_text('target_os = "win"\nis_debug = false\n')
        program = self.out / "vietbrowser.exe"
        program.write_bytes(b"MZ")
        return program

    def test_linux_program_passes(self) -> None:
        self.linux_build()
        result = verify.check_program(self.out, Path(self.tmp.name))
        self.assertTrue(result.passed, result.findings)
        self.assertEqual(result.summary, "linux: vietbrowser, --version: VietBrowser 156.0.8078.149")

    def test_chromium_program_left_by_an_earlier_build_fails(self) -> None:
        self.linux_build()
        (self.out / "chrome").write_text("old")
        result = verify.check_program(self.out, Path(self.tmp.name))
        self.assertFalse(result.passed)
        self.assertEqual([f["kind"] for f in result.findings], ["Chromium's program file"])

    def test_missing_program_fails(self) -> None:
        (self.out / "args.gn").write_text("")
        result = verify.check_program(self.out, Path(self.tmp.name))
        self.assertFalse(result.passed)
        self.assertEqual(result.summary, "linux: no vietbrowser")

    def test_program_that_does_not_answer_as_vietbrowser_fails(self) -> None:
        self.linux_build(answer="Chromium 156.0.8078.149")
        result = verify.check_program(self.out, Path(self.tmp.name))
        self.assertFalse(result.passed)
        self.assertEqual(result.findings[0]["kind"], "--version")
        self.linux_build(code=1)
        self.assertFalse(verify.check_program(self.out, Path(self.tmp.name)).passed)

    def test_windows_program_and_its_version_resource(self) -> None:
        self.windows_build()
        good = {"OriginalFilename": "vietbrowser.exe", "FileDescription": "VietBrowser",
                "ProductName": "VietBrowser", "InternalName": "chrome_exe"}
        result = verify.check_program(self.out, Path(self.tmp.name), lambda exe, _: good)
        self.assertTrue(result.passed, result.findings)
        self.assertEqual(result.summary, "win: vietbrowser.exe, original file name vietbrowser.exe")
        old = {**good, "OriginalFilename": "chrome.exe", "ProductName": "Chromium"}
        result = verify.check_program(self.out, Path(self.tmp.name), lambda exe, _: old)
        self.assertFalse(result.passed)
        self.assertEqual(result.findings, [
            {"kind": "version resource OriginalFilename", "where": str(self.out / "vietbrowser.exe"),
             "value": "chrome.exe, not vietbrowser.exe"},
            {"kind": "version resource ProductName", "where": str(self.out / "vietbrowser.exe"),
             "value": "Chromium, not VietBrowser"}])
        (self.out / "chrome.exe").write_bytes(b"MZ")
        result = verify.check_program(self.out, Path(self.tmp.name), lambda exe, _: good)
        self.assertFalse(result.passed)

    def test_not_a_build_folder(self) -> None:
        with self.assertRaisesRegex(verify.VerifyError, "not a build folder"):
            verify.check_program(self.out, Path(self.tmp.name))

    @unittest.skipUnless((CHECKOUT / "out" / "win-dev" / "vietbrowser.exe").is_file()
                         and (CHECKOUT / "third_party" / "pefile_py3").is_dir(),
                         "needs the Windows build's vietbrowser.exe")
    def test_windows_build_version_resource(self) -> None:
        strings = verify.version_strings(CHECKOUT / "out" / "win-dev" / "vietbrowser.exe", CHECKOUT)
        self.assertEqual({k: strings.get(k) for k in verify.WINDOWS_VERSION_STRINGS},
                         verify.WINDOWS_VERSION_STRINGS)


if __name__ == "__main__":
    unittest.main()


class AgentCheckTest(unittest.TestCase):
    """verify.py agent (add-ai-agent task 1.1)."""

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.out = Path(self.tmp.name) / "out"
        (self.out / "gen" / "vietbrowser" / "common").mkdir(parents=True)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def write_flags(self, release: int, in_release: int | None) -> None:
        lines = ['#define BUILDFLAG_INTERNAL_VIETBROWSER_VERSION() ("0.1.0")',
                 f"#define BUILDFLAG_INTERNAL_VIETBROWSER_RELEASE_BUILD() ({release})"]
        if in_release is not None:
            lines.append(f"#define BUILDFLAG_INTERNAL_VIETBROWSER_AI_AGENT_IN_RELEASE() ({in_release})")
        (self.out / "gen" / "vietbrowser" / "common" / "buildflags.h").write_text("\n".join(lines) + "\n")

    def test_development_build_has_it_on(self) -> None:
        self.write_flags(0, 0)
        result = verify.check_agent(self.out)
        self.assertTrue(result.passed, result.findings)
        self.assertEqual(result.summary, "development build, the AI agent feature is on by default")

    def test_release_build_leaves_it_off(self) -> None:
        # covers: ai-agent/development-builds-first#release-build
        self.write_flags(1, 0)
        result = verify.check_agent(self.out)
        self.assertTrue(result.passed, result.findings)
        self.assertEqual(result.summary, "release build, the AI agent feature is off by default")

    def test_release_build_that_turns_it_on_fails(self) -> None:
        # covers: ai-agent/development-builds-first#release-build
        self.write_flags(1, 1)
        result = verify.check_agent(self.out)
        self.assertFalse(result.passed)
        self.assertEqual(result.findings, [{
            "kind": "on in a release build", "where": "vietbrowser_ai_agent_in_release",
            "value": "waits for the owner's answer to Q1 (add-ai-agent design D10)"}])

    def test_command_line_fails_on_the_test_configuration(self) -> None:
        self.write_flags(1, 1)
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = verify.main(["agent", "--out", str(self.out)])
        self.assertEqual(code, 1)
        self.assertIn("FAIL  agent: release build, the AI agent feature is on by default",
                      output.getvalue())

    def test_flag_missing_fails(self) -> None:
        self.write_flags(1, None)
        result = verify.check_agent(self.out)
        self.assertFalse(result.passed)
        self.assertEqual(result.findings[0]["kind"], "flag missing")

    def test_default_changed_in_the_source_fails(self) -> None:
        self.write_flags(0, 0)
        features_h = Path(self.tmp.name) / "features.h"
        features_h.write_text("inline constexpr bool kAiAgentEnabledByDefault = true;\n")
        result = verify.check_agent(self.out, features_h)
        self.assertFalse(result.passed)
        self.assertEqual(result.findings[0]["kind"], "default no longer from the build flags")

    def test_no_build_flags(self) -> None:
        with self.assertRaisesRegex(verify.VerifyError, "build //vietbrowser/common:buildflags"):
            verify.check_agent(self.out)


class BrandCheckTest(unittest.TestCase):
    """verify.py brand (add-vietsoft-visual-identity task 1.4), with a fake
    checkout and build output made from this repository's generated icons."""

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        work = Path(self.tmp.name)
        self.checkout, self.out = work / "src", work / "src" / "out" / "linux-dev"
        for rel, in_checkout in verify.brand.checkout_copies():
            target = self.checkout / in_checkout
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes((verify.REPO / rel).read_bytes())
        self.out.mkdir(parents=True)
        for name, rel in verify.OUT_DIR_ICONS.items():
            (self.out / name).write_bytes((verify.REPO / rel).read_bytes())

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def run_check(self) -> verify.CheckResult:
        return verify.check_brand(self.out, self.checkout)

    def test_matching_build(self) -> None:
        result = self.run_check()
        self.assertTrue(result.passed, result.findings)
        self.assertEqual(result.summary, "102 brand files match the design source; "
                                         "55 copies in the checkout and the build output compared")

    def test_icon_different_in_the_checkout(self) -> None:
        copy = self.checkout / "chrome/app/theme/vietbrowser/linux/product_logo_64.png"
        copy.write_bytes(b"old placeholder")
        result = self.run_check()
        self.assertFalse(result.passed)
        self.assertEqual(result.findings, [{"kind": "differs from the generated file (run apply.py)",
                                            "where": str(copy), "value": ""}])

    def test_icon_missing_from_the_build_output(self) -> None:
        (self.out / "product_logo_48.png").unlink()
        result = self.run_check()
        self.assertFalse(result.passed)
        self.assertEqual(result.findings[0]["kind"], "not in the build output")
        self.assertTrue(result.findings[0]["where"].endswith("product_logo_48.png"))

    def test_frame_icon_edited_in_the_checkout(self) -> None:
        """covers: browser-frame/recorded-icon-sources#generated-file-differs-from-its-source"""
        copy = self.checkout / "components/vector_icons/back_arrow_chrome_refresh_old.icon"
        copy.write_text(copy.read_text() + "LINE_TO, 1, 1,\n")
        result = self.run_check()
        self.assertFalse(result.passed)
        self.assertEqual(result.findings, [{"kind": "differs from the generated file (run apply.py)",
                                            "where": str(copy), "value": ""}])

    def test_icon_missing_from_the_checkout(self) -> None:
        (self.checkout / "components/vector_icons/vietbrowser/product.icon").unlink()
        result = self.run_check()
        self.assertFalse(result.passed)
        self.assertEqual(result.findings[0]["kind"], "not in the checkout (run apply.py)")

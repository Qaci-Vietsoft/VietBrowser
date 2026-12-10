"""Tests for fork/scripts/security_features.py (add-scam-and-login-protection,
task 2.1), on fixture configurations.

Run: python3 -m unittest discover -s fork/scripts/tests
"""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import security_features as sf  # noqa: E402

FEATURES_CC = """
BASE_FEATURE(kHashPrefixRealTimeLookups,
             "SafeBrowsingHashPrefixRealTimeLookups",
             base::FEATURE_ENABLED_BY_DEFAULT);

BASE_FEATURE(kSuspiciousSiteWarnings, base::FEATURE_DISABLED_BY_DEFAULT);

#if BUILDFLAG(IS_WIN)
BASE_FEATURE(kPlatformThing, base::FEATURE_ENABLED_BY_DEFAULT);
#else
BASE_FEATURE(kPlatformThing, base::FEATURE_DISABLED_BY_DEFAULT);
#endif
BASE_FEATURE(kComputed, kComputedDefault);

#if BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
BASE_FEATURE(kBranchClosed,
#if BUILDFLAG(IS_MAC)
             base::FEATURE_ENABLED_BY_DEFAULT);
#else
             base::FEATURE_DISABLED_BY_DEFAULT);
#endif
#endif  // BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)

BASE_FEATURE(kAfterBranch, base::FEATURE_ENABLED_BY_DEFAULT);
"""
FEATURES_H = "".join(f"BASE_DECLARE_FEATURE({s});\n" for s in (
    "kHashPrefixRealTimeLookups", "kSuspiciousSiteWarnings", "kPlatformThing", "kComputed",
    "kBranchClosed", "kAfterBranch"))
OTHER_CC = "BASE_FEATURE(kTabStripColors, base::FEATURE_ENABLED_BY_DEFAULT);\n"
RULES = {"directories": ["components/safe_browsing"], "platforms": ["windows", "mac", "linux"],
         "name_patterns": ["SafeBrowsing", "HttpsFirst"], "not_security_patterns": ["^IPH_"]}


def study(platforms, *features):
    return [{"platforms": platforms,
             "experiments": [{"name": "Enabled", "enable_features": list(features)}]}]


class SecurityFeaturesTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.src = Path(self.tmp.name) / "src"
        common = self.src / "components/safe_browsing/core/common"
        common.mkdir(parents=True)
        (common / "features.cc").write_text(FEATURES_CC)
        (common / "features.h").write_text(FEATURES_H)
        ui = self.src / "chrome/browser/ui"
        ui.mkdir(parents=True)
        (ui / "ui_features.cc").write_text(OTHER_CC)
        (self.src / "chrome").mkdir(exist_ok=True)
        (self.src / "chrome/VERSION").write_text("MAJOR=156\nMINOR=0\nBUILD=7000\nPATCH=1\n")
        self.config = {
            "SuspiciousSiteWarnings": study(["linux", "mac", "windows"],
                                            "SuspiciousSiteWarnings"),
            "HttpsFirstBalancedModeAutoEnableDesktop": study(["windows", "mac"],
                                                             "SomeHttpsFeature"),
            "TabStripColors": study(["linux"], "TabStripColors"),
            "SafeBrowsingAndroidOnly": study(["android"], "SuspiciousSiteWarnings"),
        }
        self.rules_path = Path(self.tmp.name) / "rules.json"
        self.rules_path.write_text(json.dumps(RULES))
        self.list_path = Path(self.tmp.name) / "list.json"
        self.generated = Path(self.tmp.name) / "security_feature_list.cc"

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def write_config(self) -> None:
        path = self.src / sf.TESTING_CONFIG
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(self.config))

    def write_list(self, features=(), studies=()) -> None:
        self.list_path.write_text(json.dumps({"features": list(features),
                                              "studies": list(studies)}))

    def args(self, command: str) -> list[str]:
        return [command, "--src", str(self.src), "--rules", str(self.rules_path),
                "--list", str(self.list_path), "--generated", str(self.generated)]

    def run_check(self, generate_first: bool = True) -> tuple[int, dict]:
        self.write_config()
        report = sf.compare(self.src, sf.Rules.load(self.rules_path),
                            sf.load_list(self.list_path))
        if generate_first:
            self.assertEqual(sf.main(self.args("generate")), 0)
        return sf.main(self.args("check")), report

    def entry(self, name, default) -> dict:
        return {"name": name, "chromium_default": default, "vietbrowser": "off",
                "reason": "r", "reviewer": "x", "date": "2026-12-10"}

    def test_reads_both_declaration_forms_and_platform_defaults(self) -> None:
        features = {f.name: f for f in sf.parse_features(FEATURES_CC, "f.cc")}
        self.assertEqual(features["SafeBrowsingHashPrefixRealTimeLookups"].default, "enabled")
        self.assertEqual(features["SafeBrowsingHashPrefixRealTimeLookups"].symbol,
                         "kHashPrefixRealTimeLookups")
        self.assertEqual(features["SuspiciousSiteWarnings"].default, "disabled")
        self.assertEqual(features["Computed"].default, "kComputedDefault")
        # ');' inside each branch: the default keeps both branches, and the
        # declaration after it is still read.
        self.assertEqual(features["BranchClosed"].default,
                         "#if BUILDFLAG(IS_MAC) base::FEATURE_ENABLED_BY_DEFAULT "
                         "#else base::FEATURE_DISABLED_BY_DEFAULT #endif")
        self.assertEqual(features["AfterBranch"].default, "enabled")
        self.write_config()
        read = sf.read_features(self.src, sf.Rules.load(self.rules_path))
        self.assertEqual(read["PlatformThing"].default, "conditional: enabled / disabled")
        self.assertTrue(read["PlatformThing"].security)
        self.assertFalse(read["TabStripColors"].security)

    # covers: security-feature-parity/new-security-studies-classified-on-each-chromium-update#unclassified-study-after-an-update
    def test_unclassified_study_after_an_update(self) -> None:
        self.write_list(features=[
            self.entry("SuspiciousSiteWarnings", "disabled")])
        code, report = self.run_check()
        self.assertEqual(code, 1)
        names = [s["study"] for s in report["unclassified_studies"]]
        self.assertEqual(names, ["HttpsFirstBalancedModeAutoEnableDesktop"])
        self.assertNotIn("TabStripColors", names)            # not security-related
        self.assertNotIn("SafeBrowsingAndroidOnly", names)   # not a desktop study

    def test_study_covered_by_name_or_by_its_features_passes(self) -> None:
        self.write_list(
            features=[self.entry("SuspiciousSiteWarnings", "disabled"),
                      self.entry("SafeBrowsingHashPrefixRealTimeLookups", "enabled"),
                      self.entry("PlatformThing", "conditional: enabled / disabled")],
            studies=[{"name": "HttpsFirstBalancedModeAutoEnableDesktop",
                      "security_related": True, "reason": "r", "reviewer": "x",
                      "date": "2026-12-10"}])
        code, report = self.run_check()
        self.assertEqual(code, 0, report)
        self.assertEqual(report["unclassified_studies"], [])
        self.assertEqual(report["changed_defaults"], [])

    # covers: security-feature-parity/new-security-studies-classified-on-each-chromium-update#default-changed-upstream
    def test_default_changed_upstream(self) -> None:
        self.write_list(
            features=[self.entry("SuspiciousSiteWarnings", "enabled"),  # was enabled
                      self.entry("RemovedFeature", "disabled")],
            studies=[{"name": "HttpsFirstBalancedModeAutoEnableDesktop",
                      "security_related": True, "reason": "r", "reviewer": "x",
                      "date": "2026-12-10"}])
        code, report = self.run_check(generate_first=False)
        self.assertEqual(code, 1)
        changed = {c["feature"]: c for c in report["changed_defaults"]}
        self.assertEqual(changed["SuspiciousSiteWarnings"]["default"], "disabled")
        self.assertEqual(changed["SuspiciousSiteWarnings"]["problem"],
                         "Chromium default changed")
        self.assertEqual(changed["RemovedFeature"]["problem"], "no longer declared")

    # covers: security-feature-parity/reviewed-list-of-security-features#list-entries-complete
    def test_list_entries_complete(self) -> None:
        covered = {"name": "HttpsFirstBalancedModeAutoEnableDesktop", "security_related": True,
                   "reason": "r", "reviewer": "x", "date": "2026-12-10"}
        good = self.entry("SuspiciousSiteWarnings", "disabled")
        self.write_list(features=[good], studies=[covered])
        code, _ = self.run_check()
        self.assertEqual(code, 0)
        self.assertEqual(sf.incomplete_entries(sf.load_list(self.list_path)), [])

        no_reviewer = dict(good, reviewer="")
        no_reason = {k: v for k, v in good.items() if k != "reason"}
        bad_setting = dict(good, name="B", vietbrowser="maybe")
        bad_date = dict(good, name="C", date="10/12/2026")
        bad_study = {k: v for k, v in covered.items() if k != "security_related"}
        self.write_list(features=[no_reviewer, bad_setting, bad_date],
                        studies=[covered, dict(bad_study, name="Other")])
        code, _ = self.run_check(generate_first=False)
        self.assertEqual(code, 1)
        problems = {(p["entry"], p["problem"])
                    for p in sf.incomplete_entries(sf.load_list(self.list_path))}
        self.assertEqual(problems, {
            ("SuspiciousSiteWarnings", "missing or invalid: reviewer"),
            ("B", "missing or invalid: vietbrowser (on or off, or one of them for each of "
                  "windows, mac, linux)"),
            ("C", "missing or invalid: date (YYYY-MM-DD)"),
            ("Other", "missing or invalid: security_related (true or false)"),
        })
        self.write_list(features=[no_reason, good], studies=[covered])
        problems = sf.incomplete_entries(sf.load_list(self.list_path))
        self.assertEqual([p["problem"] for p in problems],
                         ["missing or invalid: reason", "listed twice"])

    def test_per_platform_setting_is_complete_only_with_every_platform(self) -> None:
        self.assertTrue(sf.setting_valid({"windows": "on", "mac": "on", "linux": "off"}))
        self.assertFalse(sf.setting_valid({"windows": "on", "mac": "on"}))
        self.assertFalse(sf.setting_valid({"windows": "on", "mac": "on", "linux": "maybe"}))

    def full_list(self) -> None:
        self.write_list(
            features=[dict(self.entry("SafeBrowsingHashPrefixRealTimeLookups", "enabled")),
                      dict(self.entry("SuspiciousSiteWarnings", "disabled"), vietbrowser="on"),
                      dict(self.entry("PlatformThing", "conditional: enabled / disabled"),
                           vietbrowser={"windows": "on", "mac": "off", "linux": "off"}),
                      self.entry("BranchClosed", "#if BUILDFLAG(IS_MAC) "
                                 "base::FEATURE_ENABLED_BY_DEFAULT #else "
                                 "base::FEATURE_DISABLED_BY_DEFAULT #endif")],
            studies=[{"name": "HttpsFirstBalancedModeAutoEnableDesktop",
                      "security_related": True, "reason": "r", "reviewer": "x",
                      "date": "2026-12-10"}])

    def test_generate_compiled_list(self) -> None:
        self.full_list()
        self.write_config()
        text = sf.generate(self.src, sf.Rules.load(self.rules_path),
                           sf.load_list(self.list_path))
        # Always built: declared and listed with its setting.
        self.assertIn("BASE_DECLARE_FEATURE(kHashPrefixRealTimeLookups);\n", text)
        self.assertIn("      {kHashPrefixRealTimeLookups, SecurityFeatureSetting::kOff},", text)
        self.assertIn("      {kSuspiciousSiteWarnings, SecurityFeatureSetting::kOn},", text)
        # Defined in an #if branch and its #else: always built, one setting per platform.
        self.assertIn("BASE_DECLARE_FEATURE(kPlatformThing);\n", text)
        self.assertIn("{kPlatformThing, PlatformSetting(/*windows=*/SecurityFeatureSetting::kOn, "
                      "/*mac=*/SecurityFeatureSetting::kOff, "
                      "/*linux=*/SecurityFeatureSetting::kOff)},", text)
        # Built on some platforms only: under its condition, and named as not
        # in the build elsewhere.
        condition = "(BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX))"
        self.assertIn(f"#if {condition}\nBASE_DECLARE_FEATURE(kBranchClosed);\n#endif", text)
        self.assertIn(f'#if !{condition}\n      "BranchClosed",\n#endif', text)
        self.assertNotIn("kAfterBranch", text)                 # not listed

    def test_generate_refuses_what_it_cannot_compile(self) -> None:
        self.full_list()
        self.write_config()
        common = self.src / "components/safe_browsing/core/common"
        (common / "features.h").write_text(FEATURES_H.replace(
            "BASE_DECLARE_FEATURE(kSuspiciousSiteWarnings);\n", ""))
        with self.assertRaisesRegex(sf.FeatureError, "SuspiciousSiteWarnings.*internal linkage"):
            sf.generate(self.src, sf.Rules.load(self.rules_path), sf.load_list(self.list_path))
        (common / "features.h").write_text(FEATURES_H)
        (common / "features.cc").write_text(FEATURES_CC.replace(
            "BASE_FEATURE(kSuspiciousSiteWarnings",
            "#if BUILDFLAG(ENABLE_SOMETHING)\nBASE_FEATURE(kSuspiciousSiteWarnings", 1).replace(
            "FEATURE_DISABLED_BY_DEFAULT);\n", "FEATURE_DISABLED_BY_DEFAULT);\n#endif\n", 1))
        with self.assertRaisesRegex(sf.FeatureError, "not a platform build flag"):
            sf.generate(self.src, sf.Rules.load(self.rules_path), sf.load_list(self.list_path))

    def test_path_condition_for_platform_only_files(self) -> None:
        win = self.src / "components/safe_browsing/win"
        win.mkdir(parents=True)
        (win / "win_features.cc").write_text(
            "BASE_FEATURE(kWindowsThing, base::FEATURE_ENABLED_BY_DEFAULT);\n")
        (win / "win_features.h").write_text("BASE_DECLARE_FEATURE(kWindowsThing);\n")
        found = sf.find_definitions(self.src, sf.Rules.load(self.rules_path), {"WindowsThing"})
        self.assertEqual(found["WindowsThing"][0].condition, "BUILDFLAG(IS_WIN)")

    def test_check_fails_when_the_compiled_list_is_out_of_date(self) -> None:
        self.full_list()
        code, _ = self.run_check(generate_first=False)        # never generated
        self.assertEqual(code, 1)
        code, _ = self.run_check()
        self.assertEqual(code, 0)
        listed = json.loads(self.list_path.read_text())
        listed["features"][0]["vietbrowser"] = "on"           # list changed, file not
        self.list_path.write_text(json.dumps(listed))
        code, _ = self.run_check(generate_first=False)
        self.assertEqual(code, 1)

    # --- compare_dump: the built browser's states against the list ---

    def dump(self, platform="linux", **states) -> dict:
        features = [{"name": n, "enabled": on, "default_enabled": on, "from_command_line": False}
                    for n, on in states.items()]
        return {"platform": platform, "features": features, "not_in_this_build": ["BranchClosed"]}

    # covers: security-feature-parity/listed-features-hold-in-the-release-build#matching-build
    def test_matching_build(self) -> None:
        self.full_list()
        result = sf.compare_dump(sf.load_list(self.list_path), self.dump(
            SafeBrowsingHashPrefixRealTimeLookups=False, SuspiciousSiteWarnings=True,
            PlatformThing=False))
        self.assertTrue(result["passed"], result["findings"])
        self.assertEqual((result["checked"], result["not_in_this_build"]), (3, 1))
        # The per-platform setting: on on Windows.
        result = sf.compare_dump(sf.load_list(self.list_path), self.dump(
            "windows", SafeBrowsingHashPrefixRealTimeLookups=False,
            SuspiciousSiteWarnings=True, PlatformThing=True))
        self.assertTrue(result["passed"], result["findings"])

    # covers: security-feature-parity/listed-features-hold-in-the-release-build#feature-marked-on-but-off-in-the-build
    def test_feature_marked_on_but_off_in_the_build(self) -> None:
        self.full_list()
        result = sf.compare_dump(sf.load_list(self.list_path), self.dump(
            SafeBrowsingHashPrefixRealTimeLookups=False, SuspiciousSiteWarnings=False,
            PlatformThing=False))
        self.assertFalse(result["passed"])
        self.assertEqual(result["findings"], [{"feature": "SuspiciousSiteWarnings",
                                               "problem": "listed as on but off in the build"}])

    def test_dump_that_does_not_cover_the_list(self) -> None:
        self.full_list()
        dump = self.dump(SafeBrowsingHashPrefixRealTimeLookups=False, Unlisted=True,
                         PlatformThing=False)
        dump["features"][0]["from_command_line"] = True
        dump["features"][2]["field_trial"] = "Study"
        problems = {(f["feature"], f["problem"].split(" (")[0])
                    for f in sf.compare_dump(sf.load_list(self.list_path), dump)["findings"]}
        self.assertEqual(problems, {
            ("SafeBrowsingHashPrefixRealTimeLookups", "set by a command-line switch"),
            ("Unlisted", "in the build but not in the list"),
            ("PlatformThing", "set by the field trial Study"),
            ("SuspiciousSiteWarnings", "in the list but not in the build"),
        })
        with self.assertRaises(sf.FeatureError):
            sf.compare_dump(sf.load_list(self.list_path), {"platform": "beos"})

    def test_candidates_list_without_a_list_file(self) -> None:
        self.write_config()
        out = Path(self.tmp.name) / "candidates.json"
        self.assertEqual(sf.main(["candidates", "--src", str(self.src), "--rules",
                                  str(self.rules_path), "--list", str(self.list_path),
                                  "--out", str(out)]), 0)
        data = json.loads(out.read_text())
        self.assertEqual(data["list"], "missing")
        self.assertEqual(data["chromium_version"], "156.0.7000.1")
        self.assertEqual(sorted(s["name"] for s in data["studies"]),
                         ["HttpsFirstBalancedModeAutoEnableDesktop", "SuspiciousSiteWarnings"])
        self.assertTrue(all(not f["listed"] for f in data["features"]))

    def test_no_testing_config_cannot_run(self) -> None:
        self.assertEqual(sf.main(self.args("check")), 2)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Security feature parity: the update check (add-scam-and-login-protection,
task 2.1, design D6; spec security-feature-parity, "New security studies
classified on each Chromium update").

Chrome turns on many security features through field trials, which a fork
does not receive. This script finds, in a Chromium checkout, the
security-related field-trial studies (testing/variations/
fieldtrial_testing_config.json) and the security-related features with their
defaults (BASE_FEATURE declarations), using the rules in
fork/security-study-rules.json, and compares them with the reviewed list,
fork/security-features.json (task 2.2).

  security_features.py candidates [--src DIR] [--out FILE]
      every security-related study and feature, marked covered or not by the
      list: the input to the review of task 2.2
  security_features.py check [--src DIR]
      fails (exit 1) and names each security-related study the list does not
      cover, each listed feature whose Chromium default is no longer the one
      recorded in the list, each incomplete list entry, and fails when the
      compiled list (below) is out of date
  security_features.py generate [--src DIR]
      writes the compiled list, fork/src/vietbrowser/browser/services/
      security_feature_list.cc (task 2.3): a declaration of each listed
      feature, under the platform conditions of its definition, and its
      setting. The browser overrides a feature only where the setting differs
      from Chromium's compiled-in default (security_features.cc), and
      --vietbrowser-dump-security-features writes the states that verify.py
      features compares with the list (compare_dump below).

A study is covered when the list names it (under "studies", reviewed as
security-related or not), or when every feature it turns on or off is in the
list. A study runs on VietBrowser's desktop platforms only if its
configuration lists one of the rules' platforms.

The list's format (written in task 2.2):
  {"features": [{"name": "SafeBrowsingHashPrefixRealTimeLookups",
                 "symbol": "kHashPrefixRealTimeLookups", "file": "...",
                 "chromium_default": "enabled" | "disabled" | "<expression>",
                 "chrome": "...", "evidence": "...",
                 "vietbrowser": "on" | "off"
                                | {"windows": ..., "mac": ..., "linux": ...},
                 "reason": "...", "reviewer": "...", "date": "2026-12-10"}],
   "studies": [{"name": "...", "security_related": true | false,
                "reason": "...", "reviewer": "...", "date": "..."}]}

Exit status: 0 when the check passes (or the candidate list was written), 1
when it fails, 2 when it could not run.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
from dataclasses import asdict, dataclass, field
from pathlib import Path

FORK = Path(__file__).resolve().parents[1]
RULES = FORK / "security-study-rules.json"
LIST = FORK / "security-features.json"
TESTING_CONFIG = Path("testing/variations/fieldtrial_testing_config.json")
SKIP_DIRS = {"test", "tests", "testing", "fuzzers", "out", ".git", "third_party"}

FEATURE_RE = re.compile(
    r'BASE_FEATURE\(\s*(k\w+)\s*,\s*(?:"([^"]+)"\s*,\s*)?(.*?)\)\s*;', re.S)
DEFAULTS = {"base::FEATURE_ENABLED_BY_DEFAULT": "enabled",
            "base::FEATURE_DISABLED_BY_DEFAULT": "disabled",
            "FEATURE_ENABLED_BY_DEFAULT": "enabled",
            "FEATURE_DISABLED_BY_DEFAULT": "disabled"}


class FeatureError(Exception):
    pass


@dataclass
class Feature:
    name: str
    symbol: str
    file: str
    default: str            # enabled, disabled, or the expression as written
    security: bool = False
    why: list[str] = field(default_factory=list)


@dataclass
class Study:
    name: str
    platforms: list[str]
    features: list[str]
    security: bool = False
    why: list[str] = field(default_factory=list)


@dataclass
class Rules:
    directories: list[str]
    patterns: list[re.Pattern]
    not_patterns: list[re.Pattern]
    platforms: set[str]

    @classmethod
    def load(cls, path: Path) -> "Rules":
        data = json.loads(path.read_text())
        try:
            return cls([d.rstrip("/") for d in data["directories"]],
                       [re.compile(p) for p in data["name_patterns"]],
                       [re.compile(p) for p in data.get("not_security_patterns", [])],
                       set(data["platforms"]))
        except (KeyError, re.error) as error:
            raise FeatureError(f"{path}: {error}") from error

    def name_match(self, name: str) -> str | None:
        if any(p.search(name) for p in self.not_patterns):
            return None
        return next((p.pattern for p in self.patterns if p.search(name)), None)

    def in_directory(self, path: str) -> str | None:
        return next((d for d in self.directories
                     if path == d or path.startswith(d + "/")), None)


# --- Reading the checkout -------------------------------------------------------

def feature_default(expression: str) -> str:
    expression = " ".join(expression.split())
    return DEFAULTS.get(expression, expression)


def conditional_default(text: str, start: int, default: str) -> str:
    """A declaration that closes with ');' inside each preprocessor branch
    (BASE_FEATURE(kX,\\n#if A\\n ENABLED);\\n#else\\n DISABLED);\\n#endif) matches
    FEATURE_RE only up to the first ');'. Read on to the #endif that closes
    the open #if, so the default records every branch."""
    def directives(part: str):
        return re.finditer(r"^[ \t]*#[ \t]*(if(?:n?def)?|endif)\b", part, re.M)

    if sum(1 if d.group(1) != "endif" else -1 for d in directives(default)) <= 0:
        return default
    depth = 0
    for directive in directives(text[start:]):
        depth += 1 if directive.group(1) != "endif" else -1
        if depth == 0:
            block = text[start:start + directive.start()] + "#endif"
            return block.replace(");", " ")
    return default


def parse_features(text: str, path: str) -> list[Feature]:
    features = []
    for match in FEATURE_RE.finditer(text):
        symbol, name, default = match.groups()
        default = conditional_default(text, match.start(3), default)
        features.append(Feature(name or symbol[1:], symbol, path, feature_default(default)))
    return features


def source_files(src: Path, rules: Rules):
    """C++ files that may declare features: every .cc under the security
    directories, and the features files elsewhere (for name patterns)."""
    for top, dirs, files in os.walk(src):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS and not d.startswith(".")]
        rel_top = os.path.relpath(top, src)
        for name in files:
            if not (name.endswith(".cc") or name.endswith(".mm")):
                continue
            rel = os.path.normpath(os.path.join(rel_top, name))
            if "unittest" in name or "browsertest" in name or name.endswith("_test.cc"):
                continue
            if rules.in_directory(rel) or "feature" in name:
                yield rel


def read_features(src: Path, rules: Rules) -> dict[str, Feature]:
    """Every declared feature in the files read, by name. A feature declared
    more than once (for example per platform) gets a combined default."""
    found: dict[str, Feature] = {}
    for rel in source_files(src, rules):
        try:
            text = (src / rel).read_text(errors="replace")
        except OSError:
            continue
        if "BASE_FEATURE" not in text:
            continue
        for feature in parse_features(text, rel):
            directory = rules.in_directory(rel)
            pattern = rules.name_match(feature.name)
            if directory:
                feature.why.append(f"declared in {directory}")
            if pattern:
                feature.why.append(f"name matches {pattern}")
            feature.security = bool(feature.why)
            old = found.get(feature.name)
            if old and old.default != feature.default:
                old.default = f"conditional: {old.default} / {feature.default}"
                old.security = old.security or feature.security
                old.why += [w for w in feature.why if w not in old.why]
            elif not old:
                found[feature.name] = feature
    return found


def read_studies(config: Path, features: dict[str, Feature], rules: Rules) -> list[Study]:
    data = json.loads(config.read_text())
    studies = []
    for name, configs in sorted(data.items()):
        platforms = sorted({p for c in configs for p in c.get("platforms", [])})
        names = sorted({f for c in configs for e in c.get("experiments", [])
                        for f in e.get("enable_features", []) + e.get("disable_features", [])})
        study = Study(name, platforms, names)
        if not set(platforms) & rules.platforms:
            continue
        pattern = rules.name_match(name)
        if pattern:
            study.why.append(f"name matches {pattern}")
        for feature_name in names:
            feature = features.get(feature_name)
            if feature and feature.security:
                study.why.append(f"changes {feature_name} ({feature.why[0]})")
            elif not feature and rules.name_match(feature_name):
                study.why.append(f"changes {feature_name} (name matches "
                                 f"{rules.name_match(feature_name)})")
        study.security = bool(study.why)
        studies.append(study)
    return studies


def chromium_version(src: Path) -> str | None:
    path = src / "chrome" / "VERSION"
    if not path.is_file():
        return None
    parts = dict(line.split("=", 1) for line in path.read_text().split() if "=" in line)
    return ".".join(parts.get(k, "?") for k in ("MAJOR", "MINOR", "BUILD", "PATCH"))


def load_list(path: Path) -> dict:
    if not path.is_file():
        return {"features": [], "studies": [], "missing": True}
    data = json.loads(path.read_text())
    data.setdefault("features", [])
    data.setdefault("studies", [])
    return data


DATE_RE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
FEATURE_FIELDS = ("name", "chromium_default", "reason", "reviewer", "date")
STUDY_FIELDS = ("name", "reason", "reviewer", "date")
# The platforms a per-platform setting names: the release platforms and the
# development platform (platform-support spec).
PLATFORMS = ("windows", "mac", "linux")
SETTINGS = ("on", "off")


def setting_valid(value) -> bool:
    """"on", "off", or one of them for each of PLATFORMS."""
    if isinstance(value, str):
        return value in SETTINGS
    return (isinstance(value, dict) and sorted(value) == sorted(PLATFORMS)
            and all(v in SETTINGS for v in value.values()))


def setting_on(value, platform: str) -> bool:
    return (value if isinstance(value, str) else value[platform]) == "on"


def incomplete_entries(listed: dict) -> list[dict]:
    """Spec security-feature-parity, 'List entries complete': every entry has a
    name, Chromium's default, VietBrowser's setting, a reason, a reviewer and a
    review date. Studies have no setting of their own; they record whether
    they are security-related instead."""
    problems = []

    def text(entry: dict, key: str) -> bool:
        return isinstance(entry.get(key), str) and entry[key].strip() != ""

    for kind, entries, fields in (("feature", listed["features"], FEATURE_FIELDS),
                                  ("study", listed["studies"], STUDY_FIELDS)):
        seen: set[str] = set()
        for index, entry in enumerate(entries):
            label = entry.get("name") if isinstance(entry, dict) else None
            label = label or f"#{index}"
            if not isinstance(entry, dict):
                problems.append({"kind": kind, "entry": label, "problem": "not an object"})
                continue
            missing = [key for key in fields if not text(entry, key)]
            if kind == "feature" and "vietbrowser" not in entry:
                missing.append("vietbrowser")
            elif kind == "feature" and not setting_valid(entry["vietbrowser"]):
                missing.append("vietbrowser (on or off, or one of them for each of "
                               + ", ".join(PLATFORMS) + ")")
            if kind == "study" and not isinstance(entry.get("security_related"), bool):
                missing.append("security_related (true or false)")
            if text(entry, "date") and not DATE_RE.match(entry["date"]):
                missing.append("date (YYYY-MM-DD)")
            if missing:
                problems.append({"kind": kind, "entry": label, "problem": "missing or invalid: "
                                 + ", ".join(missing)})
            if label in seen:
                problems.append({"kind": kind, "entry": label, "problem": "listed twice"})
            seen.add(label)
    return problems


# --- Comparing ------------------------------------------------------------------

def compare(src: Path, rules: Rules, listed: dict) -> dict:
    config = src / TESTING_CONFIG
    if not config.is_file():
        raise FeatureError(f"no {TESTING_CONFIG} in {src}")
    features = read_features(src, rules)
    studies = read_studies(config, features, rules)
    listed_features = {f["name"]: f for f in listed["features"]}
    listed_studies = {s["name"] for s in listed["studies"]}

    unclassified = []
    for study in studies:
        if not study.security or study.name in listed_studies:
            continue
        uncovered = [f for f in study.features if f not in listed_features]
        if uncovered or not study.features:
            unclassified.append({"study": study.name, "platforms": study.platforms,
                                 "why": study.why, "features_not_listed": uncovered})
    changed = []
    for name, entry in sorted(listed_features.items()):
        feature = features.get(name)
        if feature is None:
            changed.append({"feature": name, "listed_default": entry.get("chromium_default"),
                            "default": None, "problem": "no longer declared"})
        elif entry.get("chromium_default") != feature.default:
            changed.append({"feature": name, "listed_default": entry.get("chromium_default"),
                            "default": feature.default, "file": feature.file,
                            "problem": "Chromium default changed"})
    security_features = {n: f for n, f in features.items() if f.security}
    unlisted_features = sorted(n for n in security_features if n not in listed_features)
    return {
        "features_read": len(features),
        "security_features": len(security_features),
        "security_studies": sum(1 for s in studies if s.security),
        "desktop_studies": len(studies),
        "unclassified_studies": unclassified,
        "changed_defaults": changed,
        "unlisted_security_features": unlisted_features,
        "_features": security_features,
        "_studies": [s for s in studies if s.security],
    }


def candidates(report: dict, listed: dict, src: Path) -> dict:
    listed_features = {f["name"] for f in listed["features"]}
    listed_studies = {s["name"] for s in listed["studies"]}
    return {
        "chromium_version": chromium_version(src),
        "rules": "fork/security-study-rules.json",
        "list": "missing" if listed.get("missing") else "present",
        "counts": {k: report[k] for k in ("features_read", "security_features",
                                          "security_studies", "desktop_studies")},
        "studies": [{**asdict(s), "listed": s.name in listed_studies or all(
            f in listed_features for f in s.features) and bool(s.features)}
            for s in report["_studies"]],
        "features": [{**asdict(f), "listed": f.name in listed_features}
                     for f in sorted(report["_features"].values(), key=lambda f: f.name)],
    }


# --- Generating the compiled list (task 2.3) -------------------------------------

GENERATED = FORK / "src" / "vietbrowser" / "browser" / "services" / "security_feature_list.cc"
PLATFORM_FLAGS = {"windows": "IS_WIN", "mac": "IS_MAC", "linux": "IS_LINUX"}
# Files that Chromium's build compiles for one platform only, by path.
PATH_CONDITIONS = [
    (re.compile(r"(^|/)ios/|_ios\.(cc|mm)$"), "BUILDFLAG(IS_IOS)"),
    (re.compile(r"^android_webview/|(^|/)android/|_android\.cc$"), "BUILDFLAG(IS_ANDROID)"),
    (re.compile(r"(^|/)win/|_win\.cc$"), "BUILDFLAG(IS_WIN)"),
    (re.compile(r"(^|/)mac/|_mac\.(cc|mm)$"), "BUILDFLAG(IS_MAC)"),
    (re.compile(r"(^|/)chromeos/|_chromeos\.cc$"), "BUILDFLAG(IS_CHROMEOS)"),
    (re.compile(r"(^|/)linux/|_linux\.cc$"), "BUILDFLAG(IS_LINUX)"),
    (re.compile(r"\.mm$"), "BUILDFLAG(IS_APPLE)"),
]
DIRECTIVE_RE = re.compile(r"^[ \t]*#[ \t]*(if|ifdef|ifndef|elif|else|endif)\b(.*)$")
# The only conditions the generator copies: platform build flags.
CONDITION_RE = re.compile(r"^(?:BUILDFLAG\(IS_[A-Z0-9_]+\)|&&|\|\||!|\(|\)|\s)+$")


@dataclass
class Definition:
    name: str
    symbol: str
    file: str
    condition: str          # C++ preprocessor condition, "" when always built


def top_level_operator(condition: str) -> bool:
    """Whether && or || appears outside parentheses."""
    depth = 0
    for i, ch in enumerate(condition):
        depth += (ch == "(") - (ch == ")")
        if depth == 0 and condition[i:i + 2] in ("&&", "||"):
            return True
    return False


def term(condition: str) -> str:
    """`condition`, parenthesized if it needs to be to combine with others."""
    condition = condition.strip()
    return f"({condition})" if top_level_operator(condition) else condition


def negate(condition: str) -> str:
    condition = term(condition)
    if condition.startswith("!") and not top_level_operator(condition[1:]):
        return condition[1:]
    return "!" + condition


def strip_comment(text: str) -> str:
    return re.sub(r"/\*.*?\*/", "", text.split("//")[0]).strip()


def preprocessor_condition(text: str, path: str) -> str:
    """The condition under which code at the end of `text` is compiled: the
    open #if, #elif and #else branches, combined. Fails on anything but
    platform build flags, so that a Chromium change gets reviewed."""
    frames: list[list] = []          # per open #if: [earlier conditions, current]
    lines = text.replace("\\\n", " ").splitlines()
    for line in lines:
        match = DIRECTIVE_RE.match(line)
        if not match:
            continue
        kind, rest = match.group(1), strip_comment(match.group(2))
        if kind == "ifdef":
            rest = f"defined({rest})"
        elif kind == "ifndef":
            rest = f"!defined({rest})"
        if kind in ("if", "ifdef", "ifndef"):
            frames.append([[], rest])
        elif kind == "elif" and frames:
            frames[-1] = [frames[-1][0] + [frames[-1][1]], rest]
        elif kind == "else" and frames:
            frames[-1] = [frames[-1][0] + [frames[-1][1]], None]
        elif kind == "endif" and frames:
            frames.pop()
    parts = []
    for earlier, current in frames:
        parts += [negate(c) for c in earlier]
        if current is not None:
            parts.append(term(current))
    for part in parts:
        if not CONDITION_RE.match(part):
            raise FeatureError(f"{path}: condition '{part}' around a listed feature is not a "
                               "platform build flag; review it and extend the generator")
    return " && ".join(parts)


def find_definitions(src: Path, rules: Rules, names: set[str]) -> dict[str, list[Definition]]:
    found: dict[str, list[Definition]] = {}
    for rel in source_files(src, rules):
        try:
            text = (src / rel).read_text(errors="replace")
        except OSError:
            continue
        if "BASE_FEATURE" not in text:
            continue
        for match in FEATURE_RE.finditer(text):
            symbol, name = match.group(1), match.group(2) or match.group(1)[1:]
            if name not in names:
                continue
            parts = [c for pattern, c in PATH_CONDITIONS if pattern.search(rel)][:1]
            in_source = preprocessor_condition(text[:match.start()], rel)
            if in_source:
                parts.append(in_source)
            declared = re.compile(r"BASE_DECLARE_FEATURE\(\s*%s\s*\)" % symbol)
            headers = [h for h in sorted((src / rel).parent.glob("*.h"))
                       if declared.search(h.read_text(errors="replace"))]
            if not headers and not declared.search(text[:match.start()]):
                raise FeatureError(
                    f"{name} ({symbol}, {rel}) has no BASE_DECLARE_FEATURE: its definition has "
                    "internal linkage, so the browser cannot override or read it. Declare it in "
                    "its header with a patch.")
            found.setdefault(name, []).append(
                Definition(name, symbol, rel, " && ".join(term(p) if len(parts) > 1 else p
                                                          for p in parts)))
    return found


def either(conditions: list[str]) -> str:
    """Code built under any of `conditions`; "" (always) if one is always."""
    if any(c == "" for c in conditions):
        return ""
    unique = list(dict.fromkeys(term(c) for c in conditions))
    if any(negate(c) in unique for c in unique):      # an #if branch and its #else
        return ""
    return unique[0] if len(unique) == 1 else " || ".join(unique)


def cpp_setting(value) -> str:
    def one(v: str) -> str:
        return "SecurityFeatureSetting::kOn" if v == "on" else "SecurityFeatureSetting::kOff"
    if isinstance(value, str):
        return one(value)
    return ("PlatformSetting(" + ", ".join(f"/*{p}=*/{one(value[p])}" for p in PLATFORMS)
            + ")")


def generate(src: Path, rules: Rules, listed: dict) -> str:
    """The C++ file that compiles the list into the browser (design D6)."""
    entries = {f["name"]: f for f in listed["features"]}
    for name, entry in entries.items():
        if not setting_valid(entry.get("vietbrowser")):
            raise FeatureError(f"{name}: invalid setting {entry.get('vietbrowser')!r}")
    definitions = find_definitions(src, rules, set(entries))
    missing = sorted(set(entries) - set(definitions))
    if missing:
        raise FeatureError("listed features not declared in the checkout: " + ", ".join(missing))

    declarations, table, absent = [], [], []
    for name in sorted(entries):
        by_symbol: dict[str, list[str]] = {}
        for d in definitions[name]:
            by_symbol.setdefault(d.symbol, []).append(d.condition)
        for symbol, conditions in sorted(by_symbol.items()):
            condition = either(conditions)
            setting = cpp_setting(entries[name]["vietbrowser"])
            if condition:
                declarations += [f"#if {condition}", f"BASE_DECLARE_FEATURE({symbol});", "#endif"]
                table += [f"#if {condition}", f"      {{{symbol}, {setting}}},", "#endif"]
            else:
                declarations.append(f"BASE_DECLARE_FEATURE({symbol});")
                table.append(f"      {{{symbol}, {setting}}},")
        anywhere = either([d.condition for d in definitions[name]])
        if anywhere:
            absent += [f"#if {negate(anywhere)}", f'      "{name}",', "#endif"]
    version = chromium_version(src)
    return "\n".join([
        "// Generated by fork/scripts/security_features.py generate from",
        f"// fork/security-features.json and the Chromium {version} checkout. Do not",
        "// edit: change the list and run the generator. `security_features.py check`",
        "// fails when this file is out of date (design D6).",
        "",
        "#include <string_view>",
        "#include <vector>",
        "",
        '#include "base/feature_list.h"',
        '#include "build/build_config.h"',
        '#include "vietbrowser/browser/services/security_features.h"',
        "",
        "// BASE_DECLARE_FEATURE gives a feature C linkage, so these declarations name",
        "// the features Chromium defines, whatever namespace their headers use.",
        *declarations,
        "",
        "namespace vietbrowser {",
        "",
        "std::vector<ListedSecurityFeature> ListedSecurityFeatures() {",
        "  return {",
        *table,
        "  };",
        "}",
        "",
        "std::vector<std::string_view> ListedSecurityFeaturesNotInThisBuild() {",
        "  return {",
        *absent,
        "  };",
        "}",
        "",
        "}  // namespace vietbrowser",
        "",
    ])


# --- Comparing a build with the list (task 2.3) ----------------------------------

def compare_dump(listed: dict, dump: dict) -> dict:
    """Spec security-feature-parity, 'Listed features hold in the release
    build': the states the built browser wrote with
    --vietbrowser-dump-security-features against the list."""
    platform = dump.get("platform")
    if platform not in PLATFORMS:
        raise FeatureError(f"the dump names no known platform: {platform!r}")
    entries = {f["name"]: f for f in listed["features"]}
    findings = []
    seen: dict[str, int] = {}
    for feature in dump.get("features", []):
        name = feature["name"]
        seen[name] = seen.get(name, 0) + 1
        entry = entries.get(name)
        if entry is None:
            findings.append({"feature": name, "problem": "in the build but not in the list"})
            continue
        if not setting_valid(entry.get("vietbrowser")):
            findings.append({"feature": name, "problem": "the list has no valid setting"})
            continue
        expected = setting_on(entry["vietbrowser"], platform)
        if feature["enabled"] != expected:
            findings.append({"feature": name, "problem": "listed as " +
                             ("on" if expected else "off") + " but " +
                             ("on" if feature["enabled"] else "off") + " in the build"})
        if feature.get("from_command_line"):
            findings.append({"feature": name, "problem": "set by a command-line switch"})
        if feature.get("field_trial"):
            findings.append({"feature": name,
                             "problem": f"set by the field trial {feature['field_trial']}"})
    findings += [{"feature": n, "problem": f"reported {count} times"}
                 for n, count in seen.items() if count > 1]
    not_built = set(dump.get("not_in_this_build", []))
    for name in sorted(not_built - set(entries)):
        findings.append({"feature": name, "problem": "in the build's table but not in the list"})
    for name in sorted(set(entries) - set(seen) - not_built):
        findings.append({"feature": name, "problem": "in the list but not in the build "
                         "(regenerate security_feature_list.cc and rebuild)"})
    return {"platform": platform, "checked": len(seen), "not_in_this_build": len(not_built),
            "findings": findings, "passed": not findings}


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("candidates", "check", "generate"))
    parser.add_argument("--src", type=Path,
                        default=Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium"))
                        .expanduser() / "src")
    parser.add_argument("--rules", type=Path, default=RULES)
    parser.add_argument("--list", type=Path, default=LIST)
    parser.add_argument("--out", type=Path, help="candidates: write here, not to stdout")
    parser.add_argument("--generated", type=Path, default=GENERATED,
                        help="generate, check: the compiled list's C++ file")
    args = parser.parse_args(argv)
    try:
        rules = Rules.load(args.rules)
        listed = load_list(args.list)
        if args.command == "generate":
            text = generate(args.src, rules, listed)
            args.generated.write_text(text)
            print(f"wrote {args.generated}: {len(listed['features'])} features")
            return 0
        report = compare(args.src, rules, listed)
        if args.command == "check":
            try:
                fresh = generate(args.src, rules, listed)
                current = args.generated.read_text() if args.generated.is_file() else ""
                report["generated_up_to_date"] = fresh == current
                report["generate_error"] = None
            except FeatureError as error:
                report["generated_up_to_date"] = False
                report["generate_error"] = str(error)
    except (FeatureError, OSError, json.JSONDecodeError) as error:
        print(f"security_features.py: {error}", file=sys.stderr)
        return 2
    if args.command == "candidates":
        text = json.dumps(candidates(report, listed, args.src), indent=2) + "\n"
        if args.out:
            args.out.write_text(text)
            print(f"wrote {args.out}: {report['security_studies']} security-related studies, "
                  f"{report['security_features']} security-related features")
        else:
            sys.stdout.write(text)
        return 0
    report["incomplete_entries"] = incomplete_entries(listed)
    public = {k: v for k, v in report.items() if not k.startswith("_")}
    print(json.dumps(public, indent=2))
    failed = bool(report["unclassified_studies"] or report["changed_defaults"]
                  or report["incomplete_entries"] or not report["generated_up_to_date"])
    if report["generate_error"]:
        print(f"FAIL the compiled list cannot be generated: {report['generate_error']}",
              file=sys.stderr)
    elif not report["generated_up_to_date"]:
        print(f"FAIL {args.generated} is out of date: run security_features.py generate",
              file=sys.stderr)
    for item in report["incomplete_entries"]:
        print(f"FAIL incomplete list entry: {item['kind']} {item['entry']}: {item['problem']}",
              file=sys.stderr)
    for item in report["unclassified_studies"]:
        print(f"FAIL unclassified security-related study: {item['study']}", file=sys.stderr)
    for item in report["changed_defaults"]:
        print(f"FAIL {item['problem']}: {item['feature']} "
              f"(listed {item['listed_default']}, now {item['default']})", file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

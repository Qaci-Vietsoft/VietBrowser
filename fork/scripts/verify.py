#!/usr/bin/env python3
"""Release verification for VietBrowser builds (design D10).

Runs checks against a build output folder and fails on any finding. Checks so
far:

  strings   String audit (task 2.4,
            browser-identity/product-name-in-the-user-interface
            #string-audit-before-release). Every user-visible string of the
            languages in fork/string-audit.json (Vietnamese and English) is read
            from the build's locale packs (out/<target>/locales/<lang>.pak). A
            string fails if it names the product as Google Chrome, Chrome or
            Chromium, unless the audit file allows it: an allowed phrase (for
            example "Chrome Web Store", the store's name) or an allowed message
            (for example the Chromium attribution on the about page), each with
            a reason.
  keys      No Google API keys (task 3.1,
            background-connections/no-google-private-apis
            #build-without-google-api-keys). The build's compile commands
            (out/<target>/obj/**/*.ninja) must not define GOOGLE_API_KEY,
            GOOGLE_DEFAULT_CLIENT_ID, GOOGLE_DEFAULT_CLIENT_SECRET or
            USE_OFFICIAL_GOOGLE_API_KEYS, and the files a Linux package ships
            (the list in chrome/installer/linux: executables, libraries, packs
            with their compressed resources unpacked, V8 snapshots) must not
            contain a Google API key (AIza...), an OAuth client ID
            (....apps.googleusercontent.com), a client secret (GOCSPX-...)
            or an Anthropic API key (sk-ant-api03-..., add-ai-page-summary,
            model-gateway/provider-key-held-by-the-gateway-only). There are no
            exceptions.

  currency  Chromium version currency (task 5.1, engine-security-currency).
            Writes the release record (out/<target>/release-record.json:
            VietBrowser version, Chromium version, branch, channel, commits)
            and compares it with Chrome's published releases of the tracked
            channel, from the Chromium release dashboard: the version must be
            a published release, no release of its branch may be missing for
            more than 7 days, and the branch must still be updated. See
            fork/scripts/currency.py.

  catalogs  Interface languages (task 4.1, localization/supported-ui-languages).
            The build makes locale packs for en-US and vi only, and every
            message in the Vietnamese pack has a Vietnamese translation, so
            none falls back to English. Reads the catalogs with Chromium's grit
            library, as the build does; see fork/scripts/catalogs.py.

  traffic   Background connections (task 3.5, background-connections
            /listed-background-connections). Runs fork/scripts/traffic_test.py
            (a fresh profile left idle for 10 minutes, a password submitted on
            a local page, a renderer crash) and fails on every host that is not
            'listed' in fork/connection-list.json, naming it, its scenario and,
            for a 'pending' host, the owner decision it waits on. Takes about
            15 minutes and needs Docker.

  features  Security features (add-scam-and-login-protection task 2.3,
            security-feature-parity/listed-features-hold-in-the-release-build).
            Starts the built browser with
            --vietbrowser-dump-security-features in an empty profile and no
            other switch, and compares the state of each feature with the
            reviewed list (fork/security-features.json): a feature listed as
            on must be on, one listed as off must be off, none may be set by a
            command-line switch or a field trial, and every listed feature must
            be in the build or in its list of features this platform does not
            have. Reports the number of features checked.

  agent     The AI agent off in release builds (add-ai-agent task 1.1, design
            D10, ai-agent/development-builds-first#release-build). Reads the
            build's flags (out/<target>/gen/vietbrowser/common/buildflags.h):
            a release build must not set vietbrowser_ai_agent_in_release,
            which waits for the owner's answer to question Q1. Also checks
            that the feature's default (vietbrowser/browser/ai_agent/
            features.h) still comes from these two flags only.

  brand     Brand files (add-vietsoft-visual-identity task 1.4,
            visual-identity/application-icon-from-the-design-source and
            design-source-in-the-repository). Runs fork/scripts/brand.py
            check (the committed icons match the manifest, nothing is out of
            date, edited by hand or a placeholder, and design/vietsoft has its
            SOURCE.md and licences). Then compares every generated icon with
            its copy in the Chromium checkout, where apply.py puts it and the
            build and the Linux installer read it, and the icon in the build
            output (<out>/product_logo_48.png) with the generated Linux icon.

  program   The program file name (rebrand-addresses-and-program-name task
            4.1, design D5 and D6, program-file-name). The build folder has
            the browser as vietbrowser (Linux) or vietbrowser.exe (Windows,
            target_os = "win" in its args.gn) and no program named chrome or
            chrome.exe, which is what an earlier build left. On Windows the
            program's version resource gives vietbrowser.exe as its original
            file name and VietBrowser as its description and product name
            (read with the checkout's third_party/pefile_py3); on Linux
            `vietbrowser --version` answers with "VietBrowser <version>".

Later tasks add: security-data source and signing.

Usage:
  verify.py [all | strings | keys | currency | catalogs | traffic | features | agent
             | brand | program]
            [--target linux-dev | --out DIR] [--browser FILE]
            [--json] [--limit N] [--releases FILE] [--today YYYY-MM-DD]
            [--idle-minutes N]
  verify.py strings --pak en-US=FILE --pak vi=FILE [--names FILE.h ...]
      audit the given packs instead of a build (used by tests)

Exit status: 0 when every check passes, 1 when any check fails, 2 on errors.
"""

from __future__ import annotations

import argparse
import bisect
import gzip
import json
import mmap
import os
import re
import struct
import subprocess
import sys
import tempfile
from dataclasses import asdict, dataclass, field
from datetime import date
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import brand  # noqa: E402
import catalogs  # noqa: E402
import currency  # noqa: E402
import security_features  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
AUDIT_FILE = REPO / "fork" / "string-audit.json"
DEFINE_RE = re.compile(r"^#define\s+(IDS_\w+)\s+(\d+)\s*$", re.MULTILINE)


class VerifyError(Exception):
    pass


# --------------------------------------------------------------------------
# Locale packs


def read_pak(path: Path) -> dict[int, str]:
    """Strings of a Chromium .pak file (format 4 or 5), by resource ID."""
    raw, encoding = pak_entries(path)
    codec = {1: "utf-8", 2: "utf-16-le"}.get(encoding)
    out = {}
    for rid, blob in raw.items():
        if codec:
            out[rid] = blob.decode(codec, "replace")
        else:  # binary pack: keep only what decodes as text
            try:
                out[rid] = blob.decode("utf-8")
            except UnicodeDecodeError:
                continue
    return out


def pak_entries(path: Path) -> tuple[dict[int, bytes], int]:
    """Raw resources of a .pak file by resource ID, and the pack's text encoding."""
    data = path.read_bytes()
    version = struct.unpack("<I", data[:4])[0]
    if version == 4:
        count, encoding = struct.unpack("<IB", data[4:9])
        aliases, header = 0, 9
    elif version == 5:
        encoding, count, aliases = struct.unpack("<BxxxHH", data[4:12])
        header = 12
    else:
        raise VerifyError(f"{path}: unknown pak format {version}")
    entry = lambda i: struct.unpack("<HI", data[header + i * 6:header + i * 6 + 6])  # noqa: E731
    raw: dict[int, bytes] = {}
    prev_id, prev_off = entry(0)
    for i in range(1, count + 1):
        rid, off = entry(i)
        raw[prev_id] = data[prev_off:off]
        prev_id, prev_off = rid, off
    alias_base = header + (count + 1) * 6
    for i in range(aliases):
        rid, index = struct.unpack("<HH", data[alias_base + i * 4:alias_base + i * 4 + 4])
        raw[rid] = raw[entry(index)[0]]
    return raw, encoding


def message_names(headers: list[Path]) -> dict[int, list[str]]:
    """Resource ID -> message names, from grit's generated headers."""
    names: dict[int, list[str]] = {}
    for header in headers:
        for name, rid in DEFINE_RE.findall(header.read_text(encoding="utf-8", errors="replace")):
            bucket = names.setdefault(int(rid), [])
            if name not in bucket:
                bucket.append(name)
    return names


# --------------------------------------------------------------------------
# String audit


@dataclass
class Finding:
    lang: str
    resource_id: int
    names: list[str]
    term: str
    text: str


@dataclass
class CheckResult:
    check: str
    passed: bool
    summary: str
    findings: list = field(default_factory=list)


def load_audit(path: Path) -> dict:
    cfg = json.loads(path.read_text(encoding="utf-8"))
    for item in cfg.get("allowed_phrases", []) + cfg.get("allowed_messages", []):
        if not item.get("reason"):
            raise VerifyError(f"{path}: every exception needs a reason: {item}")
    return cfg


def audit_strings(packs: dict[str, dict[int, str]], names: dict[int, list[str]],
                  cfg: dict) -> list[Finding]:
    forbidden = [(f["term"], re.compile(f["pattern"])) for f in cfg["forbidden"]]
    # One pass over all allowed phrases, so one phrase never hides part of
    # another ("Chrome Web Store" inside "... and Chrome Web Store skill").
    patterns = [p["pattern"] for p in cfg.get("allowed_phrases", [])]
    phrases = re.compile("|".join(f"(?:{p})" for p in patterns)) if patterns else None
    allowed: dict[str, set[str]] = {}
    for m in cfg.get("allowed_messages", []):
        allowed.setdefault(m["name"], set()).update(m["terms"])
    findings = []
    for lang, strings in packs.items():
        for rid, text in sorted(strings.items()):
            # Allowed phrases are blanked out with characters of the same
            # length, so match positions still point into the original text.
            cleaned = phrases.sub(lambda m: "\x00" * len(m.group(0)), text) if phrases else text
            rid_names = names.get(rid, [])
            ok_terms = set().union(*(allowed.get(n, set()) for n in rid_names)) if rid_names else set()
            for term, pattern in forbidden:
                match = pattern.search(cleaned)
                if match and term not in ok_terms:
                    findings.append(Finding(lang, rid, rid_names, term,
                                            excerpt(text, match.start(), match.end())))
                    break
    return findings


def excerpt(text: str, start: int, end: int, context: int = 80) -> str:
    """The text around a match, whitespace collapsed, with ... where it is cut."""
    left, right = max(0, start - context), min(len(text), end + context)
    middle = " ".join(text[left:right].split())
    return ("..." if left else "") + middle + ("..." if right < len(text) else "")


def check_strings(packs: dict[str, Path], headers: list[Path], audit_file: Path) -> CheckResult:
    cfg = load_audit(audit_file)
    for lang in cfg["languages"]:
        if lang not in packs:
            raise VerifyError(f"no locale pack for {lang}")
    loaded = {lang: read_pak(packs[lang]) for lang in cfg["languages"]}
    findings = audit_strings(loaded, message_names(headers), cfg)
    counted = sum(len(s) for s in loaded.values())
    terms = ", ".join(f["term"] for f in cfg["forbidden"])
    summary = (f"{counted} strings in {', '.join(cfg['languages'])}: "
               f"{len(findings)} show a forbidden term ({terms})")
    return CheckResult("strings", not findings, summary, [asdict(f) for f in findings])


# --------------------------------------------------------------------------
# Google API keys

KEY_DEFINES_RE = re.compile(rb"-D(GOOGLE_API_KEY|GOOGLE_DEFAULT_CLIENT_ID|GOOGLE_DEFAULT_CLIENT_SECRET|"
                            rb"USE_OFFICIAL_GOOGLE_API_KEYS)\b")
KEY_PATTERNS = {
    "Google API key": re.compile(rb"(?<![0-9A-Za-z_-])AIza[0-9A-Za-z_-]{35}(?![0-9A-Za-z_-])"),
    "OAuth client ID": re.compile(rb"(?<![0-9])[0-9]{6,}(?:-[0-9a-z]{32})?\.apps\.googleusercontent\.com"),
    "OAuth client secret": re.compile(rb"(?<![0-9A-Za-z_-])GOCSPX-[0-9A-Za-z_-]{28}(?![0-9A-Za-z_-])"),
    # add-ai-page-summary (spec model-gateway): the provider key stays in the
    # gateway. Anthropic keys look like sk-ant-api03-<95 characters>; other
    # kinds (admin01, oat01) share the form.
    "Anthropic API key": re.compile(rb"(?<![0-9A-Za-z_-])sk-ant-[a-z]{2,10}[0-9]{2}-[0-9A-Za-z_-]{32,}"),
}
# What a Linux package ships: chrome/installer/linux/BUILD.gn (packaging_files)
# and chrome/installer/linux/common/installer.py (the staged packs and data).
SHIPPED = ["vietbrowser", "chrome_crashpad_handler", "chrome_sandbox", "chrome_management_service",
           "libEGL.so", "libGLESv2.so", "libvk_swiftshader.so", "libvulkan.so.1", "libqt5_shim.so",
           "libqt6_shim.so", "libLiteRtWebGpuAccelerator.so", "liboptimization_guide_internal.so",
           "resources.pak", "chrome_100_percent.pak", "chrome_200_percent.pak",
           "theme_resources_100_percent.pak", "ui_resources_100_percent.pak", "icudtl.dat",
           "v8_context_snapshot.bin", "snapshot_blob.bin", "MEIPreload/preloaded_data.pb",
           "locales/*.pak"]
KEY_ANCHORS = {"Google API key": b"AIza", "OAuth client ID": b".apps.googleusercontent.com",
               "OAuth client secret": b"GOCSPX-", "Anthropic API key": b"sk-ant-"}
GRIT_BROTLI_MAGIC = b"\x1e\x9b"  # grit's brotli header: 2 magic bytes, then 6 bytes of size


def shipped_files(out: Path) -> list[Path]:
    files = []
    for pattern in SHIPPED:
        files += sorted(p for p in out.glob(pattern) if p.is_file())
    if not (out / "vietbrowser").is_file():
        raise VerifyError(f"no browser in {out} (build it first)")
    return files


def masked(value: bytes) -> str:
    text = value.decode("ascii", "replace")
    return text[:12] + "..." + text[-4:] if len(text) > 20 else text


def key_matches(data):
    """(kind, start, value) of every key-shaped string in data.

    Each pattern is tried only where its fixed text occurs ("AIza", "GOCSPX-",
    or the domain that ends a client ID), which keeps a scan of the 500 MB
    browser binary to a few seconds.
    """
    for kind, pattern in KEY_PATTERNS.items():
        anchor = KEY_ANCHORS[kind]
        pos = data.find(anchor)
        while pos != -1:
            if kind == "OAuth client ID":  # the anchor ends the match
                m = pattern.search(data, max(0, pos - 64), pos + len(anchor))
            else:  # the anchor starts the match
                m = pattern.match(data, pos, pos + 64)
            if m:
                yield kind, m.start(), m.group(0)
            pos = data.find(anchor, pos + 1)


def scan_for_keys(data, where: str) -> list[dict]:
    seen = sorted({(kind, value) for kind, _, value in key_matches(data)})
    return [{"kind": kind, "where": where, "value": masked(value)} for kind, value in seen]


def resource_names(out: Path) -> dict[int, list[str]]:
    """Resource ID -> names from grit's headers, any kind of resource (IDR_, IDS_, ...)."""
    names: dict[int, list[str]] = {}
    pattern = re.compile(r"^#define\s+(\w+)\s+(\d+)\s*$", re.MULTILINE)
    for header in (out / "gen").rglob("grit/*.h"):
        for name, rid in pattern.findall(header.read_text(encoding="utf-8", errors="replace")):
            bucket = names.setdefault(int(rid), [])
            if name not in bucket:
                bucket.append(name)
    return names


def unpack_resource(blob: bytes, brotli: Path) -> bytes:
    if blob[:2] == b"\x1f\x8b":
        return gzip.decompress(blob)
    if blob[:2] == GRIT_BROTLI_MAGIC:
        result = subprocess.run([str(brotli), "-d", "-c"], input=blob[8:], capture_output=True)
        if result.returncode != 0:
            raise VerifyError(f"brotli could not unpack a resource: {result.stderr.decode().strip()}")
        return result.stdout
    return blob


def check_keys(out: Path, brotli: Path | None = None) -> CheckResult:
    findings: list[dict] = []
    ninja_files = sorted((out / "obj").rglob("*.ninja"))
    if not ninja_files:
        raise VerifyError(f"no compile commands under {out / 'obj'} (build it first)")
    for path in ninja_files:
        for m in sorted(set(KEY_DEFINES_RE.findall(path.read_bytes()))):
            findings.append({"kind": "build defines " + m.decode(), "where": str(path.relative_to(out)),
                             "value": ""})
    brotli = brotli or out / "brotli"
    if not brotli.is_file():
        raise VerifyError(f"{brotli} is missing; it unpacks compressed resources")
    names = resource_names(out)
    files = shipped_files(out)
    resources = 0
    for path in files:
        rel = path.relative_to(out).as_posix()
        if path.suffix == ".pak":
            # Scan all of a pack's (unpacked) resources as one buffer, then
            # name the resource each match falls in.
            raw, _ = pak_entries(path)
            starts, ids, parts, offset = [], [], [], 0
            for rid, blob in sorted(raw.items()):
                data = unpack_resource(blob, brotli) + b"\n\x00\n"
                starts.append(offset)
                ids.append(rid)
                parts.append(data)
                offset += len(data)
            resources += len(ids)
            seen = set()
            for kind, start, value in key_matches(b"".join(parts)):
                rid = ids[bisect.bisect_right(starts, start) - 1]
                if (kind, rid, value) in seen:
                    continue
                seen.add((kind, rid, value))
                findings.append({"kind": kind, "value": masked(value),
                                 "where": f"{rel} resource {rid} ({','.join(names.get(rid, [])) or '?'})"})
        else:
            with path.open("rb") as handle, mmap.mmap(handle.fileno(), 0, access=mmap.ACCESS_READ) as data:
                findings += scan_for_keys(data, rel)
    summary = (f"{len(ninja_files)} compile files, {len(files)} shipped files ({resources} pack resources): "
               f"{len(findings)} Google or Anthropic keys, client IDs, secrets or key defines")
    return CheckResult("keys", not findings, summary, findings)


# --------------------------------------------------------------------------
# Command line


def build_inputs(out: Path, cfg_langs: list[str]) -> tuple[dict[str, Path], list[Path]]:
    packs = {lang: out / "locales" / f"{lang}.pak" for lang in cfg_langs}
    missing = [str(p) for p in packs.values() if not p.exists()]
    if missing:
        raise VerifyError(f"missing locale packs (build the browser first): {', '.join(missing)}")
    headers = sorted((out / "gen").rglob("grit/*.h"))
    if not headers:
        raise VerifyError(f"no grit headers under {out / 'gen'}")
    return packs, headers


def check_currency(out: Path, releases: Path | None, today: date | None) -> list[CheckResult]:
    """Writes the release record for the build in `out`, then checks it."""
    src, target = out.parent.parent, out.name
    record = currency.make_record(target, src)
    (out / currency.RECORD_NAME).write_text(json.dumps(record, indent=2) + "\n")
    found = currency.run_check(target, src, releases, today)
    return [CheckResult(f"currency/{r.check}", r.passed, r.summary,
                        [{"kind": r.check, "where": json.dumps(f), "value": ""}
                         for f in r.findings]) for r in found]


def check_traffic(target: str, idle_minutes: float) -> CheckResult:
    """Runs the traffic test and turns its report into a check result."""
    command = [sys.executable, str(Path(__file__).resolve().parent / "traffic_test.py"),
               "--target", target, "--idle-minutes", str(idle_minutes)]
    run = subprocess.run(command, capture_output=True, text=True)
    match = re.search(r"report (\S+report\.json)", run.stdout)
    if run.returncode == 2 or not match:
        raise VerifyError(f"the traffic test did not run: {(run.stderr or run.stdout).strip()[-500:]}")
    traffic = json.loads(Path(match.group(1)).read_text())
    findings = []
    for name, result in traffic["scenarios"].items():
        for host in result["hosts"]:
            if host["status"] != "listed":
                findings.append({"kind": host["status"], "where": f"{name}: {host['host']}",
                                 "value": f"(decision {host['decision']})" if host["decision"]
                                 else ""})
        # ai-panel-idle (add-ai-side-panel): no host of the AI panel's
        # provider list, listed or not, and the profile had Claude chosen.
        for host in result.get("provider_hosts_contacted", []):
            findings.append({"kind": "AI provider", "where": f"{name}: {host}",
                             "value": "on the AI panel's provider list"})
        if "provider_hosts_contacted" in result and not result["details"].get("chosen_provider"):
            findings.append({"kind": "no chosen provider", "where": f"{name}: the profile",
                             "value": "the scenario's profile had no AI provider chosen"})
    groups = {kind: sorted({f["where"].split(": ", 1)[1] for f in findings if f["kind"] == kind})
              for kind in ("unlisted", "pending", "AI provider", "no chosen provider")}
    parts = [f"{len(hosts)} {kind} ({', '.join(hosts)})" for kind, hosts in groups.items() if hosts]
    summary = (f"every host is listed ({match.group(1)})" if traffic["passed"] else
               f"hosts not on the list as allowed: {'; '.join(parts)} ({match.group(1)})")
    return CheckResult("traffic", traffic["passed"], summary, findings)


def check_catalogs(out: Path) -> CheckResult:
    """Only Vietnamese and English are built, and Vietnamese is complete (task 4.1)."""
    src = out.parent.parent
    results = catalogs.check(src, out)
    locales = catalogs.check_locales(out, (out / "toolchain.ninja").read_text())
    findings = []
    for key, label in (("extra", "extra locale"), ("missing", "missing locale"),
                       ("stale", "stale locale file (catalogs.py --remove-stale)")):
        findings += [{"kind": label, "where": name, "value": ""} for name in locales[key]]
    for r in results:
        findings += [{"kind": "untranslated", "where": f"{r.catalog}: {name}", "value": text}
                     for name, text in r.missing]
    messages = sum(r.messages for r in results)
    untranslated = sum(len(r.missing) for r in results)
    exempt = sum(r.exempt_placeholder_only + r.exempt_locale_settings for r in results)
    summary = (f"locales built: {', '.join(catalogs.SHIPPED_LOCALES)}"
               f"{' plus ' + str(len(locales['extra'])) + ' more' if locales['extra'] else ' only'}; "
               f"{untranslated} of {messages} messages in {len(results)} catalogs without "
               f"Vietnamese ({exempt} exempt: placeholder-only or locale settings)")
    return CheckResult("catalogs", not findings, summary, findings)


def dump_security_features(browser: Path, timeout: float = 120) -> dict:
    """Starts `browser` once with --vietbrowser-dump-security-features, in an
    empty profile and home folder, and returns what it wrote."""
    if not browser.is_file():
        raise VerifyError(f"no browser at {browser}")
    with tempfile.TemporaryDirectory(prefix="vb-features-") as work:
        work_dir = Path(work)
        dump = work_dir / "features.json"
        home = work_dir / "home"
        env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home / "config"),
                   XDG_CACHE_HOME=str(home / "cache"), XDG_DATA_HOME=str(home / "data"))
        command = [str(browser), f"--vietbrowser-dump-security-features={dump}",
                   f"--user-data-dir={work_dir / 'profile'}", "--no-first-run",
                   "--ozone-platform=headless"]
        try:
            run = subprocess.run(command, env=env, capture_output=True, text=True,
                                 timeout=timeout)
        except subprocess.TimeoutExpired as error:
            raise VerifyError(f"{browser} did not exit within {timeout} s") from error
        if run.returncode != 0 or not dump.is_file():
            raise VerifyError(f"{browser} wrote no feature states (exit {run.returncode}): "
                              f"{(run.stderr or run.stdout).strip()[-500:]}")
        return json.loads(dump.read_text())


def check_features(browser: Path, list_path: Path = security_features.LIST) -> CheckResult:
    """The built browser's security features are as listed (task 2.3)."""
    result = security_features.compare_dump(security_features.load_list(list_path),
                                            dump_security_features(browser))
    findings = [{"kind": f["problem"], "where": f["feature"], "value": ""}
                for f in result["findings"]]
    summary = (f"{result['checked']} listed features checked on {result['platform']}"
               f"{', all as listed' if result['passed'] else ''}; "
               f"{result['not_in_this_build']} listed features not in this platform's build")
    if not result["passed"]:
        summary += f"; {len(findings)} findings"
    return CheckResult("features", result["passed"], summary, findings)


AGENT_FEATURES_H = REPO / "fork" / "src" / "vietbrowser" / "browser" / "ai_agent" / "features.h"
AGENT_DEFAULT = ("inline constexpr bool kAiAgentEnabledByDefault = "
                 "!BUILDFLAG(VIETBROWSER_RELEASE_BUILD) || "
                 "BUILDFLAG(VIETBROWSER_AI_AGENT_IN_RELEASE);")


def read_buildflags(out: Path) -> dict[str, str]:
    """The values of VietBrowser's build flags in a build output folder."""
    header = out / "gen" / "vietbrowser" / "common" / "buildflags.h"
    if not header.is_file():
        raise VerifyError(f"no {header}: build //vietbrowser/common:buildflags first")
    return dict(re.findall(r"#define BUILDFLAG_INTERNAL_(\w+)\(\) \((.*)\)", header.read_text()))


def check_agent(out: Path, features_h: Path = AGENT_FEATURES_H) -> CheckResult:
    """Release builds leave the AI agent off (add-ai-agent task 1.1)."""
    flags = read_buildflags(out)
    release = flags.get("VIETBROWSER_RELEASE_BUILD") == "1"
    in_release = flags.get("VIETBROWSER_AI_AGENT_IN_RELEASE") == "1"
    findings = []
    if "VIETBROWSER_AI_AGENT_IN_RELEASE" not in flags:
        findings.append({"kind": "flag missing", "where": "buildflags.h",
                         "value": "VIETBROWSER_AI_AGENT_IN_RELEASE"})
    if AGENT_DEFAULT not in " ".join(features_h.read_text().split()):
        findings.append({"kind": "default no longer from the build flags", "where": str(features_h),
                         "value": "kAiAgentEnabledByDefault"})
    if release and in_release:
        findings.append({"kind": "on in a release build", "where": "vietbrowser_ai_agent_in_release",
                         "value": "waits for the owner's answer to Q1 (add-ai-agent design D10)"})
    on = not release or in_release
    summary = (f"{'release' if release else 'development'} build, the AI agent feature is "
               f"{'on' if on else 'off'} by default")
    return CheckResult("agent", not findings, summary, findings)


# The build copies this one icon into its output folder (chrome/BUILD.gn,
# "linux_cros_extra_data"); the Linux installer reads the others from the
# checkout's theme folder.
OUT_DIR_ICONS = {"product_logo_48.png": f"{brand.THEME}/linux/product_logo_48.png"}


def check_brand(out: Path, checkout: Path, repo: Path = REPO) -> CheckResult:
    """The brand files match the design source, and the checkout and the
    build use them (task 1.4)."""
    result = brand.check(repo)
    findings = [{"kind": "brand", "where": f, "value": ""} for f in result["findings"]]
    compared = 0
    for rel, in_checkout in brand.checkout_copies(repo):
        generated = repo / rel
        copy = checkout / in_checkout
        compared += 1
        if not copy.is_file():
            findings.append({"kind": "not in the checkout (run apply.py)", "where": str(copy), "value": ""})
        elif generated.is_file() and copy.read_bytes() != generated.read_bytes():
            findings.append({"kind": "differs from the generated file (run apply.py)",
                             "where": str(copy), "value": ""})
    for name, rel in OUT_DIR_ICONS.items():
        built = out / name
        compared += 1
        if not built.is_file():
            findings.append({"kind": "not in the build output", "where": str(built), "value": ""})
        elif built.read_bytes() != (repo / rel).read_bytes():
            findings.append({"kind": "differs from the generated file (rebuild)", "where": str(built),
                             "value": ""})
    summary = (f"{result.get('checked_outputs', 0)} brand files match the design source; "
               f"{compared} copies in the checkout and the build output compared")
    if findings:
        summary += f"; {len(findings)} findings"
    return CheckResult("brand", not findings, summary, findings)


# The browser's program file (rebrand-addresses-and-program-name, design D5).
PROGRAM = {"linux": "vietbrowser", "win": "vietbrowser.exe"}
CHROMIUM_PROGRAM = {"linux": "chrome", "win": "chrome.exe"}


def build_platform(out: Path) -> str:
    """"win" for a Windows build folder (target_os = "win"), else "linux"."""
    args_gn = out / "args.gn"
    if not args_gn.is_file():
        raise VerifyError(f"no {args_gn}: not a build folder")
    windows = re.search(r'^\s*target_os\s*=\s*"win"', args_gn.read_text(), re.MULTILINE)
    return "win" if windows else "linux"


def version_strings(exe: Path, checkout: Path) -> dict[str, str]:
    """The strings of a Windows program's version resource (OriginalFilename, ...)."""
    pefile_dir = checkout / "third_party" / "pefile_py3"
    if not pefile_dir.is_dir():
        raise VerifyError(f"no {pefile_dir}: reading a Windows program needs the checkout's pefile")
    sys.path.insert(0, str(pefile_dir))
    try:
        import pefile  # noqa: PLC0415
    finally:
        sys.path.remove(str(pefile_dir))
    pe = pefile.PE(str(exe), fast_load=True)
    try:
        pe.parse_data_directories(
            directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"]])
        strings = {}
        for info in getattr(pe, "FileInfo", None) or []:
            for entry in info:
                for table in getattr(entry, "StringTable", []):
                    strings.update({k.decode("utf-8"): v.decode("utf-8")
                                    for k, v in table.entries.items()})
        return strings
    finally:
        pe.close()


# What the Windows program's properties show (program-file-name#new-installation).
WINDOWS_VERSION_STRINGS = {"OriginalFilename": "vietbrowser.exe", "FileDescription": "VietBrowser",
                           "ProductName": "VietBrowser"}


def check_program(out: Path, checkout: Path, read_version=version_strings) -> CheckResult:
    """The program file is vietbrowser(.exe), and Chromium's name is gone
    (rebrand-addresses-and-program-name task 4.1)."""
    platform = build_platform(out)
    program = out / PROGRAM[platform]
    findings = []
    stale = out / CHROMIUM_PROGRAM[platform]
    if stale.exists():
        findings.append({"kind": "Chromium's program file", "where": str(stale),
                         "value": "(left by an earlier build: remove it)"})
    if not program.is_file():
        findings.append({"kind": "no program file", "where": str(program), "value": ""})
        return CheckResult("program", False, f"{platform}: no {PROGRAM[platform]}", findings)
    if platform == "win":
        strings = read_version(program, checkout)
        detail = f"original file name {strings.get('OriginalFilename') or '(none)'}"
        for key, expected in WINDOWS_VERSION_STRINGS.items():
            if strings.get(key) != expected:
                findings.append({"kind": f"version resource {key}", "where": str(program),
                                 "value": f"{strings.get(key) or '(none)'}, not {expected}"})
    else:
        try:
            run = subprocess.run([str(program), "--version"], capture_output=True, text=True,
                                 timeout=60)
        except subprocess.TimeoutExpired as error:
            raise VerifyError(f"{program} --version did not answer within 60 s") from error
        answer = run.stdout.strip()
        detail = f"--version: {answer or '(nothing)'}"
        if run.returncode != 0 or not answer.startswith("VietBrowser "):
            findings.append({"kind": "--version", "where": str(program),
                             "value": f"exit {run.returncode}: {(answer or run.stderr.strip())[:200]}"})
    summary = f"{platform}: {PROGRAM[platform]}, {detail}"
    if stale.exists():
        summary += f"; {CHROMIUM_PROGRAM[platform]} present"
    return CheckResult("program", not findings, summary, findings)


def report(results: list[CheckResult], as_json: bool, limit: int) -> None:
    if as_json:
        print(json.dumps([asdict(r) for r in results], indent=2, ensure_ascii=False))
        return
    for r in results:
        print(f"{'PASS' if r.passed else 'FAIL'}  {r.check}: {r.summary}")
        for f in r.findings[:limit]:
            if r.check == "strings":
                print(f"      {f['lang']:6} {f['resource_id']:6} {','.join(f['names']) or '?'}: "
                      f"[{f['term']}] {f['text']}")
            else:
                print(f"      {f['kind']}: {f['where']}{' ' + f['value'] if f['value'] else ''}")
        if len(r.findings) > limit:
            print(f"      ... {len(r.findings) - limit} more (use --json for all)")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mode", nargs="?",
                        choices=["all", "strings", "keys", "currency", "catalogs", "traffic",
                                 "features", "agent", "brand", "program"], default="all")
    parser.add_argument("--target", default="linux-dev")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--pak", action="append", default=[], metavar="LANG=FILE")
    parser.add_argument("--names", action="append", type=Path, default=[], metavar="HEADER")
    parser.add_argument("--audit-file", type=Path, default=AUDIT_FILE)
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--limit", type=int, default=40, help="findings shown per check")
    parser.add_argument("--releases", type=Path, help="saved release dashboard answer (tests)")
    parser.add_argument("--today", type=date.fromisoformat, help="date of the check (tests)")
    parser.add_argument("--idle-minutes", type=float, default=10,
                        help="traffic test idle time (the spec says 10)")
    parser.add_argument("--browser", type=Path,
                        help="features: the browser executable (default: <out>/vietbrowser)")
    args = parser.parse_args(argv)
    try:
        root = Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser()
        out = args.out or root / "src" / "out" / args.target
        results = []
        if args.mode in ("all", "strings"):
            cfg = load_audit(args.audit_file)
            if args.pak:
                packs = dict(item.split("=", 1) for item in args.pak)
                packs = {lang: Path(p) for lang, p in packs.items()}
                headers = args.names
            else:
                packs, headers = build_inputs(out, cfg["languages"])
            results.append(check_strings(packs, headers, args.audit_file))
        if args.mode in ("all", "keys"):
            results.append(check_keys(out))
        if args.mode in ("all", "currency"):
            results.extend(check_currency(out, args.releases, args.today))
        if args.mode in ("all", "catalogs"):
            results.append(check_catalogs(out))
        if args.mode in ("all", "traffic"):
            results.append(check_traffic(out.name, args.idle_minutes))
        if args.mode in ("all", "features"):
            results.append(check_features(args.browser or out / "vietbrowser"))
        if args.mode in ("all", "agent"):
            results.append(check_agent(out))
        if args.mode in ("all", "brand"):
            results.append(check_brand(out, root / "src"))
        if args.mode in ("all", "program"):
            results.append(check_program(out, root / "src"))
    except (VerifyError, currency.CurrencyError, catalogs.CatalogError,
            security_features.FeatureError, brand.BrandError, OSError, ValueError) as error:
        print(f"verify.py: {error}", file=sys.stderr)
        return 2
    report(results, args.json, args.limit)
    return 0 if all(r.passed for r in results) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

#!/usr/bin/env python3
"""Requirement-to-test traceability with per-platform evidence (design D12).

Usage:
  trace.py [--strict] [--include-windows] [--change NAME] [--root DIR] [--no-write]
  trace.py fingerprint [--root DIR]

Inputs:
  - Scenarios: the delta specs of the change (openspec/changes/<change>/specs/*/spec.md). When the
    `openspec` CLI is on PATH, `openspec show <change> --json --deltas-only` is read as well and
    must list the same scenarios.
  - Scopes: docs/quality/validation-scope.md (platform-independent, windows-only; the default is
    engine-dependent).
  - Tests: `covers: <scenario key>` comments on the line(s) above a test. The test's path gives
    its level (LEVEL_RULES).
  - Results: .vb-results/<suite>.json written by `cargo xtask` runs. A suite counts only when its
    fingerprint equals the fingerprint of the current sources.
  - Manual procedures: docs/quality/manual-tests.md.

Output: docs/quality/traceability.md, with each scenario's tests by level and its status per
platform: verified, simulated-only, deferred or missing (n/a for windows-only scenarios on Linux).

Report mode fails only on malformed input (unknown keys, a `covers:` tag not on a test, a bad
scope or procedure entry). --strict (acceptance, AC2) also fails when a scenario has neither an
automated test nor a manual procedure, or when a covering test failed. Windows-only scenarios are
reported as deferred and are included in that check only with --include-windows (AC2 is
completed with the Windows work).
"""

from __future__ import annotations

import argparse
import dataclasses
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

DEFAULT_CHANGE = "establish-vietbrowser-foundation"

SCOPES = ("platform-independent", "engine-dependent", "windows-only")
DEFAULT_SCOPE = "engine-dependent"

# First matching prefix wins. Keep in step with L2_PACKAGES in xtask/src/steps.rs.
LEVEL_RULES = [
    ("crates/vb-engine-webkitgtk/tests/", "l3-linux"),
    ("crates/vb-engine-webview2/tests/", "l3-win"),
    ("tests/e2e-linux/", "l4-linux"),
    ("tests/e2e-windows/", "l4-win"),
    ("crates/vb-core/", "l2"),
    ("crates/vb-engine/", "l2"),
    ("crates/vb-engine-sim/", "l2"),
    ("crates/vb-app/", "l2"),
    ("ui/e2e/", "l2"),
    ("crates/", "l1"),
    ("xtask/", "l1"),
    ("ui/src/", "l1"),
    ("ui/tests/", "l1"),
    ("tools/", "l1"),
]
LEVEL_ORDER = ["l1", "l2", "l3-linux", "l4-linux", "m-linux", "l3-win", "l4-win", "m-win"]
SIMULATED_LEVELS = {"l1", "l2"}
REAL_LEVELS = {"linux": {"l3-linux", "l4-linux"}, "windows": {"l3-win", "l4-win"}}
MANUAL_LEVELS = {"m-linux": "linux", "m-win": "windows"}

# Tests are searched for `covers:` tags here.
SCAN_ROOTS = ["crates", "ui/src", "ui/tests", "ui/e2e", "tests", "xtask", "tools"]
SCAN_SUFFIXES = (".rs", ".ts", ".js", ".mjs", ".py")

# The sources whose state results are tied to.
FINGERPRINT_PATHS = [
    "Cargo.toml",
    "Cargo.lock",
    "rust-toolchain.toml",
    "deny.toml",
    "crates",
    "ui",
    "tests",
    "xtask",
    "locales",
]
EXCLUDED_DIRS = {
    "target",
    "node_modules",
    "dist",
    "dist-mock",
    "test-results",
    "playwright-report",
    ".vb-results",
    "corpus",
    "artifacts",
    "coverage",
    "__pycache__",
    ".svelte-kit",
}
EXCLUDED_SUFFIXES = (".pyc", ".log", ".swp", "~")


class TraceError(Exception):
    """Malformed input; fails every mode."""


def slug(text: str) -> str:
    """Kebab-case of a header: lower case, runs of other than letters and digits become `-`."""
    return re.sub(r"[\W_]+", "-", text.lower()).strip("-")


# ------------------------------------------------------------------------------------------------
# Fingerprint


def _walk(root: Path, rel: str):
    p = root / rel
    if p.is_file():
        yield rel
        return
    if not p.is_dir():
        return
    for dirpath, dirnames, filenames in os.walk(p):
        dirnames[:] = sorted(d for d in dirnames if d not in EXCLUDED_DIRS)
        for f in sorted(filenames):
            if f.endswith(EXCLUDED_SUFFIXES):
                continue
            full = Path(dirpath) / f
            if full.is_symlink() or not full.is_file():
                continue
            yield full.relative_to(root).as_posix()


def fingerprint(root: Path) -> str:
    h = hashlib.sha256()
    files = sorted({f for rel in FINGERPRINT_PATHS for f in _walk(root, rel)})
    for f in files:
        digest = hashlib.sha256((root / f).read_bytes()).hexdigest()
        h.update(f"{f}\0{digest}\n".encode())
    return h.hexdigest()


# ------------------------------------------------------------------------------------------------
# Scenarios


@dataclasses.dataclass
class Scenario:
    capability: str
    requirement: str
    name: str
    scope: str = DEFAULT_SCOPE

    @property
    def req_key(self) -> str:
        return f"{self.capability}/{slug(self.requirement)}"

    @property
    def key(self) -> str:
        return f"{self.req_key}#{slug(self.name)}"


def parse_specs(root: Path, change: str) -> list[Scenario]:
    specs = root / "openspec" / "changes" / change / "specs"
    if not specs.is_dir():
        raise TraceError(f"no delta specs at {specs.relative_to(root)}")
    out: list[Scenario] = []
    for spec in sorted(specs.glob("*/spec.md")):
        cap = spec.parent.name
        section = None
        req = None
        for line in spec.read_text(encoding="utf-8").splitlines():
            if line.startswith("## "):
                section = line[3:].strip().split()[0].upper()
                req = None
            elif line.startswith("### Requirement:"):
                req = line.split(":", 1)[1].strip()
            elif line.startswith("#### Scenario:"):
                if req is None:
                    raise TraceError(f"{spec}: scenario outside a requirement: {line}")
                if section == "REMOVED":
                    continue
                out.append(Scenario(cap, req, line.split(":", 1)[1].strip()))
    keys = [s.key for s in out]
    dups = sorted({k for k in keys if keys.count(k) > 1})
    if dups:
        raise TraceError(f"duplicate scenario keys: {', '.join(dups)}")
    return out


def openspec_scenarios(root: Path, change: str) -> set[tuple[str, str, str]] | None:
    exe = shutil.which("openspec")
    if not exe:
        return None
    try:
        out = subprocess.run(
            [exe, "show", change, "--json", "--deltas-only"],
            cwd=root,
            capture_output=True,
            text=True,
            timeout=120,
        )
    except (OSError, subprocess.TimeoutExpired):
        return None
    if out.returncode != 0:
        return None
    data = json.loads(out.stdout)
    return {
        (d["spec"], d["requirement"]["name"], s["name"])
        for d in data.get("deltas", [])
        if d.get("operation", "ADDED") != "REMOVED"
        for s in d["requirement"].get("scenarios", [])
    }


# ------------------------------------------------------------------------------------------------
# Scopes


def parse_scopes(text: str, scenarios: list[Scenario]) -> None:
    """Applies docs/quality/validation-scope.md to `scenarios` (in place)."""
    by_key = {s.key: s for s in scenarios}
    by_req: dict[str, list[Scenario]] = {}
    for s in scenarios:
        by_req.setdefault(s.req_key, []).append(s)
    section = None
    req_scope: dict[str, str] = {}
    scen_scope: dict[str, str] = {}
    errors = []
    for n, line in enumerate(text.splitlines(), 1):
        if line.startswith("## "):
            title = line[3:].strip()
            section = title if title in SCOPES else None
            continue
        m = re.match(r"^- `([^`]+)`", line)
        if not m or section is None:
            continue
        key = m.group(1)
        if section == DEFAULT_SCOPE:
            errors.append(f"line {n}: {key}: {DEFAULT_SCOPE} is the default; do not list it")
            continue
        target = scen_scope if "#" in key else req_scope
        known = by_key if "#" in key else by_req
        if key not in known:
            errors.append(f"line {n}: unknown key `{key}`")
        elif key in target:
            errors.append(f"line {n}: `{key}` listed twice")
        else:
            target[key] = section
    if errors:
        raise TraceError("validation-scope.md: " + "; ".join(errors))
    for s in scenarios:
        s.scope = scen_scope.get(s.key, req_scope.get(s.req_key, DEFAULT_SCOPE))


# ------------------------------------------------------------------------------------------------
# Tests


@dataclasses.dataclass
class Test:
    file: str
    name: str
    lang: str  # rust | ts | py
    keys: list[str]
    skipped: bool
    level: str
    outcomes: dict[str, str] = dataclasses.field(default_factory=dict)  # os -> outcome

    @property
    def label(self) -> str:
        return f"{self.file}::{self.name}"


def level_for(path: str) -> str | None:
    for prefix, level in LEVEL_RULES:
        if path.startswith(prefix):
            return level
    return None


COVERS = {
    "rust": re.compile(r"^\s*//\s*covers:\s*(.+?)\s*$"),
    "ts": re.compile(r"^\s*//\s*covers:\s*(.+?)\s*$"),
    "py": re.compile(r"^\s*#\s*covers:\s*(.+?)\s*$"),
}
PY_TEST = re.compile(r"^\s*def\s+(test\w*)\s*\(")
RUST_FN = re.compile(r"^\s*(?:pub(?:\([^)]*\))?\s+)?(?:async\s+)?fn\s+([A-Za-z_][A-Za-z0-9_]*)")
TS_TEST = re.compile(r"""^\s*(?:test|it)(?:\.(skip|fixme|only|todo))?\(\s*(['"`])(.*?)\2""")


def _parse_file(rel: str, text: str) -> list[Test]:
    lines = text.splitlines()
    lang = "rust" if rel.endswith(".rs") else "py" if rel.endswith(".py") else "ts"
    covers = COVERS[lang]
    comment = "#" if lang == "py" else "//"
    out = []
    i = 0
    while i < len(lines):
        m = covers.match(lines[i])
        if not m:
            i += 1
            continue
        start = i
        keys: list[str] = []
        while i < len(lines) and (m := covers.match(lines[i])):
            keys += [k for k in re.split(r"[,\s]+", m.group(1)) if k]
            i += 1
        skipped = False
        has_test_attr = False
        name = None
        while i < len(lines):
            line = lines[i].strip()
            if not line or line.startswith(comment):
                i += 1
                continue
            if lang == "py":
                if line.startswith("@"):
                    if "skip" in line or "expectedFailure" in line:
                        skipped = True
                    i += 1
                    continue
                pm = PY_TEST.match(lines[i])
                if pm:
                    name = pm.group(1)
            elif lang == "rust":
                if line.startswith("#["):
                    attr = line[2:]
                    if attr.startswith("ignore"):
                        skipped = True
                    if re.match(r"(?:[\w:]*::)?test\b|tokio::test|test_case|rstest", attr):
                        has_test_attr = True
                    i += 1
                    continue
                fm = RUST_FN.match(lines[i])
                if fm and has_test_attr:
                    name = fm.group(1)
            else:
                tm = TS_TEST.match(lines[i])
                if tm:
                    name = tm.group(3)
                    skipped = tm.group(1) in ("skip", "fixme", "todo")
            break
        if name is None:
            raise TraceError(f"{rel}:{start + 1}: `covers:` is not directly above a test")
        level = level_for(rel)
        if level is None:
            raise TraceError(f"{rel}:{start + 1}: no test level for this path (LEVEL_RULES)")
        out.append(Test(rel, name, lang, keys, skipped, level))
    return out


def scan_tests(root: Path) -> list[Test]:
    tests: list[Test] = []
    for base in SCAN_ROOTS:
        for rel in _walk(root, base):
            if not rel.endswith(SCAN_SUFFIXES) or rel.endswith(".d.ts"):
                continue
            text = (root / rel).read_text(encoding="utf-8", errors="replace")
            if "covers:" in text:
                tests.extend(_parse_file(rel, text))
    return tests


# ------------------------------------------------------------------------------------------------
# Results


@dataclasses.dataclass
class Suite:
    name: str
    os: str
    environment: str
    platform: str
    counted: bool
    reason: str
    tests: dict[str, str]


def load_suites(root: Path, current_fp: str) -> list[Suite]:
    out = []
    d = root / ".vb-results"
    for f in sorted(d.glob("*.json")) if d.is_dir() else []:
        if f.name.endswith(".report.json"):
            continue
        try:
            data = json.loads(f.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as e:
            raise TraceError(f"{f.relative_to(root)}: {e}") from e
        fp = data.get("fingerprint")
        counted = fp == current_fp
        reason = "current sources" if counted else "recorded for other sources; not counted"
        out.append(
            Suite(
                data.get("suite", f.stem),
                data.get("os", "unknown"),
                data.get("environment", "unknown"),
                data.get("platform", "unknown"),
                counted,
                reason,
                dict(data.get("tests", {})),
            )
        )
    return out


def _rust_package(root: Path, file: str) -> str:
    p = (root / file).parent
    while p != root and p != p.parent:
        if (p / "Cargo.toml").is_file():
            return p.relative_to(root).as_posix()
        p = p.parent
    return ""


TEMPLATE_PART = re.compile(r"\$\{[^}]*\}")


def _title_matches(title: str, name: str) -> bool:
    """A test title, where a template-literal part (`${lang}`) matches any text."""
    if "${" not in title:
        return name == title
    parts = TEMPLATE_PART.split(title)
    return re.fullmatch(".+?".join(re.escape(p) for p in parts), name) is not None


def _matches(root: Path, test: Test, result_id: str) -> bool:
    src, _, name = result_id.partition("::")
    if test.lang == "ts":
        return src == test.file and _title_matches(test.name, name)
    if test.lang == "py":
        return src == test.file and name == test.name
    if name.rsplit("::", 1)[-1] != test.name:
        return False
    pkg = _rust_package(root, test.file)
    prefix = f"{pkg}/" if pkg else ""
    rel = test.file[len(prefix):]
    category = rel.split("/", 1)[0]  # src | tests | benches ...
    if not src.startswith(f"{prefix}{category}/"):
        return False
    if category == "tests":
        parts = rel.split("/")
        if len(parts) == 2:
            return src == test.file
        return src == f"{prefix}tests/{parts[1]}/main.rs"
    return True


def attach_outcomes(root: Path, tests: list[Test], suites: list[Suite]) -> None:
    rank = {"failed": 3, "passed": 2, "skipped": 1}
    for t in tests:
        for s in suites:
            if not s.counted:
                continue
            found = [o for rid, o in s.tests.items() if _matches(root, t, rid)]
            if not found:
                continue
            outcome = "failed" if "failed" in found else (
                "passed" if all(o == "passed" for o in found) else "skipped"
            )
            prev = t.outcomes.get(s.os)
            if prev is None or rank[outcome] > rank[prev]:
                t.outcomes[s.os] = outcome


# ------------------------------------------------------------------------------------------------
# Manual procedures


@dataclasses.dataclass
class Procedure:
    pid: str
    title: str
    level: str
    keys: list[str]
    last_result: str | None  # pass | fail | None

    @property
    def platform(self) -> str:
        return MANUAL_LEVELS[self.level]


def parse_procedures(text: str) -> list[Procedure]:
    out: list[Procedure] = []
    blocks = re.split(r"^## (?=M-)", text, flags=re.M)[1:]
    for block in blocks:
        head, _, body = block.partition("\n")
        m = re.match(r"^(M-[A-Z0-9-]+):\s*(.+)$", head.strip())
        if not m:
            raise TraceError(f"manual-tests.md: bad procedure heading `## {head.strip()}`")
        pid, title = m.groups()
        lm = re.search(r"^- \*\*Level:\*\*\s*(\S+)", body, flags=re.M)
        if not lm or lm.group(1) not in MANUAL_LEVELS:
            raise TraceError(f"manual-tests.md: {pid}: Level must be one of {sorted(MANUAL_LEVELS)}")
        cm = re.search(r"^- \*\*Covers:\*\*(.+)$", body, flags=re.M)
        keys = re.findall(r"`([^`]+)`", cm.group(1)) if cm else []
        if not keys:
            raise TraceError(f"manual-tests.md: {pid}: no Covers keys")
        last = None
        for row in re.findall(r"^\|(.+)\|\s*$", body, flags=re.M):
            cells = [c.strip() for c in row.split("|")]
            if len(cells) >= 4 and cells[3].lower() in ("pass", "fail"):
                last = cells[3].lower()
        out.append(Procedure(pid, title.strip(), lm.group(1), keys, last))
    ids = [p.pid for p in out]
    dups = sorted({i for i in ids if ids.count(i) > 1})
    if dups:
        raise TraceError(f"manual-tests.md: duplicate procedure ids: {', '.join(dups)}")
    return out


# ------------------------------------------------------------------------------------------------
# Statuses


def status(scenario: Scenario, tests: list[Test], procs: list[Procedure], platform: str) -> str:
    if platform == "linux" and scenario.scope == "windows-only":
        return "n/a"
    real = any(
        t.level in REAL_LEVELS[platform] and t.outcomes.get(platform) == "passed" for t in tests
    ) or any(p.platform == platform and p.last_result == "pass" for p in procs)
    simulated = any(
        t.level in SIMULATED_LEVELS and t.outcomes.get(platform) == "passed" for t in tests
    )
    if real:
        return "verified"
    if scenario.scope == "platform-independent" and simulated:
        return "verified"
    if platform == "windows":
        return "deferred"
    if simulated:
        return "simulated-only"
    return "missing"


@dataclasses.dataclass
class Row:
    scenario: Scenario
    tests: list[Test]
    procs: list[Procedure]
    linux: str
    windows: str

    @property
    def traced(self) -> bool:
        # An ignored test (for example a benchmark) traces only if a recorded run passed it.
        return any(
            not t.skipped or "passed" in t.outcomes.values() for t in self.tests
        ) or bool(self.procs)


def evaluate(scenarios, tests, procs) -> tuple[list[Row], list[str]]:
    keys = {s.key for s in scenarios}
    errors = []
    for t in tests:
        for k in t.keys:
            if k not in keys:
                errors.append(f"{t.file}: test `{t.name}` covers unknown scenario `{k}`")
    for p in procs:
        for k in p.keys:
            if k not in keys:
                errors.append(f"manual-tests.md: {p.pid} covers unknown scenario `{k}`")
    rows = []
    for s in scenarios:
        ts = sorted((t for t in tests if s.key in t.keys), key=lambda t: (LEVEL_ORDER.index(t.level), t.label))
        ps = sorted((p for p in procs if s.key in p.keys), key=lambda p: p.pid)
        rows.append(Row(s, ts, ps, status(s, ts, ps, "linux"), status(s, ts, ps, "windows")))
    return rows, errors


def check_invariants(rows: list[Row]) -> None:
    """No simulated-only or deferred evidence is ever reported as verified."""
    for r in rows:
        for platform, st in (("linux", r.linux), ("windows", r.windows)):
            if st != "verified":
                continue
            real = any(
                t.level in REAL_LEVELS[platform] and t.outcomes.get(platform) == "passed"
                for t in r.tests
            ) or any(p.platform == platform and p.last_result == "pass" for p in r.procs)
            sim = any(
                t.level in SIMULATED_LEVELS and t.outcomes.get(platform) == "passed"
                for t in r.tests
            )
            ok = real or (r.scenario.scope == "platform-independent" and sim)
            if not ok:
                raise AssertionError(f"{r.scenario.key} reported verified on {platform} without evidence")


# ------------------------------------------------------------------------------------------------
# Report

STATUS_COLUMNS = ["verified", "simulated-only", "deferred", "missing", "n/a"]


def _test_cell(t: Test) -> str:
    recorded = ", ".join(f"{o} on {os_}" for os_, o in sorted(t.outcomes.items()))
    if t.skipped:
        outcome = f"ignored by default; {recorded}" if recorded else "skipped in code"
    else:
        outcome = recorded or "not run"
    return f"{t.level.upper()} `{t.label}` ({outcome})"


def render(change: str, rows: list[Row], suites: list[Suite], include_windows: bool) -> str:
    out = [
        "# Traceability",
        "",
        "<!-- Generated by tools/trace/trace.py; do not edit. Run `cargo xtask trace` or `cargo xtask check`. -->",
        "",
        f"Scenarios come from the delta specs of `{change}`. Tests declare coverage with `covers:` tags; "
        "a test's path gives its level. Results count only when recorded by `cargo xtask` for the current "
        "sources (design D12). Scopes are in `validation-scope.md`, manual procedures in `manual-tests.md`.",
        "",
        "Statuses per platform:",
        "",
        "- `verified`: platform-independent scenario with a passing L1/L2 test on that platform, or any "
        "scenario with passing real-engine (L3/L4) or manual evidence from that platform.",
        "- `simulated-only`: engine-dependent scenario with passing L1/L2 (simulated) evidence only. "
        "Not verified on any platform.",
        "- `deferred`: the platform's validation has not run (Windows), or the scenario is Windows-only.",
        "- `missing`: no passing evidence on this platform.",
        "- `n/a`: Windows-only scenario on Linux.",
        "",
        "## Evidence",
        "",
    ]
    if suites:
        out += ["| Suite | OS | Platform | Environment | Tests | Counted |", "|---|---|---|---|---|---|"]
        for s in suites:
            out.append(
                f"| {s.name} | {s.os} | {s.platform} | {s.environment} | {len(s.tests)} | "
                f"{'yes' if s.counted else 'no: ' + s.reason} |"
            )
    else:
        out.append("No recorded results: every automated test counts as not run.")
    out += ["", "## Summary", "", "| Platform | " + " | ".join(STATUS_COLUMNS) + " |",
            "|---|" + "---|" * len(STATUS_COLUMNS)]
    for platform in ("linux", "windows"):
        counts = [sum(1 for r in rows if getattr(r, platform) == c) for c in STATUS_COLUMNS]
        out.append(f"| {platform.capitalize()} | " + " | ".join(str(c) for c in counts) + " |")
    untraced = [r for r in rows if not r.traced]
    untraced_win = [r for r in untraced if r.scenario.scope == "windows-only"]
    scopes = {sc: sum(1 for r in rows if r.scenario.scope == sc) for sc in SCOPES}
    windows_evidence = any(
        o == "passed" for r in rows for t in r.tests for os_, o in t.outcomes.items() if os_ == "windows"
    ) or any(p.platform == "windows" and p.last_result for r in rows for p in r.procs)
    out += [
        "",
        f"- Scenarios: {len(rows)} ({', '.join(f'{v} {k}' for k, v in scopes.items())}).",
        f"- Without an automated test or a manual procedure: {len(untraced)}"
        + (f" ({len(untraced_win)} windows-only, checked by `--strict --include-windows`)" if untraced_win and not include_windows else "")
        + ".",
    ]
    if windows_evidence:
        out.append("- Windows acceptance (M1-W): Windows evidence is recorded; acceptance is decided by the "
                   "Windows gates (tasks 6.x, 7.4-7.8), not by this report.")
    else:
        out.append("- Windows acceptance (M1-W): **deferred**. No Windows validation has run, so nothing "
                   "is reported as passed on Windows.")
    out.append("")
    by_cap: dict[str, list[Row]] = {}
    for r in rows:
        by_cap.setdefault(r.scenario.capability, []).append(r)
    for cap in sorted(by_cap):
        out += [f"## {cap}", ""]
        current_req = None
        for r in by_cap[cap]:
            if r.scenario.requirement != current_req:
                current_req = r.scenario.requirement
                out += ["", f"### {current_req}", "", "| Scenario | Scope | Tests | Manual | Linux | Windows |",
                        "|---|---|---|---|---|---|"]
            tests = "<br>".join(_test_cell(t) for t in r.tests) or "-"
            procs = "<br>".join(
                f"{p.pid} ({p.level}, {p.last_result or 'not run'})" for p in r.procs
            ) or "-"
            out.append(
                f"| {r.scenario.name}<br>`#{slug(r.scenario.name)}` | {r.scenario.scope} | {tests} | "
                f"{procs} | {r.linux} | {r.windows} |"
            )
        out.append("")
    return "\n".join(out).rstrip() + "\n"


# ------------------------------------------------------------------------------------------------


def run(root: Path, change: str, strict: bool, include_windows: bool, write: bool,
        use_openspec: bool = True) -> int:
    scenarios = parse_specs(root, change)
    if use_openspec:
        cli = openspec_scenarios(root, change)
        if cli is not None:
            mine = {(s.capability, s.requirement, s.name) for s in scenarios}
            if cli != mine:
                diff = sorted(cli ^ mine)[:5]
                raise TraceError(f"spec files and `openspec show` disagree, e.g. {diff}")
    quality = root / "docs" / "quality"
    scope_file = quality / "validation-scope.md"
    if not scope_file.is_file():
        raise TraceError("docs/quality/validation-scope.md is missing")
    parse_scopes(scope_file.read_text(encoding="utf-8"), scenarios)
    manual = quality / "manual-tests.md"
    procs = parse_procedures(manual.read_text(encoding="utf-8")) if manual.is_file() else []
    tests = scan_tests(root)
    suites = load_suites(root, fingerprint(root))
    attach_outcomes(root, tests, suites)
    rows, errors = evaluate(scenarios, tests, procs)
    if errors:
        raise TraceError("; ".join(errors))
    check_invariants(rows)
    report = render(change, rows, suites, include_windows)
    if write:
        (quality / "traceability.md").write_text(report, encoding="utf-8")

    def count(platform, st):
        return sum(1 for r in rows if getattr(r, platform) == st)

    print(
        f"trace: {len(rows)} scenarios, {len(tests)} tagged tests, {len(procs)} manual procedures, "
        f"{sum(1 for s in suites if s.counted)}/{len(suites)} result suites counted"
    )
    for platform in ("linux", "windows"):
        print(f"trace: {platform}: " + ", ".join(f"{count(platform, c)} {c}" for c in STATUS_COLUMNS))
    failures = []
    for r in rows:
        if not r.traced and (include_windows or r.scenario.scope != "windows-only"):
            failures.append(f"{r.scenario.key}: no automated test and no manual procedure")
        for t in r.tests:
            if "failed" in t.outcomes.values():
                failures.append(f"{r.scenario.key}: test {t.label} failed")
    if strict:
        for f in failures:
            print(f"trace: STRICT: {f}", file=sys.stderr)
        if failures:
            print(f"trace: strict: {len(failures)} problem(s)", file=sys.stderr)
            return 1
        print("trace: strict: every scenario is traced")
    elif failures:
        print(f"trace: report mode: {len(failures)} scenario(s) not yet traced or failing (see traceability.md)")
    return 0


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("command", nargs="?", choices=["report", "fingerprint"], default="report")
    ap.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    ap.add_argument("--change", default=DEFAULT_CHANGE)
    ap.add_argument("--strict", action="store_true")
    ap.add_argument("--include-windows", action="store_true")
    ap.add_argument("--no-write", action="store_true")
    ap.add_argument("--no-openspec", action="store_true", help="do not cross-check with the openspec CLI")
    a = ap.parse_args(argv)
    root = a.root.resolve()
    if a.command == "fingerprint":
        print(fingerprint(root))
        return 0
    try:
        return run(root, a.change, a.strict, a.include_windows, not a.no_write, not a.no_openspec)
    except TraceError as e:
        print(f"trace: error: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

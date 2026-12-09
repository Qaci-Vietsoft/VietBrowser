"""Tests for tools/trace (task 2.20). Run: python3 -m unittest discover -s tools/trace"""

from __future__ import annotations

import io
import json
import sys
import tempfile
import textwrap
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import trace as tr  # noqa: E402  (tools/trace/trace.py, not the standard library module)

assert hasattr(tr, "fingerprint"), "imported the standard library trace module"

CHANGE = "demo"

SPEC = """\
# Spec Delta: demo

## ADDED Requirements

### Requirement: Thing works
Text.

#### Scenario: Engine behaviour
- **WHEN** x
- **THEN** y

#### Scenario: Pure logic
- **WHEN** x
- **THEN** y

#### Scenario: Windows feature
- **WHEN** x
- **THEN** y

#### Scenario: Letter đ folded
- **WHEN** x
- **THEN** y

### Requirement: Real engine
Text.

#### Scenario: Navigates
- **WHEN** x
- **THEN** y
"""

SCOPE = """\
# Validation scope

- `demo/thing-works#pure-logic`: not in a section, ignored

## platform-independent

- `demo/thing-works#pure-logic`: logic

## windows-only

- `demo/thing-works#windows-feature`: Windows
"""

SIM_TEST = """\
// covers: demo/thing-works#engine-behaviour
// covers: demo/thing-works#pure-logic
#[test]
fn simulated() {}

// covers: demo/real-engine#navigates
#[test]
fn simulated_navigation() {}

// covers: demo/thing-works#letter-đ-folded
#[test]
#[ignore = "not ready"]
fn ignored() {}
"""

REAL_TEST = """\
// covers: demo/real-engine#navigates
#[test]
fn real_navigation() {}
"""


class Repo:
    def __init__(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.write(f"openspec/changes/{CHANGE}/specs/demo/spec.md", SPEC)
        self.write("docs/quality/validation-scope.md", SCOPE)
        self.write("crates/vb-core/Cargo.toml", "[package]\nname = \"vb-core\"\n")
        self.write("crates/vb-core/tests/sim.rs", SIM_TEST)
        self.write("crates/vb-engine-webkitgtk/Cargo.toml", "[package]\nname = \"w\"\n")
        self.write("crates/vb-engine-webkitgtk/tests/real.rs", REAL_TEST)

    def write(self, rel: str, text: str) -> None:
        p = self.root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")

    def results(self, suite: str, tests: dict, fp: str | None = None, os_: str = "linux") -> None:
        doc = {
            "suite": suite,
            "os": os_,
            "environment": "host",
            "platform": "Ubuntu 22.04",
            "fingerprint": fp if fp is not None else tr.fingerprint(self.root),
            "tests": tests,
        }
        self.write(f".vb-results/{suite}.json", json.dumps(doc))

    def run(self, strict=False, include_windows=False):
        out, err = io.StringIO(), io.StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            code = tr.run(self.root, CHANGE, strict, include_windows, True, use_openspec=False)
        report = (self.root / "docs/quality/traceability.md").read_text(encoding="utf-8")
        return code, report, out.getvalue() + err.getvalue()

    def rows(self):
        scenarios = tr.parse_specs(self.root, CHANGE)
        tr.parse_scopes((self.root / "docs/quality/validation-scope.md").read_text(), scenarios)
        tests = tr.scan_tests(self.root)
        tr.attach_outcomes(self.root, tests, tr.load_suites(self.root, tr.fingerprint(self.root)))
        procs_file = self.root / "docs/quality/manual-tests.md"
        procs = tr.parse_procedures(procs_file.read_text()) if procs_file.exists() else []
        rows, errors = tr.evaluate(scenarios, tests, procs)
        self.assert_no_errors = errors
        return {r.scenario.key: r for r in rows}

    def close(self) -> None:
        self._tmp.cleanup()


SIM_PASSED = {
    "crates/vb-core/tests/sim.rs::simulated": "passed",
    "crates/vb-core/tests/sim.rs::simulated_navigation": "passed",
    "crates/vb-core/tests/sim.rs::ignored": "skipped",
}


class TraceTests(unittest.TestCase):
    def setUp(self) -> None:
        self.repo = Repo()

    def tearDown(self) -> None:
        self.repo.close()

    def test_slugs_follow_the_headers(self):
        self.assertEqual(tr.slug("Letter đ folded"), "letter-đ-folded")
        self.assertEqual(
            tr.slug("In-process protocol access is core-only"),
            "in-process-protocol-access-is-core-only",
        )
        self.assertEqual(tr.slug("Navigate to https URL"), "navigate-to-https-url")

    # covers: engine-host/engine-abstraction-for-testing#simulated-evidence-is-labelled
    def test_engine_dependent_scenario_covered_only_at_l2_is_simulated_only(self):
        self.repo.results("rust", SIM_PASSED)
        rows = self.repo.rows()
        r = rows["demo/thing-works#engine-behaviour"]
        self.assertEqual(r.scenario.scope, "engine-dependent")
        self.assertEqual((r.linux, r.windows), ("simulated-only", "deferred"))
        # The same L2 test verifies a platform-independent scenario on Linux.
        self.assertEqual(rows["demo/thing-works#pure-logic"].linux, "verified")
        code, report, _ = self.repo.run()
        self.assertEqual(code, 0)
        self.assertIn("| engine-dependent | L2 `crates/vb-core/tests/sim.rs::simulated` (passed on linux) | - | simulated-only | deferred |", report)

    def test_real_engine_evidence_verifies_on_linux_only(self):
        self.repo.results("rust", SIM_PASSED)
        self.repo.results("l3-linux", {"crates/vb-engine-webkitgtk/tests/real.rs::real_navigation": "passed"})
        r = self.repo.rows()["demo/real-engine#navigates"]
        self.assertEqual((r.linux, r.windows), ("verified", "deferred"))

    # covers: engine-host/platform-engine-adapters#deferred-platform-not-reported-as-passed
    def test_windows_only_scenarios_and_windows_acceptance_are_deferred(self):
        self.repo.results("rust", SIM_PASSED)
        self.repo.results("l3-linux", {"crates/vb-engine-webkitgtk/tests/real.rs::real_navigation": "passed"})
        rows = self.repo.rows()
        win = rows["demo/thing-works#windows-feature"]
        self.assertEqual((win.linux, win.windows), ("n/a", "deferred"))
        # No scenario is verified on Windows without Windows evidence, whatever passed on Linux.
        self.assertTrue(all(r.windows == "deferred" for r in rows.values()))
        _, report, _ = self.repo.run()
        self.assertIn("Windows acceptance (M1-W): **deferred**", report)
        self.assertIn("| Windows | 0 | 0 | 5 | 0 | 0 |", report)

    def test_stale_results_are_not_counted(self):
        self.repo.results("rust", SIM_PASSED, fp="0" * 64)
        rows = self.repo.rows()
        self.assertEqual(rows["demo/thing-works#pure-logic"].linux, "missing")
        self.assertEqual(rows["demo/thing-works#engine-behaviour"].linux, "missing")
        _, report, _ = self.repo.run()
        self.assertIn("| rust | linux | Ubuntu 22.04 | host | 3 | no: recorded for other sources; not counted |", report)

    def test_changing_a_source_file_invalidates_results(self):
        self.repo.results("rust", SIM_PASSED)
        self.repo.write("crates/vb-core/src/lib.rs", "// changed\n")
        self.assertEqual(self.repo.rows()["demo/thing-works#pure-logic"].linux, "missing")

    def test_build_outputs_do_not_invalidate_results(self):
        self.repo.results("rust", SIM_PASSED)
        for rel in ("ui/dist/index.html", "ui/dist-mock/index.html", "ui/test-results/x.json",
                    "crates/vb-core/target/debug/x", "tools/trace/__pycache__/x.pyc"):
            self.repo.write(rel, "built\n")
        self.assertEqual(self.repo.rows()["demo/thing-works#pure-logic"].linux, "verified")

    def test_tests_without_results_are_not_run(self):
        rows = self.repo.rows()
        self.assertEqual(rows["demo/thing-works#pure-logic"].linux, "missing")
        _, report, _ = self.repo.run()
        self.assertIn("(not run)", report)

    def test_strict_fails_without_test_or_procedure(self):
        self.repo.results("rust", SIM_PASSED)
        code, _, out = self.repo.run(strict=True)
        self.assertEqual(code, 1)
        # The only covering test of `letter-đ-folded` is #[ignore]d: not traced.
        self.assertIn("demo/thing-works#letter-đ-folded: no automated test and no manual procedure", out)
        # Windows-only scenarios are checked only with --include-windows.
        self.assertNotIn("windows-feature", out)
        code, _, out = self.repo.run(strict=True, include_windows=True)
        self.assertIn("demo/thing-works#windows-feature: no automated test", out)

    def test_ignored_test_counts_only_when_a_recorded_run_passed_it(self):
        self.repo.results("rust", SIM_PASSED)
        row = self.repo.rows()["demo/thing-works#letter-đ-folded"]
        self.assertFalse(row.traced)
        self.repo.results("perf", {"crates/vb-core/tests/sim.rs::ignored": "passed"})
        row = self.repo.rows()["demo/thing-works#letter-đ-folded"]
        self.assertTrue(row.traced)
        self.assertEqual(row.linux, "simulated-only")
        _, report, _ = self.repo.run()
        self.assertIn("`crates/vb-core/tests/sim.rs::ignored` (ignored by default; passed on linux)", report)

    def test_manual_procedure_traces_and_verifies_on_its_platform(self):
        self.repo.results("rust", SIM_PASSED)
        self.repo.write(
            "docs/quality/manual-tests.md",
            textwrap.dedent(
                """\
                # Manual

                ## M-LINUX-01: Folding by hand

                - **Level:** m-linux
                - **Covers:** `demo/thing-works#letter-đ-folded`

                | Date | Commit | Environment | Result | Tester |
                |---|---|---|---|---|
                | 2026-12-01 | abc | host | fail | t |
                | 2026-12-02 | abd | host | pass | t |

                ## M-WIN-01: Windows feature by hand

                - **Level:** m-win
                - **Covers:** `demo/thing-works#windows-feature`
                """
            ),
        )
        rows = self.repo.rows()
        self.assertEqual(rows["demo/thing-works#letter-đ-folded"].linux, "verified")
        # Written but not run: traced, still deferred.
        self.assertEqual(rows["demo/thing-works#windows-feature"].windows, "deferred")
        self.assertTrue(rows["demo/thing-works#windows-feature"].traced)
        code, _, out = self.repo.run(strict=True, include_windows=True)
        self.assertEqual(code, 0, out)

    def test_failed_covering_test_fails_strict(self):
        self.repo.write("crates/vb-core/tests/sim.rs", SIM_TEST.replace('#[ignore = "not ready"]\n', ""))
        self.repo.results("rust", {**SIM_PASSED, "crates/vb-core/tests/sim.rs::simulated": "failed"})
        rows = self.repo.rows()
        self.assertEqual(rows["demo/thing-works#pure-logic"].linux, "missing")
        code, _, out = self.repo.run(strict=True)
        self.assertEqual(code, 1)
        self.assertIn("test crates/vb-core/tests/sim.rs::simulated failed", out)

    def test_unknown_key_is_an_error(self):
        self.repo.write("crates/vb-core/tests/typo.rs", "// covers: demo/thing-works#engine-behavior\n#[test]\nfn t() {}\n")
        with self.assertRaisesRegex(tr.TraceError, "unknown scenario `demo/thing-works#engine-behavior`"):
            self.repo.run()

    def test_covers_tag_must_sit_on_a_test(self):
        self.repo.write("crates/vb-core/tests/bad.rs", "// covers: demo/thing-works#pure-logic\nfn helper() {}\n")
        with self.assertRaisesRegex(tr.TraceError, "not directly above a test"):
            self.repo.run()

    def test_scope_file_rejects_unknown_and_duplicate_keys(self):
        self.repo.write("docs/quality/validation-scope.md", SCOPE + "- `demo/nope#x`: x\n")
        with self.assertRaisesRegex(tr.TraceError, "unknown key `demo/nope#x`"):
            self.repo.run()
        self.repo.write(
            "docs/quality/validation-scope.md",
            SCOPE + "\n## platform-independent\n\n- `demo/thing-works#pure-logic`: again\n",
        )
        with self.assertRaisesRegex(tr.TraceError, "listed twice"):
            self.repo.run()

    def test_requirement_key_scopes_all_its_scenarios(self):
        self.repo.write("docs/quality/validation-scope.md", "## platform-independent\n\n- `demo/real-engine`: x\n")
        self.assertEqual(self.repo.rows()["demo/real-engine#navigates"].scenario.scope, "platform-independent")

    def test_typescript_tests_and_skips(self):
        self.repo.write(
            "ui/src/a.test.ts",
            "// covers: demo/thing-works#pure-logic\ntest('pure logic works', () => {});\n"
            "// covers: demo/real-engine#navigates\ntest.skip(\"later\", () => {});\n",
        )
        self.repo.results("vitest", {"ui/src/a.test.ts::pure logic works": "passed"})
        tests = {t.name: t for t in tr.scan_tests(self.repo.root)}
        self.assertEqual(tests["pure logic works"].level, "l1")
        self.assertTrue(tests["later"].skipped)
        self.assertEqual(self.repo.rows()["demo/thing-works#pure-logic"].linux, "verified")

    def test_templated_test_titles_need_every_instance_to_pass(self):
        self.repo.write(
            "ui/src/a.test.ts",
            "for (const l of ['vi', 'en']) {\n"
            "  // covers: demo/thing-works#pure-logic\n"
            "  test(`works (${l})`, () => {});\n}\n",
        )
        ok = {"ui/src/a.test.ts::works (vi)": "passed", "ui/src/a.test.ts::works (en)": "passed"}
        self.repo.results("vitest", ok)
        self.assertEqual(self.repo.rows()["demo/thing-works#pure-logic"].linux, "verified")
        self.repo.results("vitest", {**ok, "ui/src/a.test.ts::works (en)": "failed"})
        self.assertEqual(self.repo.rows()["demo/thing-works#pure-logic"].linux, "missing")
        code, _, out = self.repo.run(strict=True)
        self.assertEqual(code, 1)
        self.assertIn("ui/src/a.test.ts::works (${l}) failed", out)
        self.repo.results("vitest", {"ui/src/a.test.ts::other (vi)": "passed"})
        self.assertEqual(self.repo.rows()["demo/thing-works#pure-logic"].linux, "missing")

    def test_report_is_deterministic(self):
        self.repo.results("rust", SIM_PASSED)
        _, first, _ = self.repo.run()
        _, second, _ = self.repo.run()
        self.assertEqual(first, second)

    def test_invariant_rejects_verified_without_evidence(self):
        rows = list(self.repo.rows().values())
        rows[0].linux = "verified"
        with self.assertRaises(AssertionError):
            tr.check_invariants(rows)


if __name__ == "__main__":
    unittest.main()

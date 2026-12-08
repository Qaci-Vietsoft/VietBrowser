//! Local development entry points for VietBrowser (design D13).
//!
//! `cargo xtask <command>`:
//! - `doctor`                 report tool versions and missing system packages
//! - `check`                  the local gate: fmt, clippy, deny, L1/L2, UI, drift, i18n, config scan, trace
//! - `test --level <level>`   l1 | l2 | l3-linux | l4-linux | all-linux | l3-win | l4-win | l1-mac | l2-mac
//! - `trace [--strict]`       requirement-to-test traceability report (design D12)
//! - `fuzz [--runs N]`        command-router fuzzing (AC4)
//! - `perf`                   informational performance runs (AC8-L)
//! - `release-verify`         forbidden configuration scan and debug-endpoint probe (AC5-L)
//! - `devenv <build|run ...>` the reproducible Ubuntu 22.04 container (design D13)
//!
//! Exit codes: 0 pass, 1 failure, 2 usage error, 3 DEFERRED (needs a platform or
//! infrastructure that is not available), 4 BLOCKED (missing local prerequisites).
//! A deferred or blocked level is never reported as passed.
#![forbid(unsafe_code)]

mod results;
mod steps;

use std::process::ExitCode;

#[cfg(test)]
use steps::Outcome;
use steps::Report;

const USAGE: &str = "usage: cargo xtask <doctor|check|test --level <level>|trace [--strict]|fuzz [--runs N]|perf|release-verify|devenv <build|run CMD...|check>>";

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let Some((cmd, rest)) = args.split_first() else {
        eprintln!("{USAGE}");
        return ExitCode::from(2);
    };
    let mut report = Report::new(cmd);
    match cmd.as_str() {
        "doctor" => steps::doctor(&mut report),
        "check" => steps::check(&mut report),
        "test" => match parse_level(rest) {
            Some(level) => steps::test_level(&mut report, &level),
            None => {
                eprintln!("{USAGE}");
                return ExitCode::from(2);
            }
        },
        "trace" => steps::trace(&mut report, rest.iter().any(|a| a == "--strict")),
        "fuzz" => {
            let runs = rest
                .iter()
                .position(|a| a == "--runs")
                .and_then(|i| rest.get(i + 1))
                .and_then(|n| n.parse::<u64>().ok())
                .unwrap_or(1_000_000);
            steps::fuzz(&mut report, runs);
        }
        "perf" => steps::perf(&mut report),
        "release-verify" => steps::release_verify(&mut report),
        "devenv" => steps::devenv(&mut report, rest),
        "-h" | "--help" | "help" => {
            println!("{USAGE}");
            return ExitCode::SUCCESS;
        }
        other => {
            eprintln!("unknown command `{other}`\n{USAGE}");
            return ExitCode::from(2);
        }
    }
    let code = report.finish();
    ExitCode::from(code)
}

fn parse_level(rest: &[String]) -> Option<String> {
    let i = rest.iter().position(|a| a == "--level")?;
    rest.get(i + 1).cloned()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn devenv_target_volume_is_per_checkout() {
        use std::path::Path;
        let a = steps::target_volume(Path::new("/home/u/wb"));
        assert_eq!(a, steps::target_volume(Path::new("/home/u/wb")));
        assert_ne!(
            a,
            steps::target_volume(Path::new("/home/u/wb/.claude/worktrees/g3"))
        );
        assert!(a.starts_with("vietbrowser-devenv-target-"));
        assert_eq!(a.len(), "vietbrowser-devenv-target-".len() + 8);
    }

    #[test]
    fn deferred_is_never_success() {
        let mut r = Report::new("t");
        r.record("x", Outcome::Deferred("needs Windows".into()));
        assert_eq!(r.finish(), 3);
    }

    #[test]
    fn failure_dominates() {
        let mut r = Report::new("t");
        r.record("a", Outcome::Deferred("x".into()));
        r.record("b", Outcome::Fail("boom".into()));
        r.record("c", Outcome::Pass);
        assert_eq!(r.finish(), 1);
    }

    #[test]
    fn blocked_over_deferred() {
        let mut r = Report::new("t");
        r.record("a", Outcome::Deferred("x".into()));
        r.record("b", Outcome::Blocked("missing xvfb".into()));
        assert_eq!(r.finish(), 4);
    }

    #[test]
    fn protocol_drift_comparison_detects_stale_bindings() {
        let base = std::env::temp_dir().join(format!("xtask-diff-{}", std::process::id()));
        let (a, b) = (base.join("gen"), base.join("committed"));
        for d in [&a, &b] {
            std::fs::create_dir_all(d.join("serde_json")).unwrap();
            std::fs::write(d.join("TabId.ts"), "export type TabId = number;\n").unwrap();
            std::fs::write(
                d.join("serde_json/JsonValue.ts"),
                "export type JsonValue = null;\n",
            )
            .unwrap();
        }
        assert_eq!(steps::diff_dirs(&a, &b), Ok(()));
        // A changed file in a subdirectory is drift.
        std::fs::write(
            b.join("serde_json/JsonValue.ts"),
            "export type JsonValue = string;\n",
        )
        .unwrap();
        assert!(
            steps::diff_dirs(&a, &b)
                .unwrap_err()
                .contains("serde_json/JsonValue.ts")
        );
        std::fs::write(
            b.join("serde_json/JsonValue.ts"),
            "export type JsonValue = null;\n",
        )
        .unwrap();
        // A type that exists only on one side is drift.
        std::fs::write(a.join("NewType.ts"), "export type NewType = number;\n").unwrap();
        assert!(steps::diff_dirs(&a, &b).unwrap_err().contains("NewType.ts"));
        std::fs::remove_dir_all(&base).unwrap();
    }

    #[test]
    fn passes_with_unconfigured_steps_still_pass() {
        let mut r = Report::new("t");
        r.record("a", Outcome::Pass);
        r.record("b", Outcome::Skip("not configured yet".into()));
        assert_eq!(r.finish(), 0);
    }

    #[test]
    fn nothing_ran_is_not_a_pass() {
        let mut r = Report::new("t");
        r.record("a", Outcome::Skip("not configured yet".into()));
        assert_eq!(r.finish(), 4);
        assert_eq!(Report::new("empty").finish(), 4);
    }

    #[test]
    fn playwright_dry_run_formats() {
        let new = "Missing system dependencies (2):\n  libavif13\n  fonts-unifont\n\nRun: sudo npx playwright install-deps";
        assert_eq!(
            steps::playwright_packages(new),
            vec!["libavif13", "fonts-unifont"]
        );
        let old = "sudo -- sh -c \"apt-get update&& apt-get install -y --no-install-recommends libx a-b\"";
        assert_eq!(steps::playwright_packages(old), vec!["libx", "a-b"]);
        assert!(steps::playwright_packages("").is_empty());
    }

    #[test]
    fn level_parsing() {
        let args = vec!["--level".to_string(), "l4-win".to_string()];
        assert_eq!(parse_level(&args).as_deref(), Some("l4-win"));
        assert_eq!(parse_level(&[]), None);
    }

    #[test]
    fn libtest_output_is_parsed_per_test() {
        let out = "running 3 tests\ntest a::b ... ok\ntest c ... FAILED\ntest d ... ignored, needs X\ntest result: FAILED.\n";
        assert_eq!(
            results::parse_libtest(out),
            vec![
                ("a::b".to_owned(), "passed"),
                ("c".to_owned(), "failed"),
                ("d".to_owned(), "skipped")
            ]
        );
    }

    #[test]
    fn cargo_messages_name_test_executables() {
        let msgs = concat!(
            r#"{"reason":"compiler-artifact","package_id":"path+file:///w/crates/a#0.1.0","manifest_path":"/w/crates/a/Cargo.toml","target":{"name":"t","src_path":"/w/crates/a/tests/t.rs"},"profile":{"test":true},"executable":"/w/target/debug/deps/t-1"}"#,
            "\n",
            r#"{"reason":"compiler-artifact","manifest_path":"/w/crates/a/Cargo.toml","target":{"name":"a","src_path":"/w/crates/a/src/lib.rs"},"profile":{"test":false},"executable":null}"#,
            "\n",
            r#"{"reason":"build-finished","success":true}"#,
        );
        let b = results::test_binaries(msgs);
        assert_eq!(b.len(), 1);
        assert_eq!(
            b[0].src_path,
            std::path::Path::new("/w/crates/a/tests/t.rs")
        );
        assert_eq!(b[0].package_dir, std::path::Path::new("/w/crates/a"));
    }

    #[test]
    fn vitest_and_playwright_reports_are_parsed() {
        let root = std::path::Path::new("/w");
        let vitest = serde_json::json!({"testResults": [{"name": "/w/ui/src/a.test.ts", "assertionResults": [
            {"title": "works", "status": "passed"},
            {"title": "later", "status": "skipped"},
            {"title": "broken", "status": "failed"}]}]});
        let t = results::parse_vitest(root, &vitest);
        assert_eq!(t["ui/src/a.test.ts::works"], "passed");
        assert_eq!(t["ui/src/a.test.ts::later"], "skipped");
        assert_eq!(t["ui/src/a.test.ts::broken"], "failed");

        // A Playwright test passes only if it passed in every project.
        let pw = serde_json::json!({"config": {"rootDir": "/w/ui/e2e"}, "suites": [{"title": "a.spec.ts", "file": "a.spec.ts",
            "specs": [
                {"title": "both", "file": "a.spec.ts", "tests": [{"projectName": "chromium", "status": "expected"}, {"projectName": "webkit", "status": "expected"}]},
                {"title": "one fails", "file": "a.spec.ts", "tests": [{"projectName": "chromium", "status": "expected"}, {"projectName": "webkit", "status": "unexpected"}]},
                {"title": "skipped", "file": "a.spec.ts", "tests": [{"projectName": "chromium", "status": "skipped"}]}],
            "suites": [{"title": "group", "specs": [{"title": "nested", "file": "a.spec.ts", "tests": [{"status": "expected"}]}]}]}]});
        let t = results::parse_playwright(root, &pw);
        assert_eq!(t["ui/e2e/a.spec.ts::both"], "passed");
        assert_eq!(t["ui/e2e/a.spec.ts::one fails"], "failed");
        assert_eq!(t["ui/e2e/a.spec.ts::skipped"], "skipped");
        assert_eq!(t["ui/e2e/a.spec.ts::nested"], "passed");
    }

    #[test]
    fn unittest_output_is_parsed() {
        let out = "test_a (test_trace.T) ... ok\ntest_b (test_trace.T.test_b) ... FAIL\ntest_c (test_trace.T) ... skipped 'x'\nRan 3 tests\n";
        let t = results::parse_unittest("tools/trace", out);
        assert_eq!(t["tools/trace/test_trace.py::test_a"], "passed");
        assert_eq!(t["tools/trace/test_trace.py::test_b"], "failed");
        assert_eq!(t["tools/trace/test_trace.py::test_c"], "skipped");
    }

    #[test]
    fn suite_report_never_turns_a_missing_outcome_into_a_pass() {
        let report = serde_json::json!({"tests": {
            "tests/e2e-linux/test_a.py::test_ok": "passed",
            "tests/e2e-linux/test_a.py::test_not_run": "skipped",
            "tests/e2e-linux/test_a.py::test_bad": "failed",
            "tests/e2e-linux/test_a.py::test_odd": null,
        }, "blocked": null});
        let t = results::parse_suite_report(&report);
        assert_eq!(t["tests/e2e-linux/test_a.py::test_ok"], "passed");
        assert_eq!(t["tests/e2e-linux/test_a.py::test_not_run"], "skipped");
        assert_eq!(t["tests/e2e-linux/test_a.py::test_bad"], "failed");
        assert_eq!(t["tests/e2e-linux/test_a.py::test_odd"], "failed");
        assert!(results::parse_suite_report(&serde_json::json!({})).is_empty());
    }

    #[test]
    fn feature_declarations_are_read_from_the_features_table_only() {
        let manifest = "[package]\nname = \"x\"\nshell = 1\n\n[features]\n# a comment\nshell = [\"dep:tauri\"]\ne2e = [\"shell\"]\n\n[dependencies]\nreal-engine = \"1\"\n";
        assert!(steps::declares_feature(manifest, "shell"));
        assert!(steps::declares_feature(manifest, "e2e"));
        assert!(!steps::declares_feature(manifest, "real-engine"));
        assert!(!steps::declares_feature("", "shell"));
        let f = steps::NativeFeatures {
            shell: true,
            e2e: true,
            real_engine: true,
        };
        assert_eq!(
            f.deny_features(),
            ["vb-app/shell", "vb-engine-webkitgtk/real-engine"]
        );
        assert!(steps::NativeFeatures::default().deny_features().is_empty());
    }
}

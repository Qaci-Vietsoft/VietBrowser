//! Per-test results recorded for the traceability tool (design D12).
//!
//! Every suite run by xtask writes `.vb-results/<suite>.json`:
//! `{suite, os, environment, platform, fingerprint, commit, unix_time, tests: {id: outcome}}`.
//! A test id is `<file relative to the repository root>::<test name>`; the outcome is `passed`,
//! `failed` or `skipped`. `tools/trace` counts a result only when its `fingerprint` equals the
//! fingerprint of the current sources, so results from other source states are never evidence.

use crate::steps::Outcome;
use serde_json::{Value, json};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

/// Test id to outcome (`passed`, `failed`, `skipped`).
pub type Tests = BTreeMap<String, &'static str>;

pub fn dir(root: &Path) -> PathBuf {
    root.join(".vb-results")
}

fn path(root: &Path, suite: &str) -> PathBuf {
    dir(root).join(format!("{suite}.json"))
}

/// Removes a suite's previous results, so a run that does not complete leaves none behind.
pub fn clear(root: &Path, suite: &str) {
    let _ = std::fs::remove_file(path(root, suite));
}

/// Fingerprint of the sources (`tools/trace/trace.py fingerprint`).
pub fn fingerprint(root: &Path) -> Option<String> {
    let out = Command::new("python3")
        .arg(root.join("tools/trace/trace.py"))
        .arg("fingerprint")
        .current_dir(root)
        .stderr(Stdio::inherit())
        .output()
        .ok()?;
    out.status
        .success()
        .then(|| String::from_utf8_lossy(&out.stdout).trim().to_owned())
        .filter(|s| !s.is_empty())
}

/// True inside the dev container (or any Docker container).
pub fn in_container() -> bool {
    std::env::var_os("VB_DEVENV").is_some() || Path::new("/.dockerenv").exists()
}

fn environment() -> &'static str {
    if in_container() { "container" } else { "host" }
}

fn platform() -> String {
    std::fs::read_to_string("/etc/os-release")
        .ok()
        .and_then(|s| {
            s.lines()
                .find_map(|l| l.strip_prefix("PRETTY_NAME="))
                .map(|v| v.trim_matches('"').to_owned())
        })
        .unwrap_or_else(|| std::env::consts::OS.to_owned())
}

fn commit(root: &Path) -> Option<String> {
    let out = Command::new("git")
        .args(["rev-parse", "--short=12", "HEAD"])
        .current_dir(root)
        .stderr(Stdio::null())
        .output()
        .ok()?;
    out.status
        .success()
        .then(|| String::from_utf8_lossy(&out.stdout).trim().to_owned())
}

/// Writes a suite's results. Without a fingerprint nothing is written (the results could not be
/// tied to a source state, so they could not count as evidence).
pub fn write(root: &Path, suite: &str, fingerprint: Option<&str>, tests: &Tests) {
    let Some(fp) = fingerprint else {
        eprintln!("xtask: results for {suite} not recorded (no source fingerprint)");
        return;
    };
    let unix_time = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_secs())
        .unwrap_or(0);
    let doc = json!({
        "suite": suite,
        "os": std::env::consts::OS,
        "environment": environment(),
        "platform": platform(),
        "fingerprint": fp,
        "commit": commit(root),
        "unix_time": unix_time,
        "tests": tests,
    });
    let _ = std::fs::create_dir_all(dir(root));
    match serde_json::to_string_pretty(&doc) {
        Ok(text) => {
            if let Err(e) = std::fs::write(path(root, suite), text + "\n") {
                eprintln!("xtask: cannot write results for {suite}: {e}");
            }
        }
        Err(e) => eprintln!("xtask: cannot encode results for {suite}: {e}"),
    }
}

fn rel(root: &Path, p: &Path) -> String {
    p.strip_prefix(root)
        .unwrap_or(p)
        .to_string_lossy()
        .replace('\\', "/")
}

// ---------------------------------------------------------------------------------------------
// Rust

/// One test executable from `cargo test --no-run --message-format=json`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct TestBinary {
    pub executable: PathBuf,
    pub src_path: PathBuf,
    pub package_dir: PathBuf,
}

/// Test executables named in cargo's JSON messages.
pub fn test_binaries(messages: &str) -> Vec<TestBinary> {
    let mut out = Vec::new();
    for line in messages.lines() {
        let Ok(v) = serde_json::from_str::<Value>(line) else {
            continue;
        };
        if v["reason"] != "compiler-artifact" || v["profile"]["test"] != true {
            continue;
        }
        let (Some(exe), Some(src), Some(manifest)) = (
            v["executable"].as_str(),
            v["target"]["src_path"].as_str(),
            v["manifest_path"].as_str(),
        ) else {
            continue;
        };
        let package_dir = Path::new(manifest)
            .parent()
            .map(Path::to_path_buf)
            .unwrap_or_default();
        out.push(TestBinary {
            executable: exe.into(),
            src_path: src.into(),
            package_dir,
        });
    }
    out
}

/// Outcomes from libtest's human output (`test <name> ... ok|FAILED|ignored`).
pub fn parse_libtest(stdout: &str) -> Vec<(String, &'static str)> {
    stdout
        .lines()
        .filter_map(|l| {
            let rest = l.strip_prefix("test ")?;
            let (name, status) = rest.split_once(" ... ")?;
            let outcome = if status == "ok" {
                "passed"
            } else if status.starts_with("FAILED") {
                "failed"
            } else if status.starts_with("ignored") {
                "skipped"
            } else {
                return None;
            };
            Some((name.trim().to_owned(), outcome))
        })
        .collect()
}

/// Builds the tests selected by `cargo_args`, runs each test executable (through `wrapper`, if
/// given, with `test_args`), runs doc tests when `doc` is set, and records `suite`.
pub fn rust_tests(
    root: &Path,
    cargo: &str,
    cargo_args: &[&str],
    wrapper: &[&str],
    test_args: &[&str],
    doc: bool,
    suite: &str,
) -> Outcome {
    clear(root, suite);
    let fp = fingerprint(root);
    let mut args = vec!["test"];
    args.extend_from_slice(cargo_args);
    args.extend(["--no-run", "--message-format=json-render-diagnostics"]);
    eprintln!("xtask: $ {cargo} {}", args.join(" "));
    let build = match Command::new(cargo)
        .args(&args)
        .current_dir(root)
        .stderr(Stdio::inherit())
        .output()
    {
        Ok(o) => o,
        Err(e) => return Outcome::Blocked(format!("cannot run `{cargo}`: {e}")),
    };
    if !build.status.success() {
        return Outcome::Fail(format!("building tests failed ({})", build.status));
    }
    let binaries = test_binaries(&String::from_utf8_lossy(&build.stdout));
    let mut tests = Tests::new();
    let mut failures = Vec::new();
    let (mut passed, mut failed, mut skipped) = (0usize, 0usize, 0usize);
    for b in &binaries {
        let (program, mut argv): (&str, Vec<&str>) = match wrapper.split_first() {
            Some((w, rest)) => (w, rest.to_vec()),
            None => (b.executable.to_str().unwrap_or_default(), Vec::new()),
        };
        if !wrapper.is_empty() {
            argv.push(b.executable.to_str().unwrap_or_default());
        }
        argv.extend_from_slice(test_args);
        let out = match Command::new(program)
            .args(&argv)
            .current_dir(&b.package_dir)
            .env("CARGO_MANIFEST_DIR", &b.package_dir)
            .stderr(Stdio::inherit())
            .output()
        {
            Ok(o) => o,
            Err(e) => return Outcome::Blocked(format!("cannot run `{program}`: {e}")),
        };
        let stdout = String::from_utf8_lossy(&out.stdout);
        let src = rel(root, &b.src_path);
        let results = parse_libtest(&stdout);
        for (name, outcome) in &results {
            match *outcome {
                "passed" => passed += 1,
                "failed" => failed += 1,
                _ => skipped += 1,
            }
            tests.insert(format!("{src}::{name}"), outcome);
        }
        if !out.status.success() {
            eprint!("{stdout}");
            failures.push(src.clone());
            if !results.iter().any(|(_, o)| *o == "failed") {
                // A crash or harness error: record the binary itself as failed.
                tests.insert(format!("{src}::<harness>"), "failed");
                failed += 1;
            }
        }
    }
    eprintln!(
        "xtask: {} test binaries: {passed} passed, {failed} failed, {skipped} ignored",
        binaries.len()
    );
    write(root, suite, fp.as_deref(), &tests);
    if doc {
        let mut doc_args = vec!["test"];
        doc_args.extend(
            cargo_args
                .iter()
                .filter(|a| !a.starts_with("--test-threads")),
        );
        doc_args.extend(["--doc", "--quiet"]);
        if let o @ (Outcome::Fail(_) | Outcome::Blocked(_)) =
            crate::steps::run(root, cargo, &doc_args)
        {
            return o;
        }
    }
    if failures.is_empty() {
        Outcome::Pass
    } else {
        Outcome::Fail(format!("failing tests in {}", failures.join(", ")))
    }
}

// ---------------------------------------------------------------------------------------------
// Vitest and Playwright JSON reports

/// Outcomes from a Vitest JSON report.
pub fn parse_vitest(root: &Path, report: &Value) -> Tests {
    let mut tests = Tests::new();
    for file in report["testResults"].as_array().into_iter().flatten() {
        let name = rel(root, Path::new(file["name"].as_str().unwrap_or_default()));
        for a in file["assertionResults"].as_array().into_iter().flatten() {
            let outcome = match a["status"].as_str() {
                Some("passed") => "passed",
                Some("failed") => "failed",
                _ => "skipped",
            };
            let title = a["title"].as_str().unwrap_or_default();
            merge(&mut tests, format!("{name}::{title}"), outcome);
        }
    }
    tests
}

/// Outcomes from a Playwright JSON report. A test passes only if it passed in every project
/// (Chromium and WebKit).
pub fn parse_playwright(root: &Path, report: &Value) -> Tests {
    fn walk(root: &Path, base: &Path, suite: &Value, tests: &mut Tests) {
        for spec in suite["specs"].as_array().into_iter().flatten() {
            let file = rel(root, &base.join(spec["file"].as_str().unwrap_or_default()));
            let title = spec["title"].as_str().unwrap_or_default();
            let runs: Vec<&Value> = spec["tests"].as_array().into_iter().flatten().collect();
            let outcome = if runs.is_empty() {
                "skipped"
            } else if runs
                .iter()
                .any(|t| matches!(t["status"].as_str(), Some("unexpected" | "flaky")))
            {
                "failed"
            } else if runs.iter().all(|t| t["status"] == "expected") {
                "passed"
            } else {
                "skipped"
            };
            merge(tests, format!("{file}::{title}"), outcome);
        }
        for child in suite["suites"].as_array().into_iter().flatten() {
            walk(root, base, child, tests);
        }
    }
    let base = PathBuf::from(report["config"]["rootDir"].as_str().unwrap_or_default());
    let mut tests = Tests::new();
    for s in report["suites"].as_array().into_iter().flatten() {
        walk(root, &base, s, &mut tests);
    }
    tests
}

/// Two tests with the same id: failed wins over skipped, which wins over passed.
fn merge(tests: &mut Tests, id: String, outcome: &'static str) {
    let rank = |o: &str| match o {
        "failed" => 2,
        "skipped" => 1,
        _ => 0,
    };
    let e = tests.entry(id).or_insert(outcome);
    if rank(outcome) > rank(e) {
        *e = outcome;
    }
}

/// Reads a reporter's JSON file, parses it with `parse` and records `suite`.
pub fn record_report(
    root: &Path,
    suite: &str,
    fingerprint: Option<&str>,
    report: &Path,
    parse: fn(&Path, &Value) -> Tests,
) {
    let Some(v) = std::fs::read_to_string(report)
        .ok()
        .and_then(|t| serde_json::from_str::<Value>(&t).ok())
    else {
        eprintln!("xtask: no {suite} report at {}", report.display());
        return;
    };
    write(root, suite, fingerprint, &parse(root, &v));
    let _ = std::fs::remove_file(report);
}

/// Outcomes from a suite runner's own report, `{"tests": {"<file>::<name>": "passed"|...}}`
/// (tests/e2e-linux/runner.py). Unknown outcome words count as failed.
pub fn parse_suite_report(report: &Value) -> Tests {
    let mut tests = Tests::new();
    if let Some(map) = report.get("tests").and_then(Value::as_object) {
        for (id, outcome) in map {
            let outcome = match outcome.as_str() {
                Some("passed") => "passed",
                Some("skipped") => "skipped",
                _ => "failed",
            };
            merge(&mut tests, id.clone(), outcome);
        }
    }
    tests
}

// ---------------------------------------------------------------------------------------------
// Python unittest

/// Outcomes from `python3 -m unittest -v` output; ids are `<dir>/<module>.py::<test>`.
pub fn parse_unittest(dir: &str, output: &str) -> Tests {
    let mut tests = Tests::new();
    for line in output.lines() {
        let Some((head, status)) = line.split_once(" ... ") else {
            continue;
        };
        let mut parts = head.split_whitespace();
        let (Some(name), Some(class)) = (parts.next(), parts.next()) else {
            continue;
        };
        if !name.starts_with("test") || !class.starts_with('(') {
            continue;
        }
        let module = class
            .trim_matches(|c| c == '(' || c == ')')
            .split('.')
            .next()
            .unwrap_or_default();
        let status = status.trim();
        let outcome = if status == "ok" {
            "passed"
        } else if status.starts_with("FAIL")
            || status.starts_with("ERROR")
            || status.starts_with("unexpected success")
        {
            "failed"
        } else if status.starts_with("skipped") || status.starts_with("expected failure") {
            "skipped"
        } else {
            continue;
        };
        merge(&mut tests, format!("{dir}/{module}.py::{name}"), outcome);
    }
    tests
}

/// Runs the unittest suite in `dir` (relative to the root) and records `suite`.
pub fn python_tests(root: &Path, dir: &str, suite: &str) -> Outcome {
    clear(root, suite);
    let fp = fingerprint(root);
    eprintln!("xtask: $ python3 -m unittest discover -s {dir} -v");
    let out = match Command::new("python3")
        .args(["-m", "unittest", "discover", "-s", dir, "-v"])
        .current_dir(root)
        .output()
    {
        Ok(o) => o,
        Err(e) => return Outcome::Blocked(format!("cannot run python3: {e}")),
    };
    let text = format!(
        "{}{}",
        String::from_utf8_lossy(&out.stdout),
        String::from_utf8_lossy(&out.stderr)
    );
    let tests = parse_unittest(dir, &text);
    let failed = tests.values().filter(|o| **o == "failed").count();
    eprintln!(
        "xtask: {} python tests: {} passed, {failed} failed",
        tests.len(),
        tests.values().filter(|o| **o == "passed").count()
    );
    write(root, suite, fp.as_deref(), &tests);
    if out.status.success() && failed == 0 {
        Outcome::Pass
    } else {
        eprint!("{text}");
        Outcome::Fail(format!("python tests in {dir} failed"))
    }
}

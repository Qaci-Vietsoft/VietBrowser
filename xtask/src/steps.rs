//! Step runner and the individual xtask commands.

use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::Instant;

use crate::results;

/// Result of one step. Only `Pass` and `Skip` allow a successful exit.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Outcome {
    Pass,
    Fail(String),
    /// Not configured yet (the reason names the task that adds it). Never counted as a pass
    /// of the thing it would check; shown as SKIP in the summary.
    Skip(String),
    /// Needs a platform or infrastructure that is not available (design D15).
    Deferred(String),
    /// A local prerequisite is missing (for example a system package).
    Blocked(String),
}

#[derive(Debug)]
pub struct Report {
    command: String,
    rows: Vec<(String, Outcome, f64)>,
    started: Instant,
}

impl Report {
    pub fn new(command: &str) -> Self {
        Self {
            command: command.to_string(),
            rows: Vec::new(),
            started: Instant::now(),
        }
    }

    pub fn record(&mut self, name: &str, outcome: Outcome) {
        self.record_timed(name, outcome, 0.0);
    }

    fn record_timed(&mut self, name: &str, outcome: Outcome, secs: f64) {
        let tag = label(&outcome);
        let detail = match &outcome {
            Outcome::Pass => String::new(),
            Outcome::Fail(s) | Outcome::Skip(s) | Outcome::Deferred(s) | Outcome::Blocked(s) => {
                format!(" - {s}")
            }
        };
        eprintln!("xtask: [{tag}] {name}{detail}");
        self.rows.push((name.to_string(), outcome, secs));
    }

    /// Runs `f`, timing it, and records its outcome.
    pub fn step(&mut self, name: &str, f: impl FnOnce() -> Outcome) {
        eprintln!("xtask: ---- {name}");
        let t = Instant::now();
        let outcome = f();
        self.record_timed(name, outcome, t.elapsed().as_secs_f64());
    }

    /// Prints the summary and returns the process exit code.
    pub fn finish(&self) -> u8 {
        eprintln!(
            "\nxtask {} summary ({:.1}s):",
            self.command,
            self.started.elapsed().as_secs_f64()
        );
        for (name, outcome, secs) in &self.rows {
            eprintln!("  {:<9} {:<44} {:>7.1}s", label(outcome), name, secs);
        }
        let any = |p: fn(&Outcome) -> bool| self.rows.iter().any(|(_, o, _)| p(o));
        let code = if any(|o| matches!(o, Outcome::Fail(_))) {
            1
        } else if any(|o| matches!(o, Outcome::Blocked(_))) {
            4
        } else if any(|o| matches!(o, Outcome::Deferred(_))) {
            3
        } else if !any(|o| matches!(o, Outcome::Pass)) {
            // Nothing ran (every step is not configured yet): not a pass.
            4
        } else {
            0
        };
        let skipped = self
            .rows
            .iter()
            .filter(|(_, o, _)| matches!(o, Outcome::Skip(_)))
            .count();
        let verdict = match code {
            0 if skipped > 0 => format!("PASS ({skipped} step(s) skipped, not counted)"),
            0 => "PASS".to_owned(),
            1 => "FAIL".to_owned(),
            3 => "DEFERRED (not a pass)".to_owned(),
            _ if !any(|o| matches!(o, Outcome::Pass | Outcome::Blocked(_))) => {
                "NOT RUN: not configured yet (not a pass)".to_owned()
            }
            _ => "BLOCKED (not a pass)".to_owned(),
        };
        eprintln!("xtask {}: {verdict}", self.command);
        code
    }
}

fn label(o: &Outcome) -> &'static str {
    match o {
        Outcome::Pass => "PASS",
        Outcome::Fail(_) => "FAIL",
        Outcome::Skip(_) => "SKIP",
        Outcome::Deferred(_) => "DEFERRED",
        Outcome::Blocked(_) => "BLOCKED",
    }
}

/// The repository root. `cargo xtask` (cargo run) sets `CARGO_MANIFEST_DIR` at run time, which
/// stays right even when the binary was last built from another checkout sharing the target
/// directory; the compile-time value is the fallback.
pub fn root() -> PathBuf {
    let manifest_dir = std::env::var_os("CARGO_MANIFEST_DIR")
        .map(PathBuf::from)
        .filter(|d| d.join("Cargo.toml").is_file())
        .unwrap_or_else(|| PathBuf::from(env!("CARGO_MANIFEST_DIR")));
    manifest_dir.parent().expect("workspace root").to_path_buf()
}

fn run_in(dir: &Path, program: &str, args: &[&str]) -> Outcome {
    run_env(dir, program, args, &[])
}

/// Runs `program args` in `dir` (for other modules).
pub fn run(dir: &Path, program: &str, args: &[&str]) -> Outcome {
    run_in(dir, program, args)
}

fn run_env(dir: &Path, program: &str, args: &[&str], env: &[(&str, &str)]) -> Outcome {
    eprintln!("xtask: $ {program} {}", args.join(" "));
    let mut cmd = Command::new(program);
    cmd.args(args).current_dir(dir);
    for (k, v) in env {
        cmd.env(k, v);
    }
    match cmd.status() {
        Ok(s) if s.success() => Outcome::Pass,
        Ok(s) => Outcome::Fail(format!("`{program} {}` exited with {s}", args.join(" "))),
        Err(e) => Outcome::Blocked(format!("cannot run `{program}`: {e}")),
    }
}

fn output(program: &str, args: &[&str]) -> Option<String> {
    let out = Command::new(program)
        .args(args)
        .stderr(Stdio::null())
        .output()
        .ok()?;
    out.status
        .success()
        .then(|| String::from_utf8_lossy(&out.stdout).trim().to_string())
}

fn have(program: &str) -> bool {
    output("sh", &["-c", &format!("command -v {program}")]).is_some_and(|s| !s.is_empty())
}

/// Debian packages from `pkgs` that are not installed.
fn missing_packages(pkgs: &[&str]) -> Vec<String> {
    pkgs.iter()
        .filter(|p| {
            output("dpkg-query", &["-W", "-f=${Status}", p])
                .is_none_or(|s| !s.contains("install ok installed"))
        })
        .map(|p| p.to_string())
        .collect()
}

fn cargo() -> String {
    std::env::var("CARGO").unwrap_or_else(|_| "cargo".to_string())
}

// ---------------------------------------------------------------------------------------------
// doctor

pub fn doctor(r: &mut Report) {
    let root = root();
    for (name, prog, args) in [
        ("rustc", "rustc", vec!["--version"]),
        ("cargo", "cargo", vec!["--version"]),
        ("cargo-deny", "cargo", vec!["deny", "--version"]),
        (
            "cargo-fuzz (nightly)",
            "cargo",
            vec!["+nightly-2026-12-01", "fuzz", "--version"],
        ),
        ("tauri-cli", "cargo", vec!["tauri", "--version"]),
        ("node", "node", vec!["--version"]),
        ("npm", "npm", vec!["--version"]),
        (
            "webkit2gtk-4.1",
            "pkg-config",
            vec!["--modversion", "webkit2gtk-4.1"],
        ),
        (
            "WebKitWebDriver",
            "sh",
            vec!["-c", "command -v WebKitWebDriver"],
        ),
        ("tauri-driver", "sh", vec!["-c", "command -v tauri-driver"]),
        ("Xvfb", "sh", vec!["-c", "command -v Xvfb"]),
        ("docker", "docker", vec!["--version"]),
    ] {
        if name == "docker" && results::in_container() {
            // `devenv` runs on the host; the container needs no Docker of its own.
            r.record(
                name,
                Outcome::Skip("not needed inside the dev container".into()),
            );
            continue;
        }
        match output(prog, &args) {
            Some(v) => {
                eprintln!("xtask: {name}: {}", v.lines().next().unwrap_or(""));
                r.record(name, Outcome::Pass);
            }
            None => r.record(name, Outcome::Blocked("not found".into())),
        }
    }
    let setup = root.join("scripts/setup-ubuntu.sh");
    r.step("system packages (scripts/setup-ubuntu.sh --check)", || {
        match run_in(&root, setup.to_str().unwrap_or("scripts/setup-ubuntu.sh"), &["--check"]) {
            Outcome::Fail(_) => Outcome::Blocked("missing packages: run scripts/setup-ubuntu.sh (needs sudo), or use `cargo xtask devenv run ...`".into()),
            o => o,
        }
    });
}

// ---------------------------------------------------------------------------------------------
// check (the local gate)

pub fn check(r: &mut Report) {
    let root = root();
    let c = cargo();
    r.step("cargo fmt --check", || {
        run_in(&root, &c, &["fmt", "--all", "--check"])
    });
    r.step("cargo clippy -D warnings", || {
        run_in(
            &root,
            &c,
            &[
                "clippy",
                "--workspace",
                "--all-targets",
                "--",
                "-D",
                "warnings",
            ],
        )
    });
    r.step("cargo deny check", || {
        // Include the feature-gated Linux shell and adapter, whose dependencies (Tauri, GTK,
        // WebKitGTK) the default feature graph leaves out. Needs no system packages.
        let features = NativeFeatures::of(&root).deny_features().join(",");
        let mut args = vec!["deny", "--log-level", "error"];
        if !features.is_empty() {
            args.extend(["--features", &features]);
        }
        args.push("check");
        run_in(&root, &c, &args)
    });
    r.step("rust tests (L1 + L2)", || {
        results::rust_tests(&root, &c, &["--workspace"], &[], &[], true, "rust")
    });
    ui_steps(r, &root);
    // After the UI build: the shell embeds ui/dist at compile time.
    native_steps(r, &root);
    r.step(
        "UI L2: Playwright (Chromium + WebKit, mock protocol)",
        || playwright(&root),
    );
    r.step("protocol drift (ts-rs)", || protocol_drift(&root));
    // Raw UI literals are reported by the UI lint step (vb/no-raw-literals).
    r.step("localization parity (i18n-check)", || i18n_check(&root));
    r.step("forbidden engine configuration scan", || config_scan(&root));
    if root.join("tools/trace/test_trace.py").exists() {
        r.step("trace tool tests (python)", || {
            results::python_tests(&root, "tools/trace", "python")
        });
    }
    r.step("traceability (report mode)", || trace_run(&root, false));
}

fn ui_steps(r: &mut Report, root: &Path) {
    let ui = root.join("ui");
    // Reinstall when node_modules is missing or was installed from a different lockfile.
    let lock = std::fs::read(ui.join("package-lock.json")).unwrap_or_default();
    let stamp = ui.join("node_modules/.vb-installed-package-lock.json");
    if std::fs::read(&stamp).ok().as_deref() != Some(lock.as_slice()) {
        r.step("npm ci", || {
            match run_in(&ui, "npm", &["ci", "--no-audit", "--no-fund"]) {
                Outcome::Pass => match std::fs::write(&stamp, &lock) {
                    Ok(()) => Outcome::Pass,
                    Err(e) => Outcome::Fail(format!("cannot write {}: {e}", stamp.display())),
                },
                o => o,
            }
        });
    }
    r.step("UI lint", || {
        run_in(&ui, "npm", &["run", "--silent", "lint"])
    });
    r.step("UI typecheck", || {
        run_in(&ui, "npm", &["run", "--silent", "typecheck"])
    });
    r.step("UI unit tests (vitest)", || vitest(root));
    r.step("UI build", || {
        run_in(&ui, "npm", &["run", "--silent", "build"])
    });
}

/// Feature-gated Linux code: the Tauri shell (`vb-app` features `shell`, `e2e`) and the WebKitGTK
/// adapter (`vb-engine-webkitgtk` feature `real-engine`). Building it needs the system packages of
/// design D13; the default workspace build leaves it out.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct NativeFeatures {
    pub shell: bool,
    pub e2e: bool,
    pub real_engine: bool,
}

impl NativeFeatures {
    /// The features the manifests declare.
    pub fn of(root: &Path) -> Self {
        let read = |p: &str| std::fs::read_to_string(root.join(p)).unwrap_or_default();
        let app = read("crates/vb-app/Cargo.toml");
        let adapter = read("crates/vb-engine-webkitgtk/Cargo.toml");
        Self {
            shell: declares_feature(&app, "shell"),
            e2e: declares_feature(&app, "e2e"),
            real_engine: declares_feature(&adapter, "real-engine"),
        }
    }

    fn any(self) -> bool {
        self.shell || self.real_engine
    }

    /// `--features` for the product configuration (and cargo-deny's graph).
    pub fn deny_features(self) -> Vec<&'static str> {
        let mut f = Vec::new();
        if self.shell {
            f.push("vb-app/shell");
        }
        if self.real_engine {
            f.push("vb-engine-webkitgtk/real-engine");
        }
        f
    }

    fn packages(self) -> Vec<&'static str> {
        let mut p = Vec::new();
        if self.shell {
            p.extend(["-p", "vb-app"]);
        }
        if self.real_engine {
            p.extend(["-p", "vb-engine-webkitgtk"]);
        }
        p
    }
}

/// Whether a Cargo manifest's `[features]` table declares `name`.
pub fn declares_feature(manifest: &str, name: &str) -> bool {
    let mut in_features = false;
    for line in manifest.lines() {
        let line = line.trim();
        if line.starts_with('[') {
            in_features = line == "[features]";
            continue;
        }
        if in_features {
            let key = line
                .split('=')
                .next()
                .unwrap_or_default()
                .trim()
                .trim_matches('"');
            if key == name && line.contains('=') {
                return true;
            }
        }
    }
    false
}

fn native_prereqs() -> Result<(), Outcome> {
    if !cfg!(target_os = "linux") {
        return Err(Outcome::Deferred(
            "the Linux shell and the WebKitGTK adapter build only on Linux".into(),
        ));
    }
    let missing = missing_packages(&["libwebkit2gtk-4.1-dev"]);
    if !missing.is_empty() {
        return Err(Outcome::Blocked(format!(
            "missing {} (design D13): run scripts/setup-ubuntu.sh (sudo) or `cargo xtask devenv run cargo xtask check`",
            missing.join(", ")
        )));
    }
    Ok(())
}

/// Lints and tests the feature-gated Linux code where it can be built.
fn native_steps(r: &mut Report, root: &Path) {
    let features = NativeFeatures::of(root);
    let name = "Linux shell and adapter (feature builds)";
    if !features.any() {
        r.record(
            name,
            Outcome::Skip("no feature-gated Linux code yet".into()),
        );
        return;
    }
    if let Err(o) = native_prereqs() {
        r.record(name, o);
        return;
    }
    let c = cargo();
    let product = features.deny_features().join(",");
    let packages = features.packages();
    r.step(&format!("cargo clippy -D warnings ({product})"), || {
        let mut args = vec!["clippy"];
        args.extend(&packages);
        args.extend([
            "--all-targets",
            "--features",
            &product,
            "--",
            "-D",
            "warnings",
        ]);
        run_in(root, &c, &args)
    });
    if features.e2e {
        let test_build = product.replace("vb-app/shell", "vb-app/e2e");
        r.step(&format!("cargo clippy -D warnings ({test_build})"), || {
            let mut args = vec!["clippy"];
            args.extend(&packages);
            args.extend([
                "--all-targets",
                "--features",
                &test_build,
                "--",
                "-D",
                "warnings",
            ]);
            run_in(root, &c, &args)
        });
    }
    if features.shell {
        // The shell crate's tests with the shell compiled in. The adapter's real-engine tests
        // need a display and run at level L3-linux.
        let shell = if features.e2e { "e2e" } else { "shell" };
        r.step(&format!("rust tests (vb-app, feature {shell})"), || {
            results::rust_tests(
                root,
                &c,
                &["-p", "vb-app", "--features", shell],
                &[],
                &[],
                false,
                "rust-shell",
            )
        });
    }
}

fn playwright(root: &Path) -> Outcome {
    results::clear(root, "playwright");
    let ui = root.join("ui");
    let pw = ui.join("node_modules/.bin/playwright");
    if !pw.exists() {
        return Outcome::Blocked("Playwright not installed (npm ci in ui/)".into());
    }
    let dry = Command::new(&pw)
        .args(["install-deps", "--dry-run", "chromium", "webkit"])
        .output()
        .map(|o| {
            format!(
                "{}{}",
                String::from_utf8_lossy(&o.stdout),
                String::from_utf8_lossy(&o.stderr)
            )
        })
        .unwrap_or_default();
    // The dry run simulates `apt-get install -s`; without apt package lists (for example in the
    // dev container, which removes them) it cannot tell, and Playwright's own launch-time check
    // reports any missing library instead.
    let pkgs = if dry.contains("apt-get install -s") {
        Vec::new()
    } else {
        playwright_packages(&dry)
    };
    let missing = missing_packages(&pkgs);
    if !missing.is_empty() {
        return Outcome::Blocked(format!(
            "{} browser system package(s) missing (e.g. {}); run scripts/setup-ubuntu.sh or `cargo xtask devenv run cargo xtask check`",
            missing.len(),
            missing
                .iter()
                .take(3)
                .cloned()
                .collect::<Vec<_>>()
                .join(", ")
        ));
    }
    match run_in(&ui, "npx", &["playwright", "install", "chromium", "webkit"]) {
        Outcome::Pass => {}
        o => return o,
    }
    let fp = results::fingerprint(root);
    let report = results::dir(root).join("playwright.report.json");
    let _ = std::fs::create_dir_all(results::dir(root));
    let report_s = report.to_string_lossy().to_string();
    let outcome = run_env(
        &ui,
        "npx",
        &["playwright", "test", "--reporter=list,json"],
        &[("PLAYWRIGHT_JSON_OUTPUT_FILE", &report_s)],
    );
    results::record_report(
        root,
        "playwright",
        fp.as_deref(),
        &report,
        results::parse_playwright,
    );
    outcome
}

fn vitest(root: &Path) -> Outcome {
    results::clear(root, "vitest");
    let ui = root.join("ui");
    let fp = results::fingerprint(root);
    let report = results::dir(root).join("vitest.report.json");
    let _ = std::fs::create_dir_all(results::dir(root));
    let out_arg = format!("--outputFile.json={}", report.to_string_lossy());
    let outcome = run_in(
        &ui,
        "npx",
        &[
            "vitest",
            "run",
            "--reporter=default",
            "--reporter=json",
            &out_arg,
        ],
    );
    results::record_report(
        root,
        "vitest",
        fp.as_deref(),
        &report,
        results::parse_vitest,
    );
    outcome
}

/// Packages named by `playwright install-deps --dry-run`, in either output format.
pub fn playwright_packages(dry: &str) -> Vec<&str> {
    if let Some(rest) = dry.split("Missing system dependencies").nth(1) {
        return rest
            .lines()
            .skip(1)
            .filter(|l| l.starts_with("  "))
            .map(str::trim)
            .filter(|l| !l.is_empty() && !l.contains(' '))
            .collect();
    }
    dry.split("--no-install-recommends")
        .nth(1)
        .map(|s| s.split_whitespace().map(|p| p.trim_matches('"')).collect())
        .unwrap_or_default()
}

fn protocol_drift(root: &Path) -> Outcome {
    if !root.join("crates/vb-protocol/src/export.rs").exists() {
        return Outcome::Skip("not configured yet (task 2.1)".into());
    }
    // Generate into a temporary directory and compare with the committed bindings.
    let tmp = std::env::temp_dir().join(format!("vb-protocol-drift-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&tmp);
    let tmp_s = tmp.to_string_lossy().to_string();
    match run_env(
        root,
        &cargo(),
        &[
            "test",
            "--quiet",
            "-p",
            "vb-protocol",
            "--features",
            "ts-export",
            "export_bindings",
        ],
        &[("TS_RS_EXPORT_DIR", &tmp_s)],
    ) {
        Outcome::Pass => {}
        o => return o,
    }
    let committed = root.join("ui/src/protocol");
    match diff_dirs(&tmp, &committed) {
        Ok(()) => {
            let _ = std::fs::remove_dir_all(&tmp);
            Outcome::Pass
        }
        Err(e) => Outcome::Fail(format!(
            "generated protocol types differ from ui/src/protocol ({e}); run `cargo test -p vb-protocol --features ts-export export_bindings`"
        )),
    }
}

/// Compares the `.ts` files of two directory trees byte for byte.
pub fn diff_dirs(a: &Path, b: &Path) -> Result<(), String> {
    fn list(base: &Path, d: &Path, out: &mut Vec<String>) -> Result<(), String> {
        for e in std::fs::read_dir(d)
            .map_err(|e| format!("{}: {e}", d.display()))?
            .flatten()
        {
            let p = e.path();
            if p.is_dir() {
                list(base, &p, out)?;
            } else if p.extension().is_some_and(|x| x == "ts") {
                let rel = p.strip_prefix(base).map_err(|e| e.to_string())?;
                out.push(rel.to_string_lossy().replace('\\', "/"));
            }
        }
        Ok(())
    }
    let (mut la, mut lb) = (Vec::new(), Vec::new());
    list(a, a, &mut la)?;
    list(b, b, &mut lb)?;
    la.sort();
    lb.sort();
    if la != lb {
        let only_gen: Vec<_> = la.iter().filter(|f| !lb.contains(f)).collect();
        let only_com: Vec<_> = lb.iter().filter(|f| !la.contains(f)).collect();
        return Err(format!(
            "file sets differ: only generated {only_gen:?}, only committed {only_com:?}"
        ));
    }
    for f in la {
        match (std::fs::read(a.join(&f)), std::fs::read(b.join(&f))) {
            (Ok(x), Ok(y)) if x == y => {}
            _ => return Err(format!("{f} differs")),
        }
    }
    Ok(())
}

fn i18n_check(root: &Path) -> Outcome {
    if !root.join("locales").exists() {
        return Outcome::Skip("not configured yet (task 2.17)".into());
    }
    let root_arg = root.to_string_lossy();
    run_in(
        root,
        &cargo(),
        &[
            "run",
            "--quiet",
            "-p",
            "vb-i18n",
            "--bin",
            "i18n-check",
            "--",
            &root_arg,
        ],
    )
}

fn config_scan(root: &Path) -> Outcome {
    if !root
        .join("crates/vb-security/src/bin/config-scan.rs")
        .exists()
    {
        return Outcome::Skip("not configured yet (task 2.6)".into());
    }
    let root_arg = root.to_string_lossy();
    run_in(
        root,
        &cargo(),
        &[
            "run",
            "--quiet",
            "-p",
            "vb-security",
            "--bin",
            "config-scan",
            "--",
            &root_arg,
        ],
    )
}

fn trace_run(root: &Path, strict: bool) -> Outcome {
    let tool = root.join("tools/trace/trace.py");
    if !tool.exists() {
        return Outcome::Skip("not configured yet (task 2.20)".into());
    }
    let mut args = vec![tool.to_str().unwrap_or_default()];
    if strict {
        args.push("--strict");
    }
    run_in(root, "python3", &args)
}

pub fn trace(r: &mut Report, strict: bool) {
    let root = root();
    r.step(
        if strict {
            "traceability (strict)"
        } else {
            "traceability (report)"
        },
        || trace_run(&root, strict),
    );
}

// ---------------------------------------------------------------------------------------------
// test levels

/// Crates whose tests are L2 (core, simulator, application); the other crates are L1, except the
/// engine adapters' `tests/` directories (L3). Keep in step with `LEVEL_RULES` in tools/trace.
pub const L2_PACKAGES: [&str; 4] = ["vb-core", "vb-engine", "vb-engine-sim", "vb-app"];

pub fn test_level(r: &mut Report, level: &str) {
    let root = root();
    let c = cargo();
    match level {
        "l1" => {
            // Level membership follows tools/trace (LEVEL_RULES): the L2 crates are excluded.
            let mut args = vec!["--workspace"];
            for p in L2_PACKAGES {
                args.extend(["--exclude", p]);
            }
            r.step("L1 rust tests (pure crates)", || {
                results::rust_tests(&root, &c, &args, &[], &[], true, "rust-l1")
            });
            r.step("L1 UI unit tests (vitest)", || vitest(&root));
        }
        "l2" => {
            let mut args = Vec::new();
            for p in L2_PACKAGES {
                args.extend(["-p", p]);
            }
            r.step("L2 rust tests (core, simulator, app)", || {
                results::rust_tests(&root, &c, &args, &[], &[], true, "rust-l2")
            });
            r.step("L2 UI on mock protocol (Playwright)", || playwright(&root));
        }
        "l3-linux" => l3_linux(r, &root),
        "l4-linux" => l4_linux(r, &root),
        "all-linux" => {
            for l in ["l1", "l2", "l3-linux", "l4-linux"] {
                test_level(r, l);
            }
        }
        "l3-win" | "l4-win" => {
            if cfg!(windows) {
                r.record(
                    level,
                    Outcome::Skip("Windows runner not configured yet (Group 6)".into()),
                );
            } else {
                r.record(
                    level,
                    Outcome::Deferred("needs Windows 10/11 (design D15, gates W1-W12)".into()),
                );
            }
        }
        "l1-mac" | "l2-mac" => {
            if cfg!(target_os = "macos") {
                test_level(r, &level[..2]);
            } else {
                r.record(
                    level,
                    Outcome::Deferred("needs macOS (design D15, gate M1)".into()),
                );
            }
        }
        other => r.record(other, Outcome::Fail(format!("unknown level `{other}`"))),
    }
}

fn linux_engine_prereqs() -> Result<(), Outcome> {
    if !cfg!(target_os = "linux") {
        return Err(Outcome::Deferred("Linux levels need Linux".into()));
    }
    let missing = missing_packages(&["libwebkit2gtk-4.1-dev", "xvfb", "xauth", "dbus"]);
    if !missing.is_empty() {
        return Err(Outcome::Blocked(format!(
            "missing {}: run scripts/setup-ubuntu.sh (sudo) or `cargo xtask devenv run cargo xtask test --level ...`",
            missing.join(", ")
        )));
    }
    Ok(())
}

fn l3_linux(r: &mut Report, root: &Path) {
    r.step("L3-linux (WebKitGTK adapter, Xvfb)", || {
        if let Err(o) = linux_engine_prereqs() {
            return o;
        }
        let manifest = std::fs::read_to_string(root.join("crates/vb-engine-webkitgtk/Cargo.toml"))
            .unwrap_or_default();
        if !manifest.contains("real-engine") {
            return Outcome::Skip("no L3-linux tests yet (Group 5)".into());
        }
        results::rust_tests(
            root,
            &cargo(),
            &["-p", "vb-engine-webkitgtk", "--features", "real-engine"],
            &[
                "xvfb-run",
                "-a",
                "-s",
                "-screen 0 1600x1000x24",
                "dbus-run-session",
                "--",
            ],
            &["--test-threads=1"],
            false,
            "l3-linux",
        )
    });
}

fn l4_linux(r: &mut Report, root: &Path) {
    r.step("L4-linux (built app, tauri-driver, Xvfb)", || {
        if let Err(o) = linux_engine_prereqs() {
            return o;
        }
        let runner = root.join("tests/e2e-linux/run.sh");
        if !runner.exists() {
            return Outcome::Skip("no L4-linux suite yet (Group 5)".into());
        }
        if missing_packages(&["webkit2gtk-driver"]).len() == 1 || !have("tauri-driver") {
            return Outcome::Blocked(
                "needs WebKitWebDriver (webkit2gtk-driver) and tauri-driver".into(),
            );
        }
        l4_linux_suite(root, &runner)
    });
}

/// Runs tests/e2e-linux/run.sh and records its report as `.vb-results/l4-linux.json`. Every test
/// of the suite has an outcome there; one that did not run is `skipped`, never `passed`.
fn l4_linux_suite(root: &Path, runner: &Path) -> Outcome {
    const SUITE: &str = "l4-linux";
    results::clear(root, SUITE);
    let fp = results::fingerprint(root);
    let report = results::dir(root).join("l4-linux.report.json");
    let _ = std::fs::remove_file(&report);
    let _ = std::fs::create_dir_all(results::dir(root));
    let report_s = report.to_string_lossy().to_string();
    let ran = run_env(
        root,
        "bash",
        &[runner.to_str().unwrap_or_default()],
        &[("VB_L4_REPORT", &report_s)],
    );
    let parsed = std::fs::read_to_string(&report)
        .ok()
        .and_then(|t| serde_json::from_str::<serde_json::Value>(&t).ok());
    let _ = std::fs::remove_file(&report);
    let Some(doc) = parsed else {
        return match ran {
            Outcome::Blocked(why) => Outcome::Blocked(why),
            _ => Outcome::Fail("the L4-linux runner wrote no report".into()),
        };
    };
    let tests = results::parse_suite_report(&doc);
    results::write(root, SUITE, fp.as_deref(), &tests);
    let count = |o: &str| tests.values().filter(|v| **v == o).count();
    let (passed, failed, skipped) = (count("passed"), count("failed"), count("skipped"));
    eprintln!("xtask: L4-linux: {passed} passed, {failed} failed, {skipped} skipped");
    if let Some(why) = doc.get("blocked").and_then(|b| b.as_str()) {
        return Outcome::Fail(format!("the suite did not run: {why}"));
    }
    if failed > 0 || ran != Outcome::Pass {
        return Outcome::Fail(format!("{failed} L4-linux test(s) failed"));
    }
    if passed == 0 {
        return Outcome::Skip("no L4-linux test ran".into());
    }
    Outcome::Pass
}

// ---------------------------------------------------------------------------------------------
// fuzz, perf, release-verify

pub fn fuzz(r: &mut Report, runs: u64) {
    let root = root();
    r.step(&format!("fuzz command router ({runs} runs)"), || {
        let fuzz_dir = root.join("crates/vb-core/fuzz");
        if !fuzz_dir.exists() {
            return Outcome::Skip("not configured yet (task 2.5)".into());
        }
        let runs_arg = format!("-runs={runs}");
        // New inputs go to the (ignored) corpus directory; committed seeds and the dictionary
        // give the fuzzer the protocol's shape from the start.
        let _ = std::fs::create_dir_all(fuzz_dir.join("corpus/command_router"));
        run_in(
            &root.join("crates/vb-core"),
            "cargo",
            &[
                "+nightly-2026-12-01",
                "fuzz",
                "run",
                "command_router",
                "--release",
                "fuzz/corpus/command_router",
                "fuzz/seeds/command_router",
                "--",
                &runs_arg,
                "-max_len=4096",
                "-dict=fuzz/command_router.dict",
            ],
        )
    });
}

pub fn perf(r: &mut Report) {
    let root = root();
    // Benchmarks are #[ignore]d unit tests named `bench_*`, run in release mode; their results
    // are recorded for tools/trace (suite `perf`).
    r.step(
        "benchmarks: history search and omnibox suggestions, 100k entries (informational)",
        || {
            results::rust_tests(
                &root,
                &cargo(),
                &["-p", "vb-storage", "-p", "vb-core", "--release"],
                &[],
                &["--ignored", "--nocapture", "bench_"],
                false,
                "perf",
            )
        },
    );
    r.step("perf (informational, AC8-L)", || {
        let runner = root.join("tools/perf/run.sh");
        if !runner.exists() {
            return Outcome::Skip("not configured yet (task 7.2)".into());
        }
        run_in(&root, runner.to_str().unwrap_or_default(), &[])
    });
}

pub fn release_verify(r: &mut Report) {
    let root = root();
    r.step("forbidden engine configuration scan", || config_scan(&root));
    r.step("debug/inspector endpoint probe (Linux build)", || {
        let probe = root.join("tests/release-verify/probe.sh");
        if !probe.exists() {
            return Outcome::Skip("not configured yet (task 5.29)".into());
        }
        if let Err(o) = linux_engine_prereqs() {
            return o;
        }
        run_in(&root, probe.to_str().unwrap_or_default(), &[])
    });
    r.record(
        "Windows release verification",
        Outcome::Deferred("needs Windows (task 7.5)".into()),
    );
}

// ---------------------------------------------------------------------------------------------
// devenv: the reproducible Ubuntu 22.04 container (design D13, AC9)

const IMAGE: &str = "vietbrowser-devenv:local";

/// Name of the container target volume for the checkout at `root`: stable for a path, distinct
/// across paths (FNV-1a over the path bytes).
pub(crate) fn target_volume(root: &Path) -> String {
    let mut h: u32 = 0x811c_9dc5;
    for b in root.as_os_str().as_encoded_bytes() {
        h ^= u32::from(*b);
        h = h.wrapping_mul(0x0100_0193);
    }
    format!("vietbrowser-devenv-target-{h:08x}")
}

pub fn devenv(r: &mut Report, rest: &[String]) {
    let root = root();
    let dockerfile = root.join("tools/devenv/Dockerfile");
    let df = dockerfile.to_string_lossy().to_string();
    match rest.first().map(String::as_str) {
        Some("build") => r.step("devenv image (base)", || {
            run_in(
                &root,
                "docker",
                &["build", "-f", &df, "--target", "base", "-t", IMAGE, "."],
            )
        }),
        Some("check") => {
            let no_cache = rest.iter().any(|a| a == "--no-cache");
            r.step("devenv clean check (AC9)", || {
                let mut args = vec![
                    "build",
                    "-f",
                    &df,
                    "--target",
                    "check",
                    "-t",
                    "vietbrowser-devenv:check",
                ];
                if no_cache {
                    args.push("--no-cache");
                }
                args.push(".");
                run_in(&root, "docker", &args)
            })
        }
        Some("run") if rest.len() > 1 => {
            let uid = output("id", &["-u"]).unwrap_or_else(|| "1000".into());
            let gid = output("id", &["-g"]).unwrap_or_else(|| "1000".into());
            let user = format!("{uid}:{gid}");
            let work = format!("{}:/work", root.display());
            // One target volume per checkout: cargo keys workspace members by relative path, so
            // two checkouts sharing a target directory reuse each other's stale artifacts.
            let target = format!("{}:/cache/target", target_volume(&root));
            let joined = rest[1..].join(" ");
            r.step(&format!("devenv run: {joined}"), || {
                // The engine sandbox (bubblewrap) needs user namespaces and an unmasked /proc inside
                // the container; these options relax the container, never the browser sandbox.
                let mut args: Vec<&str> = vec![
                    "run",
                    "--rm",
                    "--init",
                    "--shm-size=1g",
                    "--user",
                    &user,
                    "--security-opt",
                    "seccomp=unconfined",
                    "--security-opt",
                    "apparmor=unconfined",
                    "--security-opt",
                    "systempaths=unconfined",
                    "-v",
                    &work,
                    "-w",
                    "/work",
                    "-v",
                    "vietbrowser-devenv-home:/cache/home",
                    "-v",
                    &target,
                    "-e",
                    "HOME=/cache/home",
                    "-e",
                    "CARGO_TARGET_DIR=/cache/target",
                    "-e",
                    "CARGO_HOME=/cache/home/.cargo",
                    "-e",
                    "VB_DEVENV=1",
                    IMAGE,
                ];
                args.extend(rest[1..].iter().map(String::as_str));
                run_in(&root, "docker", &args)
            })
        }
        _ => r.record(
            "devenv",
            Outcome::Fail("usage: cargo xtask devenv <build|check [--no-cache]|run CMD...>".into()),
        ),
    }
}

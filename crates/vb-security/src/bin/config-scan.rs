//! Build-time forbidden engine configuration scan (task 2.6), run by `cargo xtask check` and
//! `cargo xtask release-verify`.
//!
//! Usage: `config-scan [ROOT]` (default: the workspace root). Checks each adapter's
//! `engine-config.toml` and searches the shipped sources of the adapters and the application
//! (`src/` and `build.rs`) for forbidden calls. Integration tests (`tests/`), benches and examples
//! are never linked into release artifacts and are not scanned. Inside `src/`, files named
//! `e2e.rs` and directories named `e2e` hold test-build-only code and are skipped; the `e2e`
//! feature is excluded from release artifacts. Exit code 1 names every violation.

#![forbid(unsafe_code)]

use std::path::{Path, PathBuf};
use std::process::ExitCode;
use vb_security::forbidden::{Violation, check_webkitgtk, check_webview2, scan_source};

/// A configuration checker: file text and display path to the violations found.
type Checker = fn(&str, &str) -> Result<(), Vec<Violation>>;

fn rust_files(dir: &Path, out: &mut Vec<PathBuf>) {
    let Ok(entries) = std::fs::read_dir(dir) else {
        return;
    };
    for e in entries.flatten() {
        let p = e.path();
        let name = e.file_name().to_string_lossy().to_string();
        if p.is_dir() {
            if name != "e2e" && name != "target" {
                rust_files(&p, out);
            }
        } else if name.ends_with(".rs") && name != "e2e.rs" {
            out.push(p);
        }
    }
}

fn main() -> ExitCode {
    let root = std::env::args_os()
        .nth(1)
        .map(PathBuf::from)
        .unwrap_or_else(|| Path::new(env!("CARGO_MANIFEST_DIR")).join("../.."));
    let mut violations: Vec<Violation> = Vec::new();
    let mut scanned = 0usize;

    let configs: [(&str, Checker); 2] = [
        (
            "crates/vb-engine-webkitgtk/engine-config.toml",
            check_webkitgtk,
        ),
        (
            "crates/vb-engine-webview2/engine-config.toml",
            check_webview2,
        ),
    ];
    for (rel, check) in configs {
        match std::fs::read_to_string(root.join(rel)) {
            Ok(text) => {
                scanned += 1;
                if let Err(v) = check(&text, rel) {
                    violations.extend(v);
                }
            }
            Err(e) => {
                eprintln!("config-scan: cannot read {rel}: {e}");
                return ExitCode::FAILURE;
            }
        }
    }

    let mut files = Vec::new();
    for dir in [
        "crates/vb-engine-webkitgtk",
        "crates/vb-engine-webview2",
        "crates/vb-app",
    ] {
        let krate = root.join(dir);
        rust_files(&krate.join("src"), &mut files);
        if krate.join("build.rs").is_file() {
            files.push(krate.join("build.rs"));
        }
    }
    files.sort();
    for f in &files {
        if let Ok(text) = std::fs::read_to_string(f) {
            scanned += 1;
            let rel = f
                .strip_prefix(&root)
                .unwrap_or(f)
                .to_string_lossy()
                .to_string();
            violations.extend(scan_source(&text, &rel));
        }
    }

    if violations.is_empty() {
        println!("config-scan: {scanned} files, no forbidden engine configuration");
        ExitCode::SUCCESS
    } else {
        for v in &violations {
            eprintln!("config-scan: {v}");
        }
        eprintln!("config-scan: {} forbidden item(s) found", violations.len());
        ExitCode::FAILURE
    }
}

//! Localization catalog check (design D10; localization spec: catalog completeness).
//!
//! Usage: `i18n-check [ROOT]`. Checks `ROOT/locales/` (default: the workspace root) and prints
//! each problem; exits with 1 if there is any, 2 on a usage error. See `vb_i18n::check` for the
//! rules. Raw user-visible literals in the UI are checked by the ESLint rule
//! `vb/no-raw-literals` in the UI lint step instead.
#![forbid(unsafe_code)]

use std::path::{Path, PathBuf};
use std::process::ExitCode;

use vb_i18n::check::check_locales;

fn main() -> ExitCode {
    let mut args = std::env::args_os().skip(1);
    let root = match (args.next(), args.next()) {
        (None, _) => Path::new(env!("CARGO_MANIFEST_DIR")).join("../.."),
        (Some(root), None) => PathBuf::from(root),
        (Some(_), Some(_)) => {
            eprintln!("usage: i18n-check [ROOT]   (checks ROOT/locales; default: the workspace)");
            return ExitCode::from(2);
        }
    };
    let locales = root.join("locales");
    let report = check_locales(&locales);
    if report.passed() {
        let sizes: Vec<String> = report
            .stats
            .iter()
            .map(|(lang, s)| {
                format!(
                    "{lang}: {} files, {} messages, {} attributes",
                    s.files, s.messages, s.attributes
                )
            })
            .collect();
        println!("i18n-check: OK ({})", sizes.join("; "));
        return ExitCode::SUCCESS;
    }
    for problem in &report.problems {
        eprintln!("i18n-check: {problem}");
    }
    eprintln!(
        "i18n-check: FAILED: {} problem(s) in {}",
        report.problems.len(),
        locales.display()
    );
    ExitCode::FAILURE
}

//! Runs the `i18n-check` binary on the real catalogs and on seeded defects in temporary copies.

use std::fs;
use std::path::{Path, PathBuf};
use std::process::{Command, Output};

fn workspace_root() -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR")).join("../..")
}

fn run(root: Option<&Path>) -> Output {
    let mut cmd = Command::new(env!("CARGO_BIN_EXE_i18n-check"));
    if let Some(root) = root {
        cmd.arg(root);
    }
    cmd.output().expect("run i18n-check")
}

fn stderr(out: &Output) -> String {
    String::from_utf8_lossy(&out.stderr).into_owned()
}

/// A temporary root with a copy of the real `locales/`.
fn copy_of_catalogs() -> tempfile::TempDir {
    let tmp = tempfile::tempdir().expect("temp dir");
    let src = workspace_root().join("locales");
    for lang in fs::read_dir(&src).expect("locales/").flatten() {
        let to = tmp.path().join("locales").join(lang.file_name());
        fs::create_dir_all(&to).expect("create lang dir");
        for file in fs::read_dir(lang.path()).expect("lang dir").flatten() {
            fs::copy(file.path(), to.join(file.file_name())).expect("copy catalog");
        }
    }
    tmp
}

/// Removes the line defining `id` (and its attribute lines) from `locales/<lang>/<file>`.
fn remove_message(root: &Path, lang: &str, file: &str, id: &str) {
    let path = root.join("locales").join(lang).join(file);
    let source = fs::read_to_string(&path).expect("read catalog");
    let mut out = String::new();
    let mut skipping = false;
    for line in source.lines() {
        if line.starts_with(&format!("{id} =")) {
            skipping = true;
            continue;
        }
        if skipping && line.starts_with(' ') {
            continue;
        }
        skipping = false;
        out.push_str(line);
        out.push('\n');
    }
    assert_ne!(out, source, "{id} not found in {lang}/{file}");
    fs::write(path, out).expect("write catalog");
}

// covers: localization/supported-ui-languages#catalog-completeness
#[test]
fn real_catalogs_pass() {
    let out = run(None);
    assert!(out.status.success(), "{}", stderr(&out));
    let stdout = String::from_utf8_lossy(&out.stdout);
    assert!(stdout.starts_with("i18n-check: OK"), "{stdout}");
}

// covers: localization/supported-ui-languages#catalog-completeness
#[test]
fn unmodified_copy_passes_with_root_argument() {
    let tmp = copy_of_catalogs();
    let out = run(Some(tmp.path()));
    assert!(out.status.success(), "{}", stderr(&out));
}

// covers: localization/supported-ui-languages#catalog-completeness
#[test]
fn seeded_missing_key_fails() {
    let tmp = copy_of_catalogs();
    remove_message(tmp.path(), "en", "pages.ftl", "history-yesterday");
    let out = run(Some(tmp.path()));
    assert_eq!(out.status.code(), Some(1), "{}", stderr(&out));
    let err = stderr(&out);
    assert!(
        err.contains("`history-yesterday` is missing from locales/en/pages.ftl"),
        "{err}"
    );
}

// covers: localization/supported-ui-languages#catalog-completeness
#[test]
fn seeded_missing_attribute_fails() {
    let tmp = copy_of_catalogs();
    let path = tmp.path().join("locales/vi/browser.ftl");
    let source = fs::read_to_string(&path).expect("read");
    let edited = source.replace("    .placeholder = Tìm kiếm hoặc nhập địa chỉ\n", "");
    assert_ne!(edited, source);
    fs::write(&path, edited).expect("write");
    let out = run(Some(tmp.path()));
    assert_eq!(out.status.code(), Some(1));
    assert!(
        stderr(&out).contains("`omnibox.placeholder` is missing from locales/vi/browser.ftl"),
        "{}",
        stderr(&out)
    );
}

#[test]
fn seeded_syntax_error_and_lone_file_fail() {
    let tmp = copy_of_catalogs();
    let vi = tmp.path().join("locales/vi");
    fs::write(vi.join("extra.ftl"), "ok = Được\nbroken = Lỗi }\n").expect("write");
    let out = run(Some(tmp.path()));
    assert_eq!(out.status.code(), Some(1));
    let err = stderr(&out);
    assert!(
        err.contains("locales/vi/extra.ftl:2:") && err.contains("syntax error"),
        "{err}"
    );
    assert!(
        err.contains("locales/vi/extra.ftl has no counterpart locales/en/extra.ftl"),
        "{err}"
    );
}

#[test]
fn missing_language_directory_fails() {
    let tmp = copy_of_catalogs();
    fs::remove_dir_all(tmp.path().join("locales/en")).expect("remove en");
    let out = run(Some(tmp.path()));
    assert_eq!(out.status.code(), Some(1));
    assert!(
        stderr(&out).contains("locales/en/ is missing"),
        "{}",
        stderr(&out)
    );
}

#[test]
fn too_many_arguments_is_a_usage_error() {
    let out = Command::new(env!("CARGO_BIN_EXE_i18n-check"))
        .args(["a", "b"])
        .output()
        .expect("run");
    assert_eq!(out.status.code(), Some(2));
}

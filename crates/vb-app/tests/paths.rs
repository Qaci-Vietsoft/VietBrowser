//! Per-user data locations (design D8). Pure path arithmetic: no files are created except in the
//! `create_all` test, which uses a temporary directory.

use std::collections::HashMap;
use std::ffi::OsString;
use std::path::PathBuf;

use vb_app::paths::{DataDirs, PathsError};

fn env(pairs: &[(&str, &str)]) -> impl Fn(&str) -> Option<OsString> {
    let map: HashMap<String, OsString> = pairs
        .iter()
        .map(|(k, v)| (k.to_string(), OsString::from(v)))
        .collect();
    move |k| map.get(k).cloned()
}

#[test]
fn defaults_follow_the_xdg_base_directories_under_home() {
    let dirs = DataDirs::from_env(env(&[("HOME", "/home/u")])).unwrap();
    assert_eq!(dirs.data, PathBuf::from("/home/u/.local/share/vietbrowser"));
    assert_eq!(
        dirs.shell,
        PathBuf::from("/home/u/.local/share/vietbrowser/Shell")
    );
    assert_eq!(
        dirs.profile,
        PathBuf::from("/home/u/.local/share/vietbrowser/Profiles/Default")
    );
    assert_eq!(
        dirs.engine,
        PathBuf::from("/home/u/.local/share/vietbrowser/Profiles/Default/Engine")
    );
    assert_eq!(dirs.cache, PathBuf::from("/home/u/.cache/vietbrowser"));
    assert_eq!(
        dirs.content_cache,
        PathBuf::from("/home/u/.cache/vietbrowser/content")
    );
    assert_eq!(
        dirs.logs,
        PathBuf::from("/home/u/.local/state/vietbrowser/logs")
    );
}

#[test]
fn absolute_xdg_variables_replace_the_defaults() {
    let dirs = DataDirs::from_env(env(&[
        ("HOME", "/home/u"),
        ("XDG_DATA_HOME", "/d"),
        ("XDG_CACHE_HOME", "/c"),
        ("XDG_STATE_HOME", "/s"),
    ]))
    .unwrap();
    assert_eq!(dirs.shell, PathBuf::from("/d/vietbrowser/Shell"));
    assert_eq!(dirs.content_cache, PathBuf::from("/c/vietbrowser/content"));
    assert_eq!(dirs.logs, PathBuf::from("/s/vietbrowser/logs"));
}

#[test]
fn relative_or_empty_xdg_variables_are_ignored() {
    let dirs = DataDirs::from_env(env(&[
        ("HOME", "/home/u"),
        ("XDG_DATA_HOME", "relative/data"),
        ("XDG_CACHE_HOME", ""),
    ]))
    .unwrap();
    assert_eq!(dirs.data, PathBuf::from("/home/u/.local/share/vietbrowser"));
    assert_eq!(dirs.cache, PathBuf::from("/home/u/.cache/vietbrowser"));
}

#[test]
fn chrome_and_content_data_are_separate_directories() {
    let dirs = DataDirs::from_env(env(&[("HOME", "/home/u")])).unwrap();
    assert!(!dirs.engine.starts_with(&dirs.shell));
    assert!(!dirs.shell.starts_with(&dirs.engine));
    assert!(!dirs.content_cache.starts_with(&dirs.shell));
}

#[test]
fn a_missing_or_relative_home_without_xdg_variables_is_an_error() {
    assert_eq!(DataDirs::from_env(env(&[])), Err(PathsError::NoHome));
    assert_eq!(
        DataDirs::from_env(env(&[("HOME", "home/u")])),
        Err(PathsError::NoHome)
    );
    let all_xdg = DataDirs::from_env(env(&[
        ("XDG_DATA_HOME", "/d"),
        ("XDG_CACHE_HOME", "/c"),
        ("XDG_STATE_HOME", "/s"),
    ]));
    assert!(all_xdg.is_ok());
}

#[cfg(unix)]
#[test]
fn create_all_makes_private_directories() {
    use std::os::unix::fs::PermissionsExt;
    let tmp = tempfile::tempdir().unwrap();
    let root = tmp.path().to_str().unwrap();
    let dirs = DataDirs::from_env(env(&[("HOME", root)])).unwrap();
    dirs.create_all().unwrap();
    for dir in [
        &dirs.shell,
        &dirs.engine,
        &dirs.profile,
        &dirs.content_cache,
        &dirs.logs,
    ] {
        let mode = std::fs::metadata(dir).unwrap().permissions().mode() & 0o777;
        assert_eq!(mode, 0o700, "{}", dir.display());
    }
    // Idempotent.
    dirs.create_all().unwrap();
}

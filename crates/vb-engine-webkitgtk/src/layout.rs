//! Data directories of the two engine environments (design D8,
//! engine-host/engine-environments).
//!
//! ```text
//! $XDG_DATA_HOME/vietbrowser/Shell/                     chrome-context website data
//! $XDG_DATA_HOME/vietbrowser/Profiles/Default/Engine/   content-context website data
//! $XDG_CACHE_HOME/vietbrowser/chrome/                   chrome-context caches
//! $XDG_CACHE_HOME/vietbrowser/content/                  content-context caches
//! ```
//!
//! The chrome context is created by the shell (Tauri) with [`DataLayout::chrome_data`]; the
//! content context by [`crate::WebKitEngine`]. Nothing falls back to a shared or temporary
//! directory: a directory that cannot be created or written is a [`StartupError`] naming it.

use crate::preflight::StartupError;
use std::path::{Path, PathBuf};

/// The application's directory name under the XDG base directories.
pub const APP_DIR: &str = "vietbrowser";

/// Where each engine environment keeps its data.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DataLayout {
    /// Chrome-context website data (`Shell/`).
    pub chrome_data: PathBuf,
    /// Chrome-context caches.
    pub chrome_cache: PathBuf,
    /// Content-context website data (`Profiles/Default/Engine/`).
    pub content_data: PathBuf,
    /// Content-context caches.
    pub content_cache: PathBuf,
}

impl DataLayout {
    /// The layout under explicit base directories (`$XDG_DATA_HOME`, `$XDG_CACHE_HOME`).
    pub fn new(data_home: &Path, cache_home: &Path) -> Self {
        let data = data_home.join(APP_DIR);
        let cache = cache_home.join(APP_DIR);
        DataLayout {
            chrome_data: data.join("Shell"),
            chrome_cache: cache.join("chrome"),
            content_data: data.join("Profiles").join("Default").join("Engine"),
            content_cache: cache.join("content"),
        }
    }

    /// The layout for the current user, from the XDG base-directory variables (defaults
    /// `~/.local/share` and `~/.cache`; relative values are ignored, as the XDG specification
    /// requires).
    pub fn from_env() -> Result<Self, StartupError> {
        let home = std::env::var_os("HOME")
            .map(PathBuf::from)
            .filter(|p| p.is_absolute());
        let base = |var: &str, default: &[&str]| -> Result<PathBuf, StartupError> {
            if let Some(p) = std::env::var_os(var).map(PathBuf::from)
                && p.is_absolute()
            {
                return Ok(p);
            }
            let Some(home) = &home else {
                return Err(StartupError::DataDirectory {
                    path: PathBuf::from(format!("${var}")),
                    error: "neither this variable nor HOME is set to an absolute path".into(),
                });
            };
            Ok(default.iter().fold(home.clone(), |p, c| p.join(c)))
        };
        Ok(DataLayout::new(
            &base("XDG_DATA_HOME", &[".local", "share"])?,
            &base("XDG_CACHE_HOME", &[".cache"])?,
        ))
    }

    /// Every directory of the layout.
    pub fn directories(&self) -> [&Path; 4] {
        [
            &self.chrome_data,
            &self.chrome_cache,
            &self.content_data,
            &self.content_cache,
        ]
    }

    /// Creates the directories (private to the user) and checks that each is writable. Reuses
    /// existing directories, so data persists across launches.
    pub fn ensure(&self) -> Result<(), StartupError> {
        for dir in self.directories() {
            ensure_writable_dir(dir)?;
        }
        Ok(())
    }
}

/// Creates `dir` (mode 0700 for new directories) and proves it writable by creating and removing
/// a probe file.
pub fn ensure_writable_dir(dir: &Path) -> Result<(), StartupError> {
    use std::os::unix::fs::DirBuilderExt;
    let fail = |e: std::io::Error| StartupError::DataDirectory {
        path: dir.to_path_buf(),
        error: e.to_string(),
    };
    std::fs::DirBuilder::new()
        .recursive(true)
        .mode(0o700)
        .create(dir)
        .map_err(fail)?;
    let probe = dir.join(format!(".vb-write-probe-{}", std::process::id()));
    std::fs::OpenOptions::new()
        .write(true)
        .create_new(true)
        .open(&probe)
        .map_err(fail)?;
    std::fs::remove_file(&probe).map_err(fail)?;
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn layout_follows_design_d8() {
        let l = DataLayout::new(Path::new("/d"), Path::new("/c"));
        assert_eq!(l.chrome_data, Path::new("/d/vietbrowser/Shell"));
        assert_eq!(
            l.content_data,
            Path::new("/d/vietbrowser/Profiles/Default/Engine")
        );
        assert_eq!(l.chrome_cache, Path::new("/c/vietbrowser/chrome"));
        assert_eq!(l.content_cache, Path::new("/c/vietbrowser/content"));
        let dirs = l.directories();
        for (i, a) in dirs.iter().enumerate() {
            for b in &dirs[i + 1..] {
                assert!(!a.starts_with(b) && !b.starts_with(a), "{a:?} / {b:?}");
            }
        }
    }

    #[test]
    fn ensure_creates_private_directories_and_reuses_them() {
        use std::os::unix::fs::PermissionsExt;
        let tmp = tempfile::tempdir().unwrap();
        let l = DataLayout::new(&tmp.path().join("data"), &tmp.path().join("cache"));
        l.ensure().unwrap();
        for d in l.directories() {
            let mode = std::fs::metadata(d).unwrap().permissions().mode();
            assert_eq!(mode & 0o777, 0o700, "{d:?}");
            assert_eq!(
                std::fs::read_dir(d).unwrap().count(),
                0,
                "probe left in {d:?}"
            );
        }
        std::fs::write(l.content_data.join("keep"), b"x").unwrap();
        l.ensure().unwrap();
        assert!(l.content_data.join("keep").exists());
    }

    #[test]
    fn unwritable_directory_is_an_error_naming_the_path() {
        let tmp = tempfile::tempdir().unwrap();
        // A regular file where a directory must go: creation fails for any user, root included.
        let blocker = tmp.path().join("data");
        std::fs::write(&blocker, b"").unwrap();
        let l = DataLayout::new(&blocker, &tmp.path().join("cache"));
        let err = l.ensure().unwrap_err();
        match &err {
            StartupError::DataDirectory { path, .. } => assert_eq!(path, &l.chrome_data),
            other => panic!("unexpected {other:?}"),
        }
        assert!(
            err.to_string()
                .contains(&l.chrome_data.display().to_string())
        );
    }
}

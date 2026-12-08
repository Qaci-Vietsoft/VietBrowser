//! Per-user data locations (design D8), resolved in one place.
//!
//! Linux layout, from the XDG base directories:
//!
//! ```text
//! $XDG_DATA_HOME/vietbrowser/            (default ~/.local/share/vietbrowser/)
//!   Shell/                 chrome-context website data (and, from wry, its cache: finding A4)
//!   Profiles/Default/
//!     Engine/              content-context website data
//!     history.sqlite
//!     prefs.sqlite
//! $XDG_CACHE_HOME/vietbrowser/content/   content-context engine cache
//! $XDG_STATE_HOME/vietbrowser/logs/      diagnostics-*.log
//! ```
//!
//! A relative or empty XDG variable is ignored, as the XDG Base Directory specification requires,
//! and the default under `$HOME` is used instead.

use std::ffi::OsString;
use std::io;
use std::path::{Path, PathBuf};

/// Directory name of the application under each base directory.
pub const APP_DIR: &str = "vietbrowser";

/// Every location the application writes to.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DataDirs {
    /// `$XDG_DATA_HOME/vietbrowser`.
    pub data: PathBuf,
    /// The chrome context's website data directory (`Shell/`).
    pub shell: PathBuf,
    /// The profile directory (`Profiles/Default/`): history and preferences databases.
    pub profile: PathBuf,
    /// The content context's website data directory (`Profiles/Default/Engine/`).
    pub engine: PathBuf,
    /// `$XDG_CACHE_HOME/vietbrowser`.
    pub cache: PathBuf,
    /// The content context's engine cache (`$XDG_CACHE_HOME/vietbrowser/content/`).
    pub content_cache: PathBuf,
    /// The diagnostics log directory (`$XDG_STATE_HOME/vietbrowser/logs/`).
    pub logs: PathBuf,
}

/// Why the locations could not be determined.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum PathsError {
    /// `HOME` is unset or not absolute, and an XDG variable that would replace it is missing.
    NoHome,
}

impl std::fmt::Display for PathsError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            PathsError::NoHome => f.write_str("HOME is not set to an absolute path"),
        }
    }
}

impl std::error::Error for PathsError {}

impl DataDirs {
    /// The locations for the environment `env` (in the application: `std::env::var_os`).
    pub fn from_env(env: impl Fn(&str) -> Option<OsString>) -> Result<Self, PathsError> {
        let absolute = |name: &str| {
            env(name)
                .map(PathBuf::from)
                .filter(|p| p.is_absolute() && !p.as_os_str().is_empty())
        };
        let home = absolute("HOME");
        let base = |var: &str, default: &str| -> Result<PathBuf, PathsError> {
            match absolute(var) {
                Some(p) => Ok(p),
                None => home
                    .as_ref()
                    .map(|h| h.join(default))
                    .ok_or(PathsError::NoHome),
            }
        };
        let data = base("XDG_DATA_HOME", ".local/share")?.join(APP_DIR);
        let cache = base("XDG_CACHE_HOME", ".cache")?.join(APP_DIR);
        let state = base("XDG_STATE_HOME", ".local/state")?.join(APP_DIR);
        let profile = data.join("Profiles").join("Default");
        Ok(DataDirs {
            shell: data.join("Shell"),
            engine: profile.join("Engine"),
            profile,
            content_cache: cache.join("content"),
            cache,
            logs: state.join("logs"),
            data,
        })
    }

    /// The locations for this process's environment.
    pub fn from_process_env() -> Result<Self, PathsError> {
        Self::from_env(|k| std::env::var_os(k))
    }

    /// Creates every directory that does not exist yet, readable by the user only.
    pub fn create_all(&self) -> io::Result<()> {
        for dir in [
            &self.shell,
            &self.engine,
            &self.profile,
            &self.content_cache,
            &self.logs,
        ] {
            create_private_dir(dir)?;
        }
        Ok(())
    }
}

fn create_private_dir(dir: &Path) -> io::Result<()> {
    let mut builder = std::fs::DirBuilder::new();
    builder.recursive(true);
    #[cfg(unix)]
    {
        use std::os::unix::fs::DirBuilderExt;
        builder.mode(0o700);
    }
    builder.create(dir)
}

//! Helpers shared by the vb-storage integration tests.
#![allow(dead_code)]

use std::fs;
use std::path::{Path, PathBuf};
use tempfile::TempDir;
use vb_storage::{Storage, StoragePaths};

/// A profile directory with the IO actor running on it.
pub struct Profile {
    pub dir: TempDir,
    pub paths: StoragePaths,
    pub storage: Storage,
}

impl Profile {
    pub fn new() -> Profile {
        let dir = tempfile::tempdir().expect("tempdir");
        let paths = StoragePaths::in_profile_dir(dir.path());
        let storage = Storage::open(&paths).expect("open storage");
        assert_eq!(
            storage.report,
            Default::default(),
            "fresh profile, no reset"
        );
        Profile {
            dir,
            paths,
            storage,
        }
    }

    /// Shuts the actor down and opens the same profile again.
    pub fn reopen(self) -> Profile {
        self.storage.shutdown().expect("shutdown");
        let storage = Storage::open(&self.paths).expect("reopen storage");
        Profile { storage, ..self }
    }
}

/// `path` with `suffix` appended (`history.sqlite` -> `history.sqlite-wal`).
pub fn companion(path: &Path, suffix: &str) -> PathBuf {
    let mut s = path.as_os_str().to_owned();
    s.push(suffix);
    PathBuf::from(s)
}

/// Whether any of the database's files (main, `-wal`, `-shm`) contains `needle`.
pub fn db_files_contain(path: &Path, needle: &[u8]) -> bool {
    ["", "-wal", "-shm"].iter().any(|suffix| {
        fs::read(companion(path, suffix))
            .map(|bytes| bytes.windows(needle.len()).any(|w| w == needle))
            .unwrap_or(false)
    })
}

/// Files in `dir` whose name starts with `prefix`.
pub fn files_starting_with(dir: &Path, prefix: &str) -> Vec<PathBuf> {
    let mut out: Vec<PathBuf> = fs::read_dir(dir)
        .expect("read dir")
        .map(|e| e.expect("entry").path())
        .filter(|p| {
            p.file_name()
                .and_then(|n| n.to_str())
                .is_some_and(|n| n.starts_with(prefix))
        })
        .collect();
    out.sort();
    out
}

pub const MINUTE: i64 = 60 * 1000;
pub const HOUR: i64 = 60 * MINUTE;
pub const DAY: i64 = 24 * HOUR;
/// A fixed "now" (2026-12-08T00:00:00Z) so that tests never read the clock.
pub const NOW: i64 = 1_796_688_000_000;

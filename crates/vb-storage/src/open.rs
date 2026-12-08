//! Opening a database file: connection PRAGMAs, integrity check, migrations, and recovery from a
//! damaged file (design D8; browsing-history "Corrupted database").
//!
//! When a file cannot be used because of its content (SQLite reports it corrupt or not a
//! database, the integrity check fails, a migration fails, or its schema version is unknown),
//! the file and its `-wal`/`-shm` companions are renamed to `<name>.corrupt-<unix_ms>`, a new
//! empty database is created in its place, and a [`ResetInfo`] tells the caller so that it can
//! notify the user. Errors caused by the environment rather than the file (permissions, a lock
//! held by another process, a full disk, I/O errors) are returned unchanged and never move the
//! file. There is no fallback to another location.

use crate::error::{Result, StorageError};
use crate::migrate::{self, MigrateError, Migration};
use rusqlite::{Connection, ErrorCode};
use std::fmt;
use std::fs;
use std::path::{Path, PathBuf};
use std::time::{SystemTime, UNIX_EPOCH};

/// A database that could not be used and was replaced by a new empty one.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ResetInfo {
    /// Where the unusable file was moved, byte for byte. Its `-wal` and `-shm` companions, when
    /// they still existed, were moved next to it with the same suffixes (SQLite itself removes a
    /// WAL without valid frames when the failed connection closes).
    pub backup_path: PathBuf,
    /// Why the file could not be used.
    pub reason: ResetReason,
}

/// Why a database file could not be used.
#[derive(Debug, Clone, PartialEq, Eq)]
#[non_exhaustive]
pub enum ResetReason {
    /// SQLite reported the file as corrupt or not a database, or the integrity check failed.
    Corrupt(String),
    /// A schema migration failed.
    MigrationFailed {
        /// The migration that failed.
        version: u32,
        /// SQLite's message.
        message: String,
    },
    /// The stored schema version is newer than this build supports, or invalid.
    UnknownVersion {
        /// The stored `user_version`.
        found: i64,
        /// The newest version this build supports.
        supported: u32,
    },
}

impl fmt::Display for ResetReason {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            ResetReason::Corrupt(m) => write!(f, "database is damaged: {m}"),
            ResetReason::MigrationFailed { version, message } => {
                write!(f, "schema migration {version} failed: {message}")
            }
            ResetReason::UnknownVersion { found, supported } => write!(
                f,
                "schema version {found} is not supported (newest known: {supported})"
            ),
        }
    }
}

/// Why one open attempt failed.
enum OpenFailure {
    /// The file's content is unusable; moving it aside and starting fresh is the remedy.
    Unusable(ResetReason),
    /// Anything else; returned to the caller as is.
    Fatal(StorageError),
}

/// SQLite result codes that describe the file's content, as opposed to the environment.
fn is_content_error(code: ErrorCode) -> bool {
    matches!(
        code,
        ErrorCode::DatabaseCorrupt
            | ErrorCode::NotADatabase
            | ErrorCode::Unknown
            | ErrorCode::ConstraintViolation
            | ErrorCode::TypeMismatch
    )
}

/// The SQLite result code of an error, including errors that point into SQL text (raised by
/// `execute_batch`, for example a migration statement).
fn error_code(e: &rusqlite::Error) -> Option<ErrorCode> {
    match e {
        rusqlite::Error::SqliteFailure(error, _) | rusqlite::Error::SqlInputError { error, .. } => {
            Some(error.code)
        }
        _ => None,
    }
}

fn classify(e: rusqlite::Error, reason: impl FnOnce(String) -> ResetReason) -> OpenFailure {
    match error_code(&e) {
        Some(code) if is_content_error(code) => OpenFailure::Unusable(reason(e.to_string())),
        _ => OpenFailure::Fatal(e.into()),
    }
}

fn corrupt(e: rusqlite::Error) -> OpenFailure {
    classify(e, ResetReason::Corrupt)
}

/// Opens (creating if needed) the database at `path` and brings its schema up to date. A file
/// whose content is unusable is moved aside and replaced; the returned [`ResetInfo`] says so.
pub(crate) fn open_store(
    path: &Path,
    migrations: &[Migration],
) -> Result<(Connection, Option<ResetInfo>)> {
    if let Some(dir) = path.parent().filter(|d| !d.as_os_str().is_empty()) {
        fs::create_dir_all(dir)?;
    }
    match try_open(path, migrations) {
        Ok(conn) => Ok((conn, None)),
        Err(OpenFailure::Fatal(e)) => Err(e),
        Err(OpenFailure::Unusable(reason)) => {
            let backup_path = move_aside(path)?;
            match try_open(path, migrations) {
                Ok(conn) => Ok((
                    conn,
                    Some(ResetInfo {
                        backup_path,
                        reason,
                    }),
                )),
                Err(OpenFailure::Fatal(e)) => Err(e),
                Err(OpenFailure::Unusable(again)) => Err(StorageError::Unusable(again)),
            }
        }
    }
}

/// One attempt: open, configure, check, migrate. The connection is dropped (closed) on failure,
/// so the file can be renamed afterwards on every platform.
fn try_open(path: &Path, migrations: &[Migration]) -> Result<Connection, OpenFailure> {
    let mut conn = Connection::open(path).map_err(corrupt)?;
    configure(&conn).map_err(corrupt)?;
    check_integrity(&conn)?;
    migrate::migrate(&mut conn, migrations).map_err(|e| match e {
        MigrateError::UnknownVersion { found, supported } => {
            OpenFailure::Unusable(ResetReason::UnknownVersion { found, supported })
        }
        MigrateError::Failed { version, error } => classify(error, |message| {
            ResetReason::MigrationFailed { version, message }
        }),
        MigrateError::Sqlite(e) => corrupt(e),
    })?;
    Ok(conn)
}

/// Applies the per-connection settings of design D8. `temp_store=MEMORY` keeps sorter and
/// temporary-table data (which can contain titles and URLs) out of temporary files.
fn configure(conn: &Connection) -> rusqlite::Result<()> {
    let _mode: String = conn.query_row("PRAGMA journal_mode=WAL", [], |r| r.get(0))?;
    conn.execute_batch("PRAGMA secure_delete=ON; PRAGMA foreign_keys=ON; PRAGMA temp_store=MEMORY;")
}

/// Runs `PRAGMA quick_check`; anything but a single `ok` row marks the file as corrupt.
fn check_integrity(conn: &Connection) -> Result<(), OpenFailure> {
    let rows: Vec<String> = conn
        .prepare("PRAGMA quick_check(5)")
        .and_then(|mut stmt| stmt.query_map([], |r| r.get(0))?.collect())
        .map_err(corrupt)?;
    if rows.len() == 1 && rows[0] == "ok" {
        Ok(())
    } else {
        Err(OpenFailure::Unusable(ResetReason::Corrupt(rows.join("; "))))
    }
}

/// `path` with `suffix` appended to its file name (`history.sqlite` -> `history.sqlite-wal`).
pub(crate) fn companion(path: &Path, suffix: &str) -> PathBuf {
    let mut s = path.as_os_str().to_owned();
    s.push(suffix);
    PathBuf::from(s)
}

/// Renames the file and its `-wal`/`-shm` companions to an unused `<name>.corrupt-<unix_ms>`
/// name and returns the new path of the main file.
fn move_aside(path: &Path) -> Result<PathBuf> {
    let name = path
        .file_name()
        .ok_or_else(|| StorageError::InvalidInput(format!("not a file path: {}", path.display())))?
        .to_string_lossy()
        .into_owned();
    let stamp = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map_or(0, |d| d.as_millis());
    let mut backup = path.with_file_name(format!("{name}.corrupt-{stamp}"));
    let mut n = 1;
    while backup.exists() || companion(&backup, "-wal").exists() {
        backup = path.with_file_name(format!("{name}.corrupt-{stamp}-{n}"));
        n += 1;
    }
    if path.exists() {
        fs::rename(path, &backup)?;
    }
    for suffix in ["-wal", "-shm"] {
        let from = companion(path, suffix);
        if from.exists() {
            fs::rename(&from, companion(&backup, suffix))?;
        }
    }
    Ok(backup)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::migrate::{HISTORY, schema_version};

    #[test]
    fn fresh_database_gets_pragmas_and_schema() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("nested/profile/history.sqlite");
        let (conn, reset) = open_store(&path, HISTORY).unwrap();
        assert!(reset.is_none());
        assert_eq!(schema_version(&conn).unwrap(), 1);
        let mode: String = conn
            .query_row("PRAGMA journal_mode", [], |r| r.get(0))
            .unwrap();
        assert_eq!(mode, "wal");
        let secure: i64 = conn
            .query_row("PRAGMA secure_delete", [], |r| r.get(0))
            .unwrap();
        assert_eq!(secure, 1);
        let fk: i64 = conn
            .query_row("PRAGMA foreign_keys", [], |r| r.get(0))
            .unwrap();
        assert_eq!(fk, 1);
    }

    #[test]
    fn foreign_schema_is_moved_aside_as_migration_failure() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("history.sqlite");
        {
            let conn = Connection::open(&path).unwrap();
            conn.execute_batch("CREATE TABLE urls(something_else)")
                .unwrap();
        }
        let (conn, reset) = open_store(&path, HISTORY).unwrap();
        let reset = reset.expect("reset reported");
        assert!(matches!(
            reset.reason,
            ResetReason::MigrationFailed { version: 1, .. }
        ));
        assert!(reset.backup_path.exists());
        assert_eq!(schema_version(&conn).unwrap(), 1);
    }

    #[test]
    fn newer_schema_is_moved_aside() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("history.sqlite");
        {
            let conn = Connection::open(&path).unwrap();
            conn.pragma_update(None, "user_version", 7).unwrap();
        }
        let (_conn, reset) = open_store(&path, HISTORY).unwrap();
        assert_eq!(
            reset.unwrap().reason,
            ResetReason::UnknownVersion {
                found: 7,
                supported: 1
            }
        );
    }

    #[test]
    fn environment_errors_do_not_move_the_file() {
        let dir = tempfile::tempdir().unwrap();
        // A directory where the database file should be: SQLite cannot open it.
        let path = dir.path().join("history.sqlite");
        fs::create_dir(&path).unwrap();
        let err = open_store(&path, HISTORY).unwrap_err();
        assert!(matches!(err, StorageError::Sqlite(_)), "{err:?}");
        assert!(path.is_dir(), "left in place");
        assert_eq!(fs::read_dir(dir.path()).unwrap().count(), 1, "no backup");
    }

    #[test]
    fn backup_names_do_not_collide() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("prefs.sqlite");
        let mut backups = Vec::new();
        for _ in 0..3 {
            fs::write(&path, vec![0x5a; 4096]).unwrap();
            fs::write(companion(&path, "-wal"), b"stale wal").unwrap();
            backups.push(move_aside(&path).unwrap());
        }
        for b in &backups {
            assert_eq!(fs::read(b).unwrap(), vec![0x5a; 4096]);
            assert_eq!(fs::read(companion(b, "-wal")).unwrap(), b"stale wal");
        }
        backups.sort();
        backups.dedup();
        assert_eq!(backups.len(), 3);
    }
}

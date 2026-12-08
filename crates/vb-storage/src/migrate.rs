//! Forward-only numbered schema migrations (design D8).
//!
//! Each database has a list of embedded SQL migrations numbered from 1. The schema version is
//! kept in SQLite's `user_version`. At open, every migration newer than the stored version runs
//! in one transaction together with the `user_version` update, so a database is either fully
//! migrated or left untouched.

use rusqlite::{Connection, TransactionBehavior};

/// One schema migration.
#[derive(Debug, Clone, Copy)]
pub(crate) struct Migration {
    /// The schema version this migration produces (1, 2, ...).
    pub version: u32,
    /// The SQL to run; may contain several statements.
    pub sql: &'static str,
}

/// Migrations of `history.sqlite`.
pub(crate) const HISTORY: &[Migration] = &[Migration {
    version: 1,
    sql: include_str!("../migrations/history/0001_init.sql"),
}];

/// Migrations of `prefs.sqlite`.
pub(crate) const PREFS: &[Migration] = &[Migration {
    version: 1,
    sql: include_str!("../migrations/prefs/0001_init.sql"),
}];

/// Why migrating failed.
#[derive(Debug)]
pub(crate) enum MigrateError {
    /// The stored version is newer than (or outside) what this build knows.
    UnknownVersion {
        /// The stored `user_version`.
        found: i64,
        /// The newest version this build knows.
        supported: u32,
    },
    /// A migration's SQL (or the version update) failed.
    Failed {
        /// The migration that failed.
        version: u32,
        /// The SQLite error.
        error: rusqlite::Error,
    },
    /// Reading the version or committing failed.
    Sqlite(rusqlite::Error),
}

impl From<rusqlite::Error> for MigrateError {
    fn from(e: rusqlite::Error) -> Self {
        MigrateError::Sqlite(e)
    }
}

/// The newest version in `migrations` (0 when empty).
pub(crate) fn latest(migrations: &[Migration]) -> u32 {
    migrations.last().map_or(0, |m| m.version)
}

/// Reads the schema version (`user_version`).
pub(crate) fn schema_version(conn: &Connection) -> rusqlite::Result<i64> {
    conn.pragma_query_value(None, "user_version", |r| r.get(0))
}

/// Brings the database to the newest version in `migrations`. Returns the version reached.
pub(crate) fn migrate(
    conn: &mut Connection,
    migrations: &[Migration],
) -> Result<u32, MigrateError> {
    let supported = latest(migrations);
    let found = schema_version(conn)?;
    let current = u32::try_from(found)
        .ok()
        .filter(|v| *v <= supported)
        .ok_or(MigrateError::UnknownVersion { found, supported })?;
    if current == supported {
        return Ok(current);
    }
    let tx = conn.transaction_with_behavior(TransactionBehavior::Immediate)?;
    for m in migrations.iter().filter(|m| m.version > current) {
        tx.execute_batch(m.sql)
            .and_then(|()| tx.pragma_update(None, "user_version", m.version))
            .map_err(|error| MigrateError::Failed {
                version: m.version,
                error,
            })?;
    }
    tx.commit()?;
    Ok(supported)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn assert_numbered(migrations: &[Migration]) {
        for (i, m) in migrations.iter().enumerate() {
            assert_eq!(
                m.version as usize,
                i + 1,
                "migrations are numbered 1, 2, ..."
            );
            assert!(!m.sql.trim().is_empty());
        }
    }

    #[test]
    fn migration_lists_are_numbered_from_one() {
        assert_numbered(HISTORY);
        assert_numbered(PREFS);
    }

    #[test]
    fn migrate_runs_once_and_sets_user_version() {
        let mut conn = Connection::open_in_memory().unwrap();
        assert_eq!(migrate(&mut conn, HISTORY).unwrap(), 1);
        assert_eq!(schema_version(&conn).unwrap(), 1);
        // A second run is a no-op (the CREATE statements would fail if they ran again).
        assert_eq!(migrate(&mut conn, HISTORY).unwrap(), 1);
    }

    #[test]
    fn newer_version_is_rejected() {
        let mut conn = Connection::open_in_memory().unwrap();
        conn.pragma_update(None, "user_version", 99).unwrap();
        assert!(matches!(
            migrate(&mut conn, HISTORY),
            Err(MigrateError::UnknownVersion {
                found: 99,
                supported: 1
            })
        ));
    }

    #[test]
    fn failed_migration_leaves_the_database_untouched() {
        let mut conn = Connection::open_in_memory().unwrap();
        // A foreign table with a clashing name makes migration 1 fail half-way.
        conn.execute_batch("CREATE TABLE visits(x)").unwrap();
        let err = migrate(&mut conn, HISTORY).unwrap_err();
        assert!(matches!(err, MigrateError::Failed { version: 1, .. }));
        assert_eq!(schema_version(&conn).unwrap(), 0);
        let urls: i64 = conn
            .query_row(
                "SELECT count(*) FROM sqlite_schema WHERE name = 'urls'",
                [],
                |r| r.get(0),
            )
            .unwrap();
        assert_eq!(urls, 0, "the partial migration was rolled back");
    }
}

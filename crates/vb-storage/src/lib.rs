//! Local storage: IO actor, migrations, history and preferences (design D8).
//!
//! [`Storage::open`] starts the IO actor thread (design D6), which owns the SQLite connections
//! of `history.sqlite` and `prefs.sqlite`. The core talks to it through the cloneable
//! [`HistoryHandle`] and [`PrefsHandle`]. A database whose file is unusable is kept under a
//! backup name and replaced by an empty one; [`OpenReport`] says so, so that the user can be
//! notified.
#![forbid(unsafe_code)]

mod actor;
mod error;
mod history;
mod migrate;
mod open;
mod prefs;

pub use actor::{OpenReport, Pending, Storage, StoragePaths};
pub use error::{Result, StorageError};
pub use history::{DeleteSummary, HistoryHandle, NewVisit, SuggestCandidate, Transition, UrlMatch};
pub use open::{ResetInfo, ResetReason};
pub use prefs::PrefsHandle;

#[cfg(test)]
mod tests {
    /// The bundled SQLite must provide FTS5 on every platform (design D8).
    #[test]
    fn bundled_sqlite_has_fts5() {
        let db = rusqlite::Connection::open_in_memory().expect("open");
        db.execute_batch(
            "CREATE VIRTUAL TABLE t USING fts5(x, tokenize='unicode61 remove_diacritics 0');
             INSERT INTO t(x) VALUES ('hello world');",
        )
        .expect("fts5 available");
        let n: i64 = db
            .query_row("SELECT count(*) FROM t WHERE t MATCH '\"hel\"*'", [], |r| {
                r.get(0)
            })
            .expect("query");
        assert_eq!(n, 1);
    }
}

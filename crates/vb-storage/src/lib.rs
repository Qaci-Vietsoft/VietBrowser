//! Local storage: IO actor, migrations, history and preferences (design D8).
#![forbid(unsafe_code)]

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

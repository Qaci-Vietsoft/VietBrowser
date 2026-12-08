//! Opening, migrations, recovery from a corrupted file, preferences and the actor (2.9).

mod common;

use common::*;
use rusqlite::Connection;
use serde_json::json;
use std::fs;
use std::path::Path;
use std::thread;
use vb_storage::{ResetReason, Storage, StorageError, Transition};

fn user_version(path: &Path) -> i64 {
    Connection::open(path)
        .unwrap()
        .pragma_query_value(None, "user_version", |r| r.get(0))
        .unwrap()
}

fn table_names(path: &Path) -> Vec<String> {
    let conn = Connection::open(path).unwrap();
    let mut stmt = conn
        .prepare("SELECT name FROM sqlite_schema WHERE type IN ('table', 'index') ORDER BY name")
        .unwrap();
    stmt.query_map([], |r| r.get(0))
        .unwrap()
        .collect::<Result<_, _>>()
        .unwrap()
}

#[test]
fn fresh_profile_gets_schema_v1() {
    let p = Profile::new();
    p.storage.shutdown().unwrap();
    assert_eq!(user_version(&p.paths.history), 1);
    assert_eq!(user_version(&p.paths.prefs), 1);
    let names = table_names(&p.paths.history);
    for expected in ["urls", "visits", "visits_time", "visits_url", "urls_fts"] {
        assert!(
            names.iter().any(|n| n == expected),
            "{expected} in {names:?}"
        );
    }
    assert!(table_names(&p.paths.prefs).iter().any(|n| n == "prefs"));
}

#[test]
fn reopening_is_idempotent_and_keeps_data() {
    let p = Profile::new();
    p.storage
        .history
        .record_visit("https://a.example/", "Trang chủ", NOW, Transition::Typed)
        .unwrap();
    p.storage
        .prefs
        .set("ui.language", json!("vi"), NOW)
        .unwrap();
    let p = p.reopen();
    assert_eq!(p.storage.report, Default::default(), "no reset on reopen");
    assert_eq!(
        p.storage
            .history
            .query(None, None, 10)
            .unwrap()
            .entries
            .len(),
        1
    );
    assert_eq!(
        p.storage.prefs.get("ui.language").unwrap(),
        Some(json!("vi"))
    );
    let p = p.reopen();
    p.storage.shutdown().unwrap();
    assert_eq!(user_version(&p.paths.history), 1);
}

// covers: browsing-history/durable-local-storage#corrupted-database
#[test]
fn corrupted_history_is_backed_up_and_replaced() {
    let dir = tempfile::tempdir().unwrap();
    let paths = vb_storage::StoragePaths::in_profile_dir(dir.path());
    let garbage: Vec<u8> = (0..16 * 1024u32).map(|i| (i * 7 + 13) as u8).collect();
    fs::write(&paths.history, &garbage).unwrap();

    let storage = Storage::open(&paths).expect("startup continues");

    // The user is told, and why.
    let reset = storage
        .report
        .history_reset
        .clone()
        .expect("history reset reported");
    assert!(
        matches!(reset.reason, ResetReason::Corrupt(_)),
        "{:?}",
        reset.reason
    );
    assert!(storage.report.prefs_reset.is_none(), "prefs were fine");
    // The corrupted file is preserved under a backup name, byte for byte.
    let backups = files_starting_with(dir.path(), "history.sqlite.corrupt-");
    assert_eq!(backups, std::slice::from_ref(&reset.backup_path));
    assert_eq!(fs::read(&reset.backup_path).unwrap(), garbage);
    // A new, empty history database is in place and browsing keeps working.
    let h = &storage.history;
    assert!(h.query(None, None, 10).unwrap().entries.is_empty());
    h.record_visit("https://example.com/", "Example", NOW, Transition::Typed)
        .unwrap();
    assert_eq!(h.query(Some("example"), None, 10).unwrap().entries.len(), 1);
    storage.shutdown().unwrap();
    assert_eq!(user_version(&paths.history), 1);

    // The next start finds a healthy database.
    let again = Storage::open(&paths).unwrap();
    assert_eq!(again.report, Default::default());
    assert_eq!(
        again.history.query(None, None, 10).unwrap().entries.len(),
        1
    );
}

#[test]
fn corrupted_prefs_are_backed_up_and_replaced() {
    let dir = tempfile::tempdir().unwrap();
    let paths = vb_storage::StoragePaths::in_profile_dir(dir.path());
    fs::write(
        &paths.prefs,
        b"SQLite format 3\0 but then nonsense".repeat(200),
    )
    .unwrap();
    let storage = Storage::open(&paths).unwrap();
    let reset = storage
        .report
        .prefs_reset
        .clone()
        .expect("prefs reset reported");
    assert!(reset.backup_path.exists());
    assert!(storage.report.history_reset.is_none());
    assert!(storage.prefs.all().unwrap().is_empty());
    storage.prefs.set("k", json!(1), NOW).unwrap();
    assert_eq!(storage.prefs.get("k").unwrap(), Some(json!(1)));
}

#[test]
fn damaged_page_inside_a_valid_database_is_detected() {
    let p = Profile::new();
    let long_title = "Trang tin tức ".repeat(80);
    for i in 0..20 {
        p.storage
            .history
            .record_visit(
                &format!("https://e.example/{i}"),
                &long_title,
                NOW,
                Transition::Link,
            )
            .unwrap();
    }
    p.storage.shutdown().unwrap();
    // Keep the header intact but overwrite every page after the first with noise.
    let mut bytes = fs::read(&p.paths.history).unwrap();
    assert!(bytes.len() > 3 * 4096, "several pages");
    for (i, b) in bytes.iter_mut().enumerate().skip(4096) {
        *b = (i * 31 % 251) as u8;
    }
    fs::write(&p.paths.history, &bytes).unwrap();
    let storage = Storage::open(&p.paths).unwrap();
    let reset = storage
        .report
        .history_reset
        .clone()
        .expect("reset reported");
    assert_eq!(fs::read(&reset.backup_path).unwrap(), bytes);
    assert!(
        storage
            .history
            .query(None, None, 10)
            .unwrap()
            .entries
            .is_empty()
    );
}

#[test]
fn unopenable_location_is_an_error_not_a_reset() {
    let dir = tempfile::tempdir().unwrap();
    let paths = vb_storage::StoragePaths::in_profile_dir(dir.path());
    fs::create_dir(&paths.history).unwrap();
    let err = Storage::open(&paths).unwrap_err();
    assert!(matches!(err, StorageError::Sqlite(_)), "{err:?}");
    assert!(files_starting_with(dir.path(), "history.sqlite.corrupt-").is_empty());
}

#[test]
fn prefs_get_set_all_remove() {
    let p = Profile::new();
    let prefs = &p.storage.prefs;
    assert_eq!(prefs.get("search.defaultEngine").unwrap(), None);
    prefs
        .set("search.defaultEngine", json!("coccoc"), NOW)
        .unwrap();
    prefs
        .set(
            "startup.homepage",
            json!({"url": "https://vnexpress.net/"}),
            NOW,
        )
        .unwrap();
    prefs
        .set("future.unknownKey", json!([1, 2, 3]), NOW)
        .unwrap();
    prefs
        .set("search.defaultEngine", json!("google"), NOW + 1)
        .unwrap();
    assert_eq!(
        prefs.get("search.defaultEngine").unwrap(),
        Some(json!("google"))
    );
    let all = prefs.all().unwrap();
    assert_eq!(all.len(), 3);
    assert_eq!(
        all["future.unknownKey"],
        json!([1, 2, 3]),
        "unknown keys are preserved"
    );
    assert!(prefs.remove("startup.homepage").unwrap());
    assert!(!prefs.remove("startup.homepage").unwrap());
    assert!(matches!(
        prefs.set("", json!(1), NOW),
        Err(StorageError::InvalidInput(_))
    ));
    let p = p.reopen();
    let all = p.storage.prefs.all().unwrap();
    assert_eq!(
        all.keys().collect::<Vec<_>>(),
        ["future.unknownKey", "search.defaultEngine"]
    );
}

#[test]
fn prefs_with_invalid_json_read_as_absent() {
    let p = Profile::new();
    p.storage.prefs.set("good", json!(true), NOW).unwrap();
    p.storage.shutdown().unwrap();
    Connection::open(&p.paths.prefs)
        .unwrap()
        .execute(
            "INSERT INTO prefs (key, value_json, updated_ms) VALUES ('bad', '{not json', 0)",
            [],
        )
        .unwrap();
    let p = Profile {
        storage: Storage::open(&p.paths).unwrap(),
        ..p
    };
    assert_eq!(p.storage.prefs.get("bad").unwrap(), None);
    assert_eq!(p.storage.prefs.all().unwrap().len(), 1);
    assert_eq!(p.storage.prefs.get("good").unwrap(), Some(json!(true)));
}

#[test]
fn handles_work_across_threads_and_after_shutdown_report_closed() {
    let p = Profile::new();
    let workers: Vec<_> = (0..4)
        .map(|t| {
            let h = p.storage.history.clone();
            thread::spawn(move || {
                for i in 0..10 {
                    h.record_visit(
                        &format!("https://t{t}.example/{i}"),
                        "",
                        NOW + i,
                        Transition::Link,
                    )
                    .unwrap();
                }
            })
        })
        .collect();
    for w in workers {
        w.join().unwrap();
    }
    p.storage.history.flush().unwrap();
    assert_eq!(
        p.storage
            .history
            .query(None, None, 500)
            .unwrap()
            .entries
            .len(),
        40
    );

    let prefs = p.storage.prefs.clone();
    p.storage.history.shutdown().unwrap();
    assert!(matches!(prefs.get("x"), Err(StorageError::Closed)));
    assert!(matches!(
        p.storage.history.flush(),
        Err(StorageError::Closed)
    ));
    // Shutting down again is harmless.
    prefs.shutdown().unwrap();
    p.storage.shutdown().unwrap();
}

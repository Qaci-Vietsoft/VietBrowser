//! History through the IO actor: recording, listing, search (2.11) and deletion (2.12).

mod common;

use common::*;
use vb_protocol::{TimeRange, VisitId};
use vb_storage::{DeleteSummary, HistoryHandle, NewVisit, StorageError, Transition};

/// Titles of the visits `query` returns, in order.
fn titles(h: &HistoryHandle, text: Option<&str>) -> Vec<String> {
    h.query(text, None, 100)
        .expect("query")
        .entries
        .into_iter()
        .map(|e| e.title)
        .collect()
}

fn found(h: &HistoryHandle, text: &str, title: &str) -> bool {
    titles(h, Some(text)).iter().any(|t| t == title)
        && h.search(text, 10)
            .expect("search")
            .iter()
            .any(|m| m.title == title)
}

#[test]
fn visits_are_listed_newest_first() {
    let p = Profile::new();
    let h = &p.storage.history;
    let a = h
        .record_visit("https://a.example/", "A", NOW - 2 * HOUR, Transition::Typed)
        .unwrap();
    let b = h
        .record_visit("https://b.example/", "B", NOW - HOUR, Transition::Link)
        .unwrap();
    let c = h
        .record_visit("https://a.example/", "", NOW, Transition::Link)
        .unwrap();
    assert!(a.is_valid() && b.is_valid() && c.is_valid());
    let page = h.query(None, None, 10).unwrap();
    let got: Vec<(VisitId, &str, &str, i64)> = page
        .entries
        .iter()
        .map(|e| (e.id, e.url.as_str(), e.title.as_str(), e.visit_ms))
        .collect();
    assert_eq!(
        got,
        [
            (c, "https://a.example/", "A", NOW),
            (b, "https://b.example/", "B", NOW - HOUR),
            (a, "https://a.example/", "A", NOW - 2 * HOUR),
        ],
        "an empty title on a later visit keeps the known title"
    );
    assert_eq!(page.next_before, None);
}

#[test]
fn paging_by_time_keeps_same_timestamp_visits_together() {
    let p = Profile::new();
    let h = &p.storage.history;
    // Five visits; the 2nd to 4th newest share one timestamp (a redirect chain).
    let times = [
        NOW,
        NOW - MINUTE,
        NOW - MINUTE,
        NOW - MINUTE,
        NOW - 2 * MINUTE,
    ];
    for (i, t) in times.iter().enumerate() {
        h.record_visit(
            &format!("https://e.example/{i}"),
            "",
            *t,
            Transition::Redirect,
        )
        .unwrap();
    }
    let first = h.query(None, None, 2).unwrap();
    assert_eq!(
        first.entries.len(),
        4,
        "the page takes the whole same-time group"
    );
    assert_eq!(first.next_before, Some(NOW - MINUTE));
    let second = h.query(None, first.next_before, 2).unwrap();
    assert_eq!(second.entries.len(), 1);
    assert_eq!(second.entries[0].visit_ms, NOW - 2 * MINUTE);
    assert_eq!(second.next_before, None);

    let plain = h.query(None, None, 1).unwrap();
    assert_eq!(plain.entries.len(), 1);
    assert_eq!(plain.next_before, Some(NOW));
    assert!(h.query(None, None, 0).unwrap().entries.is_empty());
}

#[test]
fn title_update_changes_listing_and_search() {
    let p = Profile::new();
    let h = &p.storage.history;
    h.record_visit("https://vn.example/", "", NOW, Transition::Typed)
        .unwrap();
    assert!(h.update_title("https://vn.example/", "Trang chủ").unwrap());
    assert_eq!(titles(h, None), ["Trang chủ"]);
    assert!(found(h, "trang chu", "Trang chủ"));
    assert!(h.update_title("https://vn.example/", "Tin mới").unwrap());
    assert!(
        titles(h, Some("trang chu")).is_empty(),
        "old title is out of the index"
    );
    assert!(found(h, "tin moi", "Tin mới"));
    assert!(!h.update_title("https://unknown.example/", "x").unwrap());
}

#[test]
fn reload_is_recorded_without_inflating_counts() {
    let p = Profile::new();
    let h = &p.storage.history;
    let url = "https://reload.example/";
    h.record_visit(url, "Reload", NOW - 3 * MINUTE, Transition::Typed)
        .unwrap();
    h.record_visit(url, "Reload", NOW - 2 * MINUTE, Transition::Reload)
        .unwrap();
    h.record_visit(url, "Reload", NOW - MINUTE, Transition::Reload)
        .unwrap();
    h.record_visit(url, "Reload", NOW, Transition::Link)
        .unwrap();
    assert_eq!(
        h.query(None, None, 10).unwrap().entries.len(),
        4,
        "every visit is listed"
    );
    let m = &h.search("reload", 10).unwrap()[0];
    assert_eq!((m.visit_count, m.typed_count, m.last_visit_ms), (2, 1, NOW));
}

#[test]
fn transitions_have_distinct_stable_codes() {
    let codes: Vec<i64> = Transition::ALL.iter().map(|t| t.code()).collect();
    assert_eq!(codes, [0, 1, 2, 3, 4, 5]);
    assert!(!Transition::Reload.counts_as_visit());
    assert!(
        Transition::ALL
            .iter()
            .filter(|t| t.counts_as_typed())
            .eq([&Transition::Typed])
    );
}

#[test]
fn top_sites_order_by_visit_count_then_recency() {
    let p = Profile::new();
    let h = &p.storage.history;
    for i in 0..3 {
        h.record_visit(
            "https://often.example/",
            "Often",
            NOW - i * HOUR,
            Transition::Link,
        )
        .unwrap();
    }
    h.record_visit("https://old.example/", "Old", NOW - DAY, Transition::Link)
        .unwrap();
    h.record_visit("https://new.example/", "New", NOW, Transition::Link)
        .unwrap();
    let urls: Vec<String> = h
        .top_sites(10)
        .unwrap()
        .into_iter()
        .map(|s| s.url)
        .collect();
    assert_eq!(
        urls,
        [
            "https://often.example/",
            "https://new.example/",
            "https://old.example/"
        ]
    );
    assert_eq!(h.top_sites(1).unwrap().len(), 1);
}

// covers: browsing-history/search-history#diacritics-ignored
#[test]
fn search_ignores_diacritics() {
    let p = Profile::new();
    let h = &p.storage.history;
    h.record_visit(
        "https://amthuc.example/pho",
        "Hướng dẫn nấu phở",
        NOW,
        Transition::Link,
    )
    .unwrap();
    h.record_visit("https://other.example/", "Bánh mì", NOW, Transition::Link)
        .unwrap();
    assert!(found(h, "huong dan nau pho", "Hướng dẫn nấu phở"));
    assert!(
        found(h, "HUONG DAN", "Hướng dẫn nấu phở"),
        "case-insensitive"
    );
    assert!(
        found(h, "huo da", "Hướng dẫn nấu phở"),
        "word prefixes match"
    );
    assert_eq!(titles(h, Some("huong dan nau pho")), ["Hướng dẫn nấu phở"]);
}

// covers: browsing-history/search-history#letter-đ-folded
#[test]
fn search_folds_letter_d_with_stroke() {
    let p = Profile::new();
    let h = &p.storage.history;
    h.record_visit(
        "https://sach.example/",
        "Đường sách Đà Lạt",
        NOW,
        Transition::Link,
    )
    .unwrap();
    assert!(found(h, "duong sach da lat", "Đường sách Đà Lạt"));
    assert!(found(h, "đường sách đà lạt", "Đường sách Đà Lạt"));
    assert!(found(h, "DUONG", "Đường sách Đà Lạt"));
}

// covers: browsing-history/search-history#accented-query-matches-unaccented-title
#[test]
fn accented_query_matches_unaccented_title() {
    let p = Profile::new();
    let h = &p.storage.history;
    h.record_visit(
        "https://travel.example/",
        "Ha Noi travel guide",
        NOW,
        Transition::Link,
    )
    .unwrap();
    assert!(found(h, "Hà Nội", "Ha Noi travel guide"));
}

// covers: localization/unicode-normalization#decomposed-input-matches
#[test]
fn decomposed_query_matches_precomposed_title() {
    let p = Profile::new();
    let h = &p.storage.history;
    h.record_visit("https://vn.example/", "Tiếng Việt", NOW, Transition::Link)
        .unwrap();
    // The same words typed in decomposed form (base letters + combining marks).
    let decomposed = "Tie\u{302}\u{301}ng Vie\u{302}\u{323}t";
    assert_ne!(decomposed, "Tiếng Việt");
    assert!(found(h, decomposed, "Tiếng Việt"));
    // Stored text is NFC: a decomposed title is stored precomposed.
    h.record_visit(
        "https://d.example/",
        "Pho\u{31B}\u{309} bo\u{300}",
        NOW,
        Transition::Link,
    )
    .unwrap();
    assert!(titles(h, None).contains(&"Phở bò".to_owned()));
}

// covers: browsing-history/search-history#query-syntax-is-not-interpreted
#[test]
fn query_syntax_is_matched_literally() {
    let p = Profile::new();
    let h = &p.storage.history;
    let syntax_titles = [
        "Say \"hello\" world",
        "cats OR dogs",
        "C++ tutorial * stars",
        "pho NEAR bun",
        "salt AND pepper",
        "title:secret column",
        "(paren) group",
        "caret ^start",
        "minus -sign",
    ];
    for (i, t) in syntax_titles.iter().enumerate() {
        h.record_visit(&format!("https://s.example/{i}"), t, NOW, Transition::Link)
            .unwrap();
    }
    h.record_visit("https://plain.example/", "cats dogs", NOW, Transition::Link)
        .unwrap();
    // Operators are words to be matched, not syntax: "cats OR dogs" needs all three words.
    assert_eq!(titles(h, Some("cats OR dogs")), ["cats OR dogs"]);
    assert_eq!(titles(h, Some("salt AND pepper")), ["salt AND pepper"]);
    assert_eq!(titles(h, Some("pho NEAR bun")), ["pho NEAR bun"]);
    assert_eq!(titles(h, Some("say \"hello\"")), ["Say \"hello\" world"]);
    assert_eq!(titles(h, Some("title:secret")), ["title:secret column"]);
    assert_eq!(titles(h, Some("(paren)")), ["(paren) group"]);

    // None of these may fail, whatever they contain.
    let hostile = [
        "\"",
        "\"\"",
        "\"unterminated",
        "*",
        "**",
        "a*b",
        "OR",
        "AND",
        "NOT",
        "NEAR",
        "NEAR(a b, 2)",
        "a OR",
        "OR b",
        "-",
        "-x",
        "^",
        "^x",
        "(",
        ")",
        "()",
        "(a OR b)",
        ":",
        "title:",
        "url_f:x",
        "title_f:x",
        "{title_f url_f}: x",
        "+",
        "a + b",
        "'",
        "''",
        ";",
        "--",
        "/*",
        "\\",
        "%",
        "_",
        "\u{0}",
        "a\u{0}b",
        "*\"(:^-)\"*",
        "rank:1",
    ];
    for q in hostile {
        let page = h.query(Some(q), None, 50);
        assert!(page.is_ok(), "query {q:?}: {page:?}");
        let ranked = h.search(q, 10);
        assert!(ranked.is_ok(), "search {q:?}: {ranked:?}");
    }
    // Punctuation-only text is matched literally as a substring.
    assert_eq!(titles(h, Some("^")), ["caret ^start"]);
    assert_eq!(titles(h, Some("++")), ["C++ tutorial * stars"]);
    assert_eq!(titles(h, Some("*")), ["C++ tutorial * stars"]);
    // Words are matched, punctuation-only pieces are ignored next to words.
    assert_eq!(titles(h, Some("minus - sign")), ["minus -sign"]);
}

#[test]
fn ranked_search_prefers_title_matches_then_recency() {
    let p = Profile::new();
    let h = &p.storage.history;
    h.record_visit(
        "https://dulich.example/hue",
        "Kinh nghiệm",
        NOW,
        Transition::Link,
    )
    .unwrap();
    h.record_visit(
        "https://a.example/1",
        "Du lịch Huế",
        NOW - DAY,
        Transition::Link,
    )
    .unwrap();
    h.record_visit(
        "https://a.example/2",
        "Du lịch Huế mùa thu",
        NOW - HOUR,
        Transition::Link,
    )
    .unwrap();
    let got: Vec<String> = h
        .search("du lich hue", 10)
        .unwrap()
        .into_iter()
        .map(|m| m.url)
        .collect();
    assert_eq!(
        got.len(),
        2,
        "the URL-only page lacks the title words: {got:?}"
    );
    assert_eq!(
        got[0], "https://a.example/1",
        "the shorter, denser title ranks first"
    );
    assert!(h.search("   ", 10).unwrap().is_empty());
    let by_url = h.search("dulich", 10).unwrap();
    assert_eq!(by_url.len(), 1, "URLs are searched too");
}

// covers: browsing-history/delete-history#delete-last-hour
#[test]
fn delete_last_hour_keeps_yesterday() {
    let p = Profile::new();
    let h = &p.storage.history;
    h.record_visit(
        "https://recent.example/",
        "Recent",
        NOW - 30 * MINUTE,
        Transition::Link,
    )
    .unwrap();
    h.record_visit(
        "https://both.example/",
        "Both",
        NOW - 10 * MINUTE,
        Transition::Typed,
    )
    .unwrap();
    h.record_visit("https://both.example/", "Both", NOW - DAY, Transition::Link)
        .unwrap();
    h.record_visit(
        "https://yesterday.example/",
        "Yesterday",
        NOW - DAY - HOUR,
        Transition::Link,
    )
    .unwrap();

    let summary = h.delete_time_range(TimeRange::LastHour, NOW).unwrap();
    assert_eq!((summary.visits, summary.urls), (2, 1));

    let left: Vec<(String, i64)> = h
        .query(None, None, 10)
        .unwrap()
        .entries
        .into_iter()
        .map(|e| (e.title, e.visit_ms))
        .collect();
    assert_eq!(
        left,
        [
            ("Both".to_owned(), NOW - DAY),
            ("Yesterday".to_owned(), NOW - DAY - HOUR)
        ]
    );
    assert!(titles(h, Some("recent")).is_empty(), "gone from search too");
    // The surviving URL's counters are recomputed from its remaining visits.
    let both = &h.search("both", 10).unwrap()[0];
    assert_eq!(
        (both.visit_count, both.typed_count, both.last_visit_ms),
        (1, 0, NOW - DAY)
    );
}

#[test]
fn delete_ranges_and_all_time() {
    let p = Profile::new();
    let h = &p.storage.history;
    for (i, age) in [0, 2 * DAY, 10 * DAY, 30 * DAY].iter().enumerate() {
        h.record_visit(
            &format!("https://r.example/{i}"),
            "R",
            NOW - age,
            Transition::Link,
        )
        .unwrap();
    }
    assert_eq!(
        h.delete_time_range(TimeRange::LastDay, NOW).unwrap().visits,
        1
    );
    assert_eq!(
        h.delete_time_range(TimeRange::Last7Days, NOW)
            .unwrap()
            .visits,
        1
    );
    assert_eq!(
        h.delete_time_range(TimeRange::Last4Weeks, NOW)
            .unwrap()
            .visits,
        1
    );
    assert_eq!(h.query(None, None, 10).unwrap().entries.len(), 1);
    let none = h.delete_range(NOW, NOW + DAY).unwrap();
    assert_eq!((none.visits, none.urls), (0, 0));
    assert_eq!(
        h.delete_time_range(TimeRange::AllTime, NOW).unwrap().urls,
        1
    );
    assert!(h.query(None, None, 10).unwrap().entries.is_empty());
    assert!(h.top_sites(10).unwrap().is_empty());
}

#[test]
fn delete_entries_by_id() {
    let p = Profile::new();
    let h = &p.storage.history;
    let first = h
        .record_visit(
            "https://x.example/",
            "X page",
            NOW - HOUR,
            Transition::Typed,
        )
        .unwrap();
    let second = h
        .record_visit("https://x.example/", "X page", NOW, Transition::Link)
        .unwrap();
    let s = h.delete_visits(&[first, VisitId(999_999)]).unwrap();
    assert_eq!((s.visits, s.urls), (1, 0), "unknown ids are ignored");
    assert!(
        found(h, "x page", "X page"),
        "the URL keeps its other visit"
    );
    let s = h.delete_visits(&[second]).unwrap();
    assert_eq!((s.visits, s.urls), (1, 1));
    assert!(titles(h, Some("x page")).is_empty());
    assert!(h.search("x page", 10).unwrap().is_empty());
}

#[test]
fn delete_site_matches_the_exact_host() {
    let p = Profile::new();
    let h = &p.storage.history;
    for url in [
        "https://example.com/",
        "http://example.com:8080/a",
        "https://EXAMPLE.com./b",
        "https://www.example.com/",
        "https://notexample.com/",
        "https://example.com.vn/",
    ] {
        h.record_visit(url, "Site", NOW, Transition::Link).unwrap();
    }
    h.record_visit("https://example.com/", "Site", NOW - HOUR, Transition::Link)
        .unwrap();
    let s = h.delete_host("Example.com").unwrap();
    assert_eq!((s.visits, s.urls), (4, 3));
    let mut left: Vec<String> = h
        .query(None, None, 10)
        .unwrap()
        .entries
        .into_iter()
        .map(|e| e.url)
        .collect();
    left.sort();
    assert_eq!(
        left,
        [
            "https://example.com.vn/",
            "https://notexample.com/",
            "https://www.example.com/"
        ]
    );
    assert!(matches!(
        h.delete_host("a/b"),
        Err(StorageError::InvalidInput(_))
    ));
}

// covers: browsing-history/delete-history#deleted-text-not-recoverable-from-search-index
#[test]
fn deleted_text_is_gone_from_search_and_database_files() {
    let p = Profile::new();
    let h = &p.storage.history;
    let db = p.paths.history.clone();
    // A unique word in plain ASCII and one with Vietnamese marks (stored NFC; indexed folded).
    let ascii = "xylophonequark";
    let accented = "Quỳnhđặcbiệtzz";
    let folded = vb_i18n::fold(accented);
    let slug = "secret-slug-8841";
    let title = format!("Bài viết {ascii} {accented}");
    for i in 0..50 {
        h.record_visit(
            &format!("https://keep.example/{i}"),
            "Tin tức hằng ngày",
            NOW,
            Transition::Link,
        )
        .unwrap();
    }
    let id = h
        .record_visit(
            &format!("https://news.example/{slug}"),
            &title,
            NOW,
            Transition::Link,
        )
        .unwrap();
    h.flush().unwrap();

    // The scan finds the words while they are stored (it would not prove anything otherwise).
    for needle in [ascii, accented, folded.as_str(), slug] {
        assert!(
            db_files_contain(&db, needle.as_bytes()),
            "{needle:?} present before delete"
        );
    }
    assert!(found(h, ascii, &title));

    let s = h.delete_visits(&[id]).unwrap();
    assert_eq!((s.visits, s.urls), (1, 1));

    for q in [ascii, accented, folded.as_str(), "xylophone"] {
        assert!(
            h.query(Some(q), None, 10).unwrap().entries.is_empty(),
            "{q:?}"
        );
        assert!(h.search(q, 10).unwrap().is_empty(), "{q:?}");
    }
    let raw_scan = || {
        for needle in [ascii, accented, folded.as_str(), slug] {
            assert!(
                !db_files_contain(&db, needle.as_bytes()),
                "{needle:?} still in the database files"
            );
        }
    };
    // While the database is open (the WAL was checkpointed and truncated) ...
    raw_scan();
    // ... and after it is closed.
    p.storage.shutdown().unwrap();
    raw_scan();
}

fn visit(url: &str, title: &str, visit_ms: i64, transition: Transition) -> NewVisit {
    NewVisit {
        url: url.into(),
        title: title.into(),
        visit_ms,
        transition,
    }
}

#[test]
fn batched_visits_are_recorded_in_one_call() {
    let p = Profile::new();
    let h = &p.storage.history;
    let ids = h
        .record_visits(&[
            visit(
                "https://a.example/",
                "A",
                NOW - 2 * MINUTE,
                Transition::Typed,
            ),
            visit("https://b.example/", "B", NOW - MINUTE, Transition::Link),
            visit("https://a.example/", "", NOW, Transition::Reload),
        ])
        .unwrap();
    assert_eq!(ids.len(), 3);
    assert!(ids.windows(2).all(|w| w[0].get() < w[1].get()));
    assert_eq!(titles(h, None), ["A", "B", "A"]);
    let a = &h.search("a.example", 10).unwrap()[0];
    // The reload is a visit but adds to neither count; the empty title keeps "A".
    assert_eq!(
        (a.visit_count, a.typed_count, a.title.as_str()),
        (1, 1, "A")
    );
    // One invalid visit rejects the whole batch.
    assert!(
        h.record_visits(&[
            visit("https://c.example/", "C", NOW, Transition::Link),
            visit("", "", NOW, Transition::Link),
        ])
        .is_err()
    );
    assert!(h.search("c.example", 10).unwrap().is_empty());
}

#[test]
fn delete_url_removes_exactly_that_url() {
    let p = Profile::new();
    let h = &p.storage.history;
    for (url, ms) in [
        ("https://example.com/", NOW - 3 * MINUTE),
        ("https://example.com/", NOW - 2 * MINUTE),
        ("https://example.com/other", NOW - MINUTE),
    ] {
        h.record_visit(url, "Example", ms, Transition::Link)
            .unwrap();
    }
    let s = h.delete_url("https://example.com/").unwrap();
    assert_eq!((s.visits, s.urls), (2, 1));
    let left: Vec<String> = h
        .query(None, None, 10)
        .unwrap()
        .entries
        .into_iter()
        .map(|e| e.url)
        .collect();
    assert_eq!(left, ["https://example.com/other"]);
    assert_eq!(
        h.delete_url("https://nothing.example/").unwrap(),
        DeleteSummary::default()
    );
}

#[test]
fn suggestion_candidates_put_url_prefix_matches_first_with_recent_visits() {
    let p = Profile::new();
    let h = &p.storage.history;
    let mut visits = Vec::new();
    for i in 0..12 {
        let transition = if i % 2 == 0 {
            Transition::Typed
        } else {
            Transition::Link
        };
        visits.push(visit(
            "https://vnexpress.net/",
            "Tin nhanh",
            NOW - i * DAY,
            transition,
        ));
    }
    visits.push(visit(
        "https://www.vnexplorer.example/",
        "Explorer",
        NOW,
        Transition::Link,
    ));
    visits.push(visit(
        "https://blog.example/vnex-review",
        "Review of vnex",
        NOW,
        Transition::Link,
    ));
    visits.push(visit(
        "https://vi.wikipedia.org/wiki/Da_Nang",
        "Đà Nẵng - Wikipedia",
        NOW,
        Transition::Link,
    ));
    h.record_visits(&visits).unwrap();

    let c = h.suggest("VNEX", 10).wait().unwrap();
    let urls: Vec<&str> = c.iter().map(|c| c.url.as_str()).collect();
    assert_eq!(
        urls,
        [
            "https://vnexpress.net/",
            "https://www.vnexplorer.example/",
            "https://blog.example/vnex-review"
        ]
    );
    assert!(c[0].url_prefix_match && c[1].url_prefix_match && !c[2].url_prefix_match);
    assert_eq!(c[0].typed_count, 6);
    assert_eq!(c[0].recent_visits.len(), 10, "at most the last 10 visits");
    assert_eq!(c[0].recent_visits[0], (NOW, Transition::Typed));
    assert_eq!(c[0].recent_visits[1], (NOW - DAY, Transition::Link));

    // Full-text matches are folded: "da nang" finds the Vietnamese title.
    let c = h.suggest("da nang", 10).wait().unwrap();
    assert_eq!(c.len(), 1);
    assert_eq!(c[0].title, "Đà Nẵng - Wikipedia");
    assert!(!c[0].url_prefix_match);

    // Limits and blank text.
    assert_eq!(h.suggest("vnex", 1).wait().unwrap().len(), 1);
    assert!(h.suggest("  ", 10).wait().unwrap().is_empty());
    // A pending answer is taken once.
    let mut pending = h.suggest("vnex", 10);
    h.flush().unwrap();
    assert_eq!(pending.try_take().unwrap().unwrap().len(), 3);
    assert!(matches!(
        pending.try_take(),
        Some(Err(StorageError::Closed))
    ));
}

#[test]
fn pending_answers_after_shutdown_report_closed() {
    let p = Profile::new();
    let h = p.storage.history.clone();
    p.storage.shutdown().unwrap();
    assert!(matches!(
        h.suggest("x", 5).wait(),
        Err(StorageError::Closed)
    ));
}

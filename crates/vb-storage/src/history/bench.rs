//! History search benchmark on 100,000 entries (browsing-history "Search performance";
//! informational, AC8-L). Ignored in normal runs; run it with
//!
//! ```sh
//! cargo test -p vb-storage --release -- --ignored --nocapture bench_
//! ```
//!
//! It prints timings for two-word queries (newest-first listing and ranked search), for
//! deletions on the full database, and how many deleted entries' unique words could still be
//! found in the raw database files afterwards.

use super::{HistoryDb, Transition};
use crate::migrate;
use crate::open::{companion, open_store};
use std::collections::BTreeSet;
use std::fs;
use std::path::Path;
use std::time::{Duration, Instant};
use vb_protocol::VisitId;

const ENTRIES: usize = 100_000;
const RUNS: usize = 30;
/// Entries given a unique word, deleted afterwards for the residue scan.
const MARKED: usize = 500;

const WORDS: &[&str] = &[
    "hướng",
    "dẫn",
    "nấu",
    "phở",
    "bò",
    "gà",
    "cơm",
    "bánh",
    "mì",
    "Hà",
    "Nội",
    "Sài",
    "Gòn",
    "Đà",
    "Nẵng",
    "Lạt",
    "du",
    "lịch",
    "tin",
    "tức",
    "thời",
    "sự",
    "thể",
    "thao",
    "bóng",
    "đá",
    "kinh",
    "tế",
    "giáo",
    "dục",
    "sức",
    "khỏe",
    "công",
    "nghệ",
    "điện",
    "thoại",
    "máy",
    "tính",
    "xe",
    "ô",
    "tô",
    "nhà",
    "đất",
    "việc",
    "làm",
    "học",
    "tiếng",
    "Anh",
    "Việt",
    "Nam",
    "thế",
    "giới",
    "văn",
    "hóa",
    "giải",
    "trí",
    "âm",
    "nhạc",
    "phim",
    "ảnh",
    "sách",
    "truyện",
    "thị",
    "trường",
    "chứng",
    "khoán",
    "ngân",
    "hàng",
    "giá",
    "vàng",
    "tiết",
    "mùa",
    "hè",
    "đông",
    "xuân",
    "thu",
    "cà",
    "phê",
    "trà",
    "sữa",
    "chè",
    "quán",
    "ăn",
    "đường",
    "phố",
    "chợ",
    "Tết",
    "lễ",
    "hội",
    "gia",
    "đình",
    "trẻ",
    "em",
    "người",
    "cao",
    "tuổi",
    "bệnh",
    "viện",
    "bác",
    "sĩ",
    "thuốc",
    "review",
    "top",
    "cách",
    "mẹo",
    "hay",
    "nhất",
    "mới",
    "2026",
    "Huế",
    "Cần",
    "Thơ",
    "biển",
    "núi",
    "rừng",
    "sông",
    "hồ",
    "cầu",
    "đèn",
    "lồng",
    "áo",
    "dài",
    "nón",
    "lá",
];
const SITES: &[&str] = &[
    "vnexpress.net",
    "tuoitre.vn",
    "thanhnien.vn",
    "dantri.com.vn",
    "zingnews.vn",
    "vietnamnet.vn",
    "cafef.vn",
    "genk.vn",
    "tinhte.vn",
    "voz.vn",
    "shopee.vn",
    "tiki.vn",
    "lazada.vn",
    "baomoi.com",
    "kenh14.vn",
    "24h.com.vn",
    "soha.vn",
    "vtv.vn",
    "nhandan.vn",
    "laodong.vn",
];

/// A small deterministic generator (no dependency, same data on every run).
struct Lcg(u64);

impl Lcg {
    fn next(&mut self) -> usize {
        self.0 = self
            .0
            .wrapping_mul(6_364_136_223_846_793_005)
            .wrapping_add(1_442_695_040_888_963_407);
        (self.0 >> 33) as usize
    }

    fn pick<'a>(&mut self, items: &[&'a str]) -> &'a str {
        items[self.next() % items.len()]
    }
}

struct Stats {
    median: Duration,
    p95: Duration,
    max: Duration,
}

fn measure<T>(mut f: impl FnMut() -> T) -> (Stats, T) {
    for _ in 0..3 {
        f();
    }
    let mut times = Vec::with_capacity(RUNS);
    let mut last = None;
    for _ in 0..RUNS {
        let start = Instant::now();
        last = Some(f());
        times.push(start.elapsed());
    }
    times.sort();
    let stats = Stats {
        median: times[RUNS / 2],
        p95: times[(RUNS * 95).div_ceil(100) - 1],
        max: times[RUNS - 1],
    };
    (stats, last.expect("ran"))
}

fn ms(d: Duration) -> String {
    format!("{:.2} ms", d.as_secs_f64() * 1000.0)
}

/// The numbers `n` for which `uniqword<n>zq` occurs in the database files (main and WAL).
fn marked_words_in_files(path: &Path) -> BTreeSet<String> {
    const PREFIX: &[u8] = b"uniqword";
    let mut found = BTreeSet::new();
    for suffix in ["", "-wal"] {
        let Ok(bytes) = fs::read(companion(path, suffix)) else {
            continue;
        };
        for (at, _) in bytes
            .windows(PREFIX.len())
            .enumerate()
            .filter(|(_, w)| *w == PREFIX)
        {
            let rest = &bytes[at + PREFIX.len()..];
            if rest.len() >= 8 && rest[..6].iter().all(u8::is_ascii_digit) && &rest[6..8] == b"zq" {
                found.insert(String::from_utf8_lossy(&rest[..6]).into_owned());
            }
        }
    }
    found
}

// covers: browsing-history/search-history#search-performance
#[test]
#[ignore = "benchmark; run: cargo test -p vb-storage --release -- --ignored --nocapture bench_"]
fn bench_history_search_100k() {
    let dir = tempfile::tempdir().unwrap();
    let path = dir.path().join("history.sqlite");
    let (conn, _) = open_store(&path, migrate::HISTORY).unwrap();
    let mut db = HistoryDb::new(conn);

    // 100,000 URLs, one visit each, one per minute going back ~69 days; titles of 5-10 words.
    let now: i64 = 1_796_688_000_000;
    let mut rng = Lcg(0x5eed);
    let mut rows: Vec<(String, String, i64)> = Vec::with_capacity(ENTRIES);
    for i in 0..ENTRIES {
        let n = 5 + rng.next() % 6;
        let mut words: Vec<&str> = (0..n).map(|_| rng.pick(WORDS)).collect();
        let marked = i % (ENTRIES / MARKED) == 0;
        let unique = format!("uniqword{i:06}zq");
        if marked {
            words.push(&unique);
        }
        let title = words.join(" ");
        let url = format!("https://{}/bai-viet/{}-{i}", rng.pick(SITES), words[0]);
        rows.push((url, title, now - i as i64 * 60_000));
    }
    let start = Instant::now();
    db.record_visits_bulk(
        rows.iter()
            .map(|(u, t, ms)| (u.as_str(), t.as_str(), *ms, Transition::Link)),
    )
    .unwrap();
    let insert = start.elapsed();
    db.checkpoint_truncate().unwrap();
    let size = fs::metadata(&path).unwrap().len();

    println!("\n== history search benchmark: {ENTRIES} entries, {RUNS} runs each ==");
    println!("bulk insert (one transaction): {}", ms(insert));
    println!("database file: {:.1} MB", size as f64 / 1e6);
    println!(
        "{:<48} {:>9} {:>11} {:>11} {:>11}",
        "query", "results", "median", "p95", "max"
    );
    let queries = [
        ("huong dan", "common two words"),
        ("Hướng dẫn", "same, accented input"),
        ("pho bo", "two short words (prefixes)"),
        ("giá vàng thị trường", "four words"),
        ("zzzz yyyy", "two words, no match"),
    ];
    let mut worst = Duration::ZERO;
    for (q, label) in queries {
        let (stats, page) = measure(|| db.query(Some(q), None, 50).unwrap());
        println!(
            "{:<48} {:>9} {:>11} {:>11} {:>11}",
            format!("query({q:?}, limit 50) [{label}]"),
            page.entries.len(),
            ms(stats.median),
            ms(stats.p95),
            ms(stats.max)
        );
        worst = worst.max(stats.median);
        let (stats, found) = measure(|| db.search(q, 10).unwrap());
        println!(
            "{:<48} {:>9} {:>11} {:>11} {:>11}",
            format!("search({q:?}, limit 10) [ranked]"),
            found.len(),
            ms(stats.median),
            ms(stats.p95),
            ms(stats.max)
        );
        worst = worst.max(stats.median);
    }
    let (stats, page) = measure(|| db.query(None, None, 50).unwrap());
    println!(
        "{:<48} {:>9} {:>11} {:>11} {:>11}",
        "query(None, limit 50) [list newest]",
        page.entries.len(),
        ms(stats.median),
        ms(stats.p95),
        ms(stats.max)
    );

    // Deletions on the full database (each includes FTS optimize and WAL checkpoint).
    let marked_ids: Vec<VisitId> = (0..ENTRIES)
        .step_by(ENTRIES / MARKED)
        .map(|i| {
            db.query(Some(&format!("uniqword{i:06}zq")), None, 1)
                .unwrap()
                .entries[0]
                .id
        })
        .collect();
    let marked_before = marked_words_in_files(&path);
    let start = Instant::now();
    let s = db.delete_visits(&marked_ids).unwrap();
    println!(
        "delete {} entries by id: {} (urls removed: {})",
        s.visits,
        ms(start.elapsed()),
        s.urls
    );
    let start = Instant::now();
    let s = db.delete_range(now - 60 * 60_000 + 1, i64::MAX).unwrap();
    println!(
        "delete last hour ({} visits): {}",
        s.visits,
        ms(start.elapsed())
    );
    let start = Instant::now();
    let s = db.delete_host("voz.vn").unwrap();
    println!(
        "delete host voz.vn ({} visits): {}",
        s.visits,
        ms(start.elapsed())
    );

    // Residue: how many deleted unique words (title, folded index, URL) remain in the files?
    let before_delete = marked_before.len();
    let residue = marked_words_in_files(&path).len();
    let fts_rows: i64 = db
        .conn()
        .query_row("SELECT count(*) FROM urls_fts", [], |r| r.get(0))
        .unwrap();
    let url_rows: i64 = db
        .conn()
        .query_row("SELECT count(*) FROM urls", [], |r| r.get(0))
        .unwrap();
    println!(
        "deleted unique words found in raw files: {before_delete} of {MARKED} before, \
         {residue} after"
    );
    assert_eq!(
        before_delete, MARKED,
        "the scan sees the words while they are stored"
    );
    println!("rows left: urls {url_rows}, urls_fts {fts_rows}");
    assert_eq!(fts_rows, url_rows, "index and table stay in step");

    // Generous sanity bound only; the budget itself is recorded in the performance baseline.
    assert!(
        worst < Duration::from_secs(1),
        "median search took {worst:?}"
    );
}

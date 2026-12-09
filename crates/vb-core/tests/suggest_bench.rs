//! Omnibox suggestion benchmark on 100,000 history entries (omnibox "Suggestion latency";
//! informational, AC8-L). Ignored in normal runs; run it with
//!
//! ```sh
//! cargo test -p vb-core --release -- --ignored --nocapture bench_
//! ```
//!
//! It measures, for each prefix of a few typed inputs, the time from the `omnibox.query` command
//! to the `omnibox.suggestions` event: the history store's candidate lookup on the IO actor plus
//! the core's ranking, on the simulated engine (which takes no part in suggestions).

mod common;

use common::{Fx, NOW};
use serde_json::json;
use std::time::{Duration, Instant};
use vb_protocol::Event;
use vb_storage::{NewVisit, Transition};

const ENTRIES: usize = 100_000;
const RUNS: usize = 20;
const CHUNK: usize = 5_000;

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
    "giá",
    "vàng",
    "thị",
    "trường",
    "chứng",
    "khoán",
    "nhà",
    "đất",
    "xe",
    "học",
    "tiếng",
    "Anh",
];

const SITES: &[&str] = &[
    "vnexpress.net",
    "tuoitre.vn",
    "thanhnien.vn",
    "dantri.com.vn",
    "zingnews.vn",
    "vietnamnet.vn",
    "voz.vn",
    "tinhte.vn",
    "shopee.vn",
    "tiki.vn",
    "vi.wikipedia.org",
    "github.com",
    "stackoverflow.com",
    "youtube.com",
    "docs.rs",
];

/// A small deterministic generator (no extra dependencies).
struct Lcg(u64);

impl Lcg {
    fn next(&mut self) -> usize {
        self.0 = self
            .0
            .wrapping_mul(6_364_136_223_846_793_005)
            .wrapping_add(1_442_695_040_888_963_407);
        (self.0 >> 33) as usize
    }

    fn pick<'a>(&mut self, from: &[&'a str]) -> &'a str {
        from[self.next() % from.len()]
    }
}

struct Stats {
    median: Duration,
    p95: Duration,
    max: Duration,
}

fn stats(mut samples: Vec<Duration>) -> Stats {
    samples.sort();
    let at = |q: f64| samples[((samples.len() - 1) as f64 * q).round() as usize];
    Stats {
        median: at(0.5),
        p95: at(0.95),
        max: *samples.last().unwrap(),
    }
}

fn ms(d: Duration) -> String {
    format!("{:.2} ms", d.as_secs_f64() * 1000.0)
}

/// Sends one query and waits for its suggestions; returns the time taken and the item count.
fn round_trip(fx: &mut Fx, id: u32, text: &str) -> (Duration, usize) {
    let tab = fx.active();
    let cmd = json!({
        "windowId": fx.w.0,
        "tabId": tab.0,
        "queryId": id,
        "text": text,
        "cursor": text.encode_utf16().count(),
        "allowInline": true,
    });
    let start = Instant::now();
    let r = fx.cmd("omnibox.query", cmd);
    fx.wait_io();
    let took = start.elapsed();
    assert!(r.ok, "{r:?}");
    let items = fx
        .payloads()
        .into_iter()
        .find_map(|e| match e {
            Event::OmniboxSuggestions(s) if s.query_id.0 == id => Some(s.items.len()),
            _ => None,
        })
        .expect("suggestions for the query");
    (took, items)
}

// covers: omnibox/history-suggestions#suggestion-latency
#[test]
#[ignore = "benchmark; run: cargo test -p vb-core --release -- --ignored --nocapture bench_"]
fn bench_omnibox_suggestions_100k() {
    let mut fx = Fx::new();

    // 100,000 URLs, one visit each, one per minute going back ~69 days; titles of 5-10 words.
    // Every 20th visit was typed, so prefix matches have typed URLs to boost and complete.
    let mut rng = Lcg(0x5eed);
    let visits: Vec<NewVisit> = (0..ENTRIES)
        .map(|i| {
            let n = 5 + rng.next() % 6;
            let words: Vec<&str> = (0..n).map(|_| rng.pick(WORDS)).collect();
            let site = rng.pick(SITES);
            NewVisit {
                url: format!("https://{site}/bai-viet/{}-{i}", words[0]),
                title: words.join(" "),
                visit_ms: NOW - i as i64 * 60_000,
                transition: if i % 20 == 0 {
                    Transition::Typed
                } else {
                    Transition::Link
                },
            }
        })
        .collect();
    let start = Instant::now();
    for chunk in visits.chunks(CHUNK) {
        fx.storage.history.record_visits(chunk).unwrap();
    }
    let insert = start.elapsed();
    // Repeat visits to a few home pages, as a user's history has.
    for d in 0..30 {
        for site in ["https://vnexpress.net/", "https://voz.vn/"] {
            fx.storage
                .history
                .record_visit(site, "Trang chủ", NOW - d * 3_600_000, Transition::Typed)
                .unwrap();
        }
    }

    println!("\n== omnibox suggestion benchmark: {ENTRIES} entries, {RUNS} runs per input ==");
    println!(
        "insert ({} transactions of {CHUNK}): {}",
        ENTRIES / CHUNK,
        ms(insert)
    );
    println!(
        "{:<36} {:>7} {:>11} {:>11} {:>11}",
        "typed text (query -> suggestions)", "items", "median", "p95", "max"
    );
    let inputs = ["vnexpress", "huong dan", "giá vàng", "zzqx"];
    let mut id = 0;
    let mut worst = Duration::ZERO;
    let mut all = Vec::new();
    for input in inputs {
        let chars: Vec<char> = input.chars().collect();
        for len in 1..=chars.len() {
            let text: String = chars[..len].iter().collect();
            if text.ends_with(' ') {
                continue;
            }
            let mut samples = Vec::with_capacity(RUNS);
            let mut items = 0;
            for _ in 0..RUNS {
                id += 1;
                let (took, n) = round_trip(&mut fx, id, &text);
                samples.push(took);
                items = n;
            }
            all.extend(samples.iter().copied());
            let s = stats(samples);
            println!(
                "{:<36} {:>7} {:>11} {:>11} {:>11}",
                format!("{text:?}"),
                items,
                ms(s.median),
                ms(s.p95),
                ms(s.max)
            );
            worst = worst.max(s.median);
        }
    }
    let s = stats(all);
    println!(
        "{:<36} {:>7} {:>11} {:>11} {:>11}",
        "all keystrokes",
        "",
        ms(s.median),
        ms(s.p95),
        ms(s.max)
    );
    // Informational on Linux (AC8-L): only a sanity bound. The budget for
    // omnibox/history-suggestions#suggestion-latency comes from the performance baseline.
    assert!(worst < Duration::from_secs(1), "median {worst:?}");
}

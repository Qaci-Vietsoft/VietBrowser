# Performance baseline

All numbers on Linux are **informational** (AC8-L): Linux is the development platform, not a
release platform, and no Linux number is a gate. The binding Windows gates (AC8-W) are measured
on the reference machine in task 7.6, which is deferred.

Sections are added by the tasks that measure them:

- History search, 100,000 entries: task 2.11 (below).
- Omnibox suggestions, 100,000 entries: task 3.10.
- Linux application baseline (L12: cold start, new tab, memory for 10 pages, recovery time,
  against GNOME Web), tab switching with 50 tabs: tasks 5.28 and 7.2.
- Windows: task 7.6 (deferred).

## Linux: history search, 100,000 entries (task 2.11)

- **Command:** `cargo test -p vb-storage --release -- --ignored --nocapture bench_`
  (`crates/vb-storage/src/history/bench.rs`).
- **Date:** 2026-12-08, commit 7ced4ba.
- **Host:** Ubuntu 22.04.5 LTS, Linux 6.8. AMD Ryzen 9 5900X (12 cores, 24 threads), 62 GiB RAM.
  The database was on a SATA SSD in a temporary directory. Bundled SQLite (rusqlite 0.43, bundled).
- **Data:** 100,000 URLs, one visit each, 5 to 10 Vietnamese words per title. Inserted in one
  transaction in 1,140 ms; database file 36.9 MB. Each query ran 30 times.

| Call | Results | Median | p95 | Max |
|---|---|---|---|---|
| `query("huong dan", 50)`, two common words | 50 | 2.12 ms | 3.40 ms | 3.45 ms |
| `search("huong dan", 10)`, ranked | 10 | 2.68 ms | 2.69 ms | 2.70 ms |
| `query("Hướng dẫn", 50)`, accented input | 50 | 2.13 ms | 2.16 ms | 2.18 ms |
| `search("Hướng dẫn", 10)`, ranked | 10 | 2.69 ms | 2.73 ms | 2.73 ms |
| `query("pho bo", 50)`, two short words | 50 | 3.18 ms | 3.22 ms | 3.24 ms |
| `search("pho bo", 10)`, ranked | 10 | 3.95 ms | 3.99 ms | 4.08 ms |
| `query("giá vàng thị trường", 50)`, four words | 2 | 1.85 ms | 1.86 ms | 1.88 ms |
| `search("giá vàng thị trường", 10)`, ranked | 2 | 3.92 ms | 3.95 ms | 3.95 ms |
| two words, no match | 0 | 0.11 ms | 0.11 ms | 0.11 ms |
| list newest 50 (no text) | 50 | 0.03 ms | 0.03 ms | 0.04 ms |

Deletion on the full database (each includes the FTS `optimize` and a WAL checkpoint, with FTS5
secure-delete on):

| Deletion | Time |
|---|---|
| 500 entries by id | 661 ms |
| Last hour (59 visits) | 53 ms |
| Host `voz.vn` (4,914 visits) | 1,024 ms |

Residue check in the same run: 500 of 500 unique words were found in the raw database files
before deletion and 0 after.

The test asserts only a sanity bound (median under 1 s). The history-search budget for
`browsing-history/search-history#search-performance` is set from the Windows reference-machine
baseline (task 7.6); this Linux run is the informational reference until then.

## Linux: omnibox suggestions, 100,000 entries (task 3.10)

- **Command:** `cargo test -p vb-core --release -- --ignored --nocapture bench_`
  (`crates/vb-core/tests/suggest_bench.rs`; also run by `cargo xtask perf`).
- **Date:** 2026-12-08, commit 0fff555.
- **Host:** as above (Ubuntu 22.04.5 LTS, Linux 6.8, AMD Ryzen 9 5900X, 62 GiB RAM, SATA SSD,
  temporary profile directory). Simulated engine (it takes no part in suggestions).
- **What is timed:** from the `omnibox.query` command entering the core to its
  `omnibox.suggestions` event: the history store's candidate lookup on the IO actor (URL-prefix
  matches, then diacritic-insensitive title/URL matches, 24 candidates with their latest visits)
  plus frecency ranking and inline completion on the browser thread.
- **Data:** 100,000 URLs on 15 Vietnamese and international sites, one visit each (every 20th
  typed), 5 to 10 Vietnamese words per title, plus 30 typed visits to two home pages. Inserted
  through `record_visits` in 20 transactions of 5,000 in 3,651 ms. Every prefix of each input was
  queried 20 times.

| Typed text | Median | p95 | Max |
|---|---|---|---|
| `v` | 89.95 ms | 97.07 ms | 98.84 ms |
| `vn` | 43.07 ms | 44.73 ms | 47.56 ms |
| `vne` … `vnexpress` (7 prefixes) | 11.88–25.53 ms | 12.02–30.75 ms | 12.10–36.49 ms |
| `h` | 62.15 ms | 70.31 ms | 78.96 ms |
| `hu` … `huong dan` (7 prefixes) | 9.61–27.21 ms | 11.31–33.76 ms | 11.33–35.27 ms |
| `g` | 44.91 ms | 58.88 ms | 62.33 ms |
| `gi` … `giá vàng` (6 prefixes) | 7.99–39.89 ms | 8.19–54.45 ms | 8.28–54.69 ms |
| `z`, then no match (`zz`, `zzq`, `zzqx`) | 11.88 ms, then 0.11–0.12 ms | 12.38 ms, then ≤ 0.16 ms | 12.55 ms, then ≤ 0.21 ms |
| All 28 keystrokes (560 queries) | 13.31 ms | 62.82 ms | 98.84 ms |

Single-letter inputs are the slowest (most URL-prefix and word-prefix matches to rank in SQLite);
from the second letter on, the median is between 8 and 45 ms. The test asserts only
a sanity bound (every median under 1 s). The budget for
`omnibox/history-suggestions#suggestion-latency` is set from the Windows reference-machine
baseline (task 7.6); this Linux run is the informational reference until then.

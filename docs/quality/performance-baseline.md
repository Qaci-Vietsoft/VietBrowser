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

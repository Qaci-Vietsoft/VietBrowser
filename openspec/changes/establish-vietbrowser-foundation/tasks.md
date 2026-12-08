# Tasks

**Status tags.** `READY`: its group's prerequisites and every gate it lists are met, so it can start now (tasks inside a group run in their listed order). `BLOCKED: <tasks or gates>`: waits for those tasks to be completed or those gates to be `PASSED` in `docs/architecture/feasibility-report.md`. `DEFERRED: <infrastructure>`: needs Windows, macOS, a Windows reference machine, or a remote repository, none of which is available now. `[x]` = **COMPLETED**: implemented, verified with the stated evidence, and `cargo xtask check` passing. Blocked and deferred tasks are never checked off. When a gate changes status, update the report and the tags of the tasks it covers in the same commit (design D15).

**Evidence.** Scenario keys use the format in design D12. Every test carries `covers:` tags; the test's location sets its level (L1, L2, L3-linux, L4-linux, L3-win, L4-win). Results from the simulated engine or the mock protocol are `simulated` evidence: they never verify engine-dependent behavior on any platform (design D4, D12).

**Local gate.** `cargo xtask check` (design D13), available from task 0.7. Hosted CI is not required before Group 7.

## Dependency graph

```mermaid
flowchart LR
  G0["0 Dev environment (READY)"] --> G1["1 Linux feasibility L1-L14"]
  G0 --> G2["2 Shared foundation"]
  G2 --> G3["3 Core + engine abstraction"]
  G2 --> G4["4 UI on mock protocol"]
  G1 -- "passed gates" --> G5["5 Linux integration"]
  G3 --> G5
  G4 --> G5
  G5 --> G7L["7.1-7.3 Linux acceptance (M1-L)"]
  G3 --> G6["6 Windows + macOS (DEFERRED)"]
  G5 --> G6
  G6 --> G7W["7.4-7.8 Windows acceptance (M1-W, DEFERRED)"]
  G7L --> G7W
```

| Group | Status now | Prerequisites | Gates used | Validation |
|---|---|---|---|---|
| 0 Dev environment | COMPLETED except 0.2 (host packages need sudo; the setup script is verified in the ubuntu:22.04 dev container) | none | produces G0 (0.1-0.7) | commands in each task; `cargo xtask check` from 0.7 |
| 1 Linux feasibility | READY (dev container) | 0.1-0.3 | produces L1-L14 | evidence per gate in the feasibility report |
| 2 Shared foundation | COMPLETED (2026-12-08; gate run in the dev container) | G0 | none | `cargo xtask check` |
| 3 Core + abstraction | READY | 2.1-2.3 | none | `cargo xtask check` |
| 4 UI on mock protocol | COMPLETED (2026-12-08; simulated evidence) | 2.1, 2.17 | none | `cargo xtask check` |
| 5 Linux integration | BLOCKED: Groups 3, 4 + gates | Groups 3, 4 | L1-L11, L14 per task | `cargo xtask test --all-linux` + M-linux |
| 6 Windows + macOS | DEFERRED: Windows, macOS | Groups 3-5 (shared code) | W1-W12, M1 | `cargo xtask test --level l3-win\|l4-win` + M-win |
| 7 Validation + release | BLOCKED (7.1-7.3) / DEFERRED (7.4-7.8) | Group 5 / Group 6 | C1 | full suites, trace `--strict` |

## 0. Development environment and local workflow

- **Status:** COMPLETED except 0.2 (2026-12-08): the host package install needs sudo, which this session does not have. The script is verified in the ubuntu:22.04 dev container (0.8), where every gate runs. **Prerequisites:** none.
- **Acceptance criteria:** pinned toolchains and system packages installed by script; local Git; workspace and UI build; one local check command; reproducible in a clean container (AC9).
- **Validation:** the command in each task; `cargo xtask doctor` and `cargo xtask check` once 0.7 is done.
- **Completion:** all tasks checked; 0.1-0.7 together form gate G0.

- [x] 0.1 `READY` Initialize Git at the repository root with a `.gitignore` that excludes `old/`, `models/`, `envs/`, build outputs (`target/`, `node_modules/`, `dist/`), `.env*`, and OS/editor files, and make the first commit with `openspec/` and `docs/`; verify `git status --ignored` shows the unrelated directories as ignored and `git ls-files` lists no model weights or virtual-environment files
  - Result: Git initialized at the repo root on 2026-12-08 with a repo-local identity (robotics@eyecode-desktop.local); `git status --ignored` shows `old/` ignored (`models/`, `envs/` are empty); 36 files tracked, 0 weights/venv files.
- [ ] 0.2 `READY` Write `scripts/setup-ubuntu.sh` (idempotent, `set -euo pipefail`, installs the packages in design D13, reports what it changed) and run it; verify a second run reports no changes and exits 0, and `pkg-config --modversion webkit2gtk-4.1` and `which WebKitWebDriver Xvfb` succeed
- [x] 0.3 `READY` Install Rust with rustup; add `rust-toolchain.toml` (pinned stable, `rustfmt`, `clippy`) and a pinned nightly for fuzzing; install pinned `cargo-deny`, `tauri-cli` 2.x and `cargo-fuzz`; pin Node.js with `.nvmrc`; verify `rustc`, `cargo deny`, `cargo tauri`, `cargo +nightly fuzz` and `node` report the pinned versions
  - Result: rustup 1.29.3; Rust 1.100.1 pinned in `rust-toolchain.toml`; nightly-2026-12-01 (fuzzing only); cargo-deny 0.22.3, cargo-fuzz 0.13.2, tauri-cli 2.13.0 pinned in `scripts/install-toolchains.sh` (idempotent, rerun reports all present); Node v26.14.0 matches `.nvmrc`.
- [x] 0.4 `READY` Create the Cargo workspace with the crates in design D13 (empty libraries with crate docs), `cfg(windows)` gating for `vb-engine-webview2`, `cfg(target_os = "linux")` gating for `vb-engine-webkitgtk`, and bundled SQLite in `vb-storage`; verify `cargo build --workspace` and `cargo test --workspace` pass on Linux, `vb-engine-webview2` compiles to an empty crate on Linux, and an FTS5 smoke test passes
  - Result: Workspace (edition 2024, resolver 3, Rust 1.100.1 pinned) with the 11 D13 crates + xtask; `cargo build/test --workspace` pass on Linux; `vb-engine-webview2` compiles empty on Linux via `#![cfg(windows)]`; bundled-SQLite FTS5 smoke test passes.
- [x] 0.5 `READY` Add `rustfmt.toml`, workspace clippy lints, `#![forbid(unsafe_code)]` in non-platform crates, and `deny.toml` (advisories, licenses, sources); verify `cargo fmt --check`, `cargo clippy --workspace -- -D warnings` and `cargo deny check` pass, and a seeded `unsafe` block in `vb-core` fails the build
  - Result: `rustfmt.toml`, workspace clippy lints, `#![forbid(unsafe_code)]` in the 9 non-platform crates, `deny.toml`; `cargo fmt --check`, `cargo clippy --workspace --all-targets -- -D warnings` and `cargo deny check` (advisories, bans, licenses, sources ok) pass; a seeded `unsafe` block in `vb-core` failed with 'usage of an `unsafe` block'.
- [x] 0.6 `READY` Scaffold `ui/` (TypeScript strict, Vite, Svelte 5, Vitest, Playwright with Chromium and WebKit, ESLint rules forbidding `innerHTML` and `{@html}`) with a committed lockfile; verify `npm ci && npm run lint && npm run typecheck && npm test && npm run build` pass, a placeholder Playwright test passes in both engines, and a fixture using `{@html}` fails lint
  - Result: ui/ scaffold with committed package-lock.json (Vite 8.4.1, Svelte 5.60.2, TypeScript 6.0.3 strict, Vitest 5.1.2, Playwright 1.65.2, ESLint 10.16.0). `npm ci && npm run lint && npm run typecheck && npm test && npm run build` pass on the host; Vitest lints the fixtures and confirms `{@html}` (svelte/no-at-html-tags) and `innerHTML` (no-restricted-properties) fail. The placeholder Playwright test passed in Chromium and WebKit (2/2) in the ubuntu:22.04 container (0.8). On the host WebKit cannot launch until `scripts/setup-ubuntu.sh` runs with sudo (0.2), and the check reports that step as BLOCKED, not passed.
- [x] 0.7 `READY` Implement `xtask` with `doctor`, `check`, `test --level <l1|l2|l3-linux|l4-linux|all-linux>`, `trace`, `fuzz`, `perf` and `release-verify` entry points (L3/L4-linux run under `xvfb-run` with a D-Bus session; a level that cannot run on this machine prints `DEFERRED` and exits with a distinct non-zero code); verify each entry point runs on the host, `cargo xtask check` passes on the empty workspace, and `cargo xtask test --level l4-win` on Linux reports `DEFERRED`, never `PASS`
  - Result: xtask commands: doctor, check, test --level (l1, l2, l3-linux, l4-linux, all-linux; l3-win/l4-win DEFERRED off Windows; l1-mac/l2-mac DEFERRED off macOS), trace, fuzz, perf, release-verify, devenv. Exit codes: 0 PASS, 1 FAIL, 2 usage, 3 DEFERRED, 4 BLOCKED or nothing ran. Unconfigured steps print SKIP and are not counted; 8 unit tests pass. Host runs on commit 2d9521e: l1 PASS (0); l2, l3-linux, l4-linux, all-linux and doctor BLOCKED (4) because system packages are missing; l3-win, l4-win and l1-mac DEFERRED (3); release-verify DEFERRED (3, Windows); bogus command exits 2. `cargo xtask check` passed on the empty workspace in the container (`cargo xtask devenv run cargo xtask check`: fmt, clippy, deny, Rust tests, UI lint, typecheck, Vitest, build, Playwright Chromium + WebKit). On the host it is BLOCKED (4), never PASS, until 0.2 runs with sudo.
- [x] 0.8 `READY` Add `tools/devenv/Dockerfile` (`ubuntu:22.04`) that runs `scripts/setup-ubuntu.sh`, installs the pinned toolchains and runs `cargo xtask check`; verify `docker build --no-cache` completes with the check passing (AC9)
  - Result: `tools/devenv/Dockerfile` (ubuntu:22.04): Node 26.14.0 from the checksum-verified official tarball; `scripts/setup-ubuntu.sh` run twice (the second run reports "no changes (all 32 packages present)"); Playwright Chromium + WebKit; `scripts/install-toolchains.sh` (Rust 1.100.1, nightly-2026-12-01, cargo-deny 0.22.3, cargo-fuzz 0.13.2, tauri-cli 2.13.0, tauri-driver 2.2.0). The `check` stage runs `cargo xtask check`. AC9: on 2026-12-08, `docker build --no-cache --target check` of commit dcdd55c completed with `xtask check: PASS` (10 steps passed; 4 steps SKIP as not configured yet in Group 0). `.dockerignore` excludes old/, models/, envs/, target/, node_modules, ui/dist and .git.
- [x] 0.9 `READY` Write `docs/development/setup.md` (Linux setup, headless testing, status tags, local gate) and `CONTRIBUTING.md` (workspace layout, platform gating, Conventional Commits, branch per group, OpenSpec workflow); verify every command they list runs as written in the 0.8 container or on the host, as each document states
  - Result: docs/development/setup.md (Linux setup, dev container, headless testing, test levels, status tags, traceability, fuzz, perf, local gate) and CONTRIBUTING.md (workspace layout, platform gating, evidence and covers tags, Conventional Commits, branch per group, OpenSpec workflow). Every listed command ran as written where each document says (2026-12-08):
    - Host: `git status --ignored` shows old/ ignored. `scripts/setup-ubuntu.sh --check` lists 50 missing packages and exits 1. Node tarball, checksum and symlink commands work. `scripts/install-toolchains.sh` exits 0. `npm ci` works. `sysctl kernel.unprivileged_userns_clone` = 1 and `unshare -Ur true` prints ok.
    - Host xtask: `test --level l1` 0; l2, l3-linux, l4-linux, all-linux, `check` and `doctor` 4 (BLOCKED: packages need sudo); `l4-win` 3 (DEFERRED); `trace` 0; `trace --strict` 1; `fuzz` (1,000,000 runs) 0; `perf` 0. `cargo test -p vb-protocol --features ts-export export_bindings` regenerates with no diff.
    - `cargo xtask devenv build` PASS (271 s). `cargo xtask devenv run cargo xtask check` PASS at 14c17a5 with the new per-checkout target volume (179 Rust tests, 1 ignored; Vitest; Playwright Chromium + WebKit 2/2; Python 18/18). `cargo xtask devenv run cargo xtask doctor` PASS at 349cf30, after a fix that skips the host-only docker check inside the container.
    - In the container, `scripts/setup-ubuntu.sh` as root reports "no changes (all 32 packages present)" on the second run.
    - `cargo xtask devenv check --no-cache` (AC9) PASS (836 s) on a tree taken just before the docs commit ac35d4a. It is rerun on the final tree in 7.3.

## 1. Linux feasibility investigation (gates L1-L14)

- **Status:** READY in the ubuntu:22.04 dev container (0.1 and 0.3 completed; the 0.2 packages are installed in the container by `scripts/setup-ubuntu.sh`, 0.8). Runs in parallel with Groups 3-4. **Prerequisites:** Git, system packages, Rust and `tauri-cli`.
- **Acceptance criteria:** design D15 Linux feasibility matrix. Each gate is recorded as `PASSED` or `FAILED` with evidence (commands, logs, screenshots, WebKitGTK and tool versions). Informational gates are recorded as measured.
- **Validation:** evidence per gate in `docs/architecture/feasibility-report.md`; the prototype lives in `spikes/linux-webkitgtk-host/`, outside the workspace.
- **Completion:** report reviewed by the owner (AC1-L); task tags updated for passed gates; an update-change started for every component covered by a failed security-, architecture- or spec-affecting gate.

- [ ] 1.1 `READY` Build the throwaway prototype: a Tauri 2 window with a bundled chrome page, plus a raw `webkit2gtk-4.1` content view in a separate context placed in the content rectangle; verify L1 and L2 under Xvfb, recording results with screenshots and logs
- [ ] 1.2 `READY` Add a chrome-context overlay view above the content view; verify L3 (placement, focus, dismissal, IBus Unikey composition, overlay item names read through AT-SPI by a script) and record results
- [ ] 1.3 `READY` Load isolation and storage probe pages in the content context; verify L4 (no application globals or handlers; `ipc:`, `tauri:` and `vietbrowser:` targets unreachable by navigation, iframe, popup and fetch; chrome storage not observable) and record the probe output
- [ ] 1.4 `READY` Verify L5: content web processes are sandboxed (checked from `/proc/<pid>/ns`); inspector environment variables are ignored and no inspector port is listening; forbidden settings are off; TLS errors are enforced. Record how cross-site iframes are isolated
- [ ] 1.5 `READY` Verify and record three gates:
  - L6: camera, microphone, geolocation, notification, clipboard and every other reported permission kind is denied explicitly with no engine UI, and pages receive the standard denied result
  - L7: a new window becomes a related view with a working opener `postMessage` and a gesture flag
  - L8: web-process crash, termination and unresponsiveness, and network-process failure, with recovery time
- [ ] 1.6 `READY` Verify L9 (asynchronous script and before-unload dialogs, external-scheme interception with gesture information, downloads saved without auto-open, fullscreen signals, mixed-content detection) and L10 (certificate fields and SHA-256 fingerprint, TLS-error signal, per-host session allowance, subresource blocking, HSTS detectability); use local HTTP/HTTPS test servers with a throwaway test CA, and record results
- [ ] 1.7 `READY` Verify L11: `tauri-driver` with WebKitWebDriver drives the prototype's chrome page under Xvfb, and a test-only command channel drives the content view; run the smoke suite 20 times in a row and record the pass count and timings
- [ ] 1.8 `READY` Record the informational gates:
  - L12: cold start, new tab, 10-page memory and recovery time against GNOME Web on the host, with the machine specification and raw numbers
  - L13: the Google sign-in outcome with the default user agent, no spoofing
  - L14: no integrated reputation service
- [ ] 1.9 `BLOCKED: 1.1-1.8` Write `docs/architecture/feasibility-report.md`:
  - the full gate matrix: L1-L14 with status and evidence; W1-W12, M1 and C1 as `DEFERRED`
  - the minimum WebKitGTK version implied by the APIs used
  - the Linux adapter decision

  Verify the owner has reviewed it, update the tags of tasks unblocked by passed gates, and start an update-change for any component covered by a failed security-, architecture- or spec-affecting gate before its tasks start

## 2. Shared application foundation (platform-independent)

- **Status:** COMPLETED (2026-12-08). **Prerequisites:** G0. No feasibility gate is needed. Task 0.2 (host packages) still needs sudo; every gate run used the ubuntu:22.04 dev container, where the setup script completes (0.8).
- **Acceptance criteria:** protocol, security policy, storage, omnibox classification, settings, localization catalogs, diagnostics and the trace tool, each with L1/L2 tests and the documentation its task names.
- **Validation:** `cargo xtask check`.
- **Completion:** all tasks checked; covered `platform-independent` scenarios show `verified` and engine-dependent ones `simulated-only` in `docs/quality/traceability.md`.

- [x] 2.1 `BLOCKED: G0` Implement the `vb-protocol` envelope, command, response, event and error types (design D7) with `ts-rs` generation into `ui/src/protocol/`; verify round-trip serde tests, and that the drift check in `cargo xtask check` fails when generated types are stale
  - Result: vb-protocol: JSON envelope v1 (CommandEnvelope, Command with 40+ typed payloads, Response, ErrorBody/ErrorCode, EventEnvelope with 22 events); ts-rs exports to ui/src/protocol/ (large ints as number). The 9 round-trip tests in tests/roundtrip.rs pass. Drift check verified: with `| "CONFLICT"` removed from ui/src/protocol/ErrorCode.ts in a scratch worktree, `cargo xtask check` reported `[FAIL] protocol drift (ts-rs) - ... (ErrorCode.ts differs)` and `xtask check: FAIL` (exit 1). The gate passes in the container at ce07dae.
- [x] 2.2 `BLOCKED: G0` Implement schema validation (unknown type, unsupported version, missing fields, range checks) with no partial application; verify L1 tests for `trust-boundaries/validated-command-protocol#*`
  - Result: Two-stage validation: the envelope (v, id, type) is checked before authorization, the payload after it. Payloads use deny_unknown_fields and range checks (ids > 0, lengths, insets, scale, page sizes). Error messages name the field path, never the value. A fractional v gives VALIDATION; any other integer v gives UNSUPPORTED_VERSION. Commands are applied all or nothing: the router never calls the handler for a rejected command. Tests: tests/validation.rs (10) plus 10 router tests cover validated-command-protocol#malformed-command and #unknown-protocol-version.
- [x] 2.3 `BLOCKED: G0` Implement `CallerContext` derivation and the grant matrix in `vb-security` and the core command router. Verify:
  - L1/L2 tests for `trust-boundaries/trust-zones#*` and `trust-boundaries/internal-pages-are-scoped#internal-page-exceeds-its-grant`
  - no protocol command accepts a raw developer-protocol method (`trust-boundaries/in-process-protocol-access-is-core-only#chrome-requests-raw-protocol-access`)
  - Result: vb-security: Zone, Grantee and CallerContext; the ViewRegistry derives the context from the delivering view and ignores any identity in the payload; grant matrix with own-window and new-tab settings rules. vb-core::router order: context, envelope, authorize type, payload, authorize command, handler; every rejection is logged. Content and unregistered views are refused. Commands have no raw developer-protocol method, and a `cdp.*`-style type is rejected as unknown. 10 router tests and 4 grant tests cover trust-zones#operation-authorized-by-caller-zone, #caller-supplied-identity-is-ignored, internal-pages-are-scoped#internal-page-exceeds-its-grant, and in-process-protocol-access-is-core-only#chrome-requests-raw-protocol-access.
- [x] 2.4 `BLOCKED: G0` Implement the URL/scheme policy (allowed content schemes, internal scheme, external-scheme blocklist); verify L1 table tests including `javascript:`, `data:text/html`, `file:` from web origins, `ipc:`, `tauri:` and `ms-msdt:`
  - Result: vb-security::url_policy::decide(url, initiator, frame): allows http/https/about:blank and safe data: (text/plain, non-SVG images); the internal vietbrowser: scheme only for user navigation; file: only for user navigation; blob: only in subframes. Blocks javascript:, data:text/html (plain and base64, top level), file: from web origins, ipc:, tauri:, ms-msdt:, and the other blocklisted schemes; other schemes go to an external prompt. redact() keeps scheme://host. The L1 table tests in tests/url_policy.rs pass and include every listed case.
- [x] 2.5 `BLOCKED: G0` Add a `cargo-fuzz` target for the command router behind `cargo xtask fuzz`; verify ≥ 1,000,000 iterations on the host with no panic and no state change on invalid input (AC4)
  - Result: crates/vb-core/fuzz: standalone vb-core-fuzz crate with libfuzzer-sys 0.4.13; target command_router has 12 seeds and a dictionary. It asserts that every response is well-formed, that rejected input and views without grants never reach the handler (no state change), and that accepted commands round-trip. AC4: on the host on 2026-12-08, `cargo xtask fuzz` (nightly-2026-12-01, cargo-fuzz 0.13.2) ran `#1000000 DONE cov: 3557 ft: 8832 corp: 1304/100Kb exec/s: 15873` in 63 s with no panic; `xtask fuzz: PASS`.
- [x] 2.6 `BLOCKED: G0` Implement the per-engine forbidden configuration lists (design D5), the build-time scan, and the startup environment scrub. Verify:
  - a configuration with `--remote-debugging-port` fails, naming the switch (`trust-boundaries/forbidden-engine-configuration#forbidden-switch-in-release-configuration`)
  - a WebKitGTK configuration with developer extras on content views fails
  - L1 tests of the scrub logic pass (`trust-boundaries/forbidden-engine-configuration#engine-debugging-enabled-through-the-environment`, simulated; the real effect is verified in 5.1)
  - Result: vb-security::forbidden holds the WebView2 forbidden switches and settings that must be false, the WebKitGTK settings that must be false, and the engine environment variables and prefixes. Both adapters have an engine-config.toml, and the config-scan binary checks them plus the src/ and build.rs of both adapters and vb-app; it runs in `cargo xtask check`. vb_app::startup::scrub_engine_environment removes the variables before threads start and logs each name without its value. 6 tests in tests/forbidden.rs: --remote-debugging-port fails and is named; enable-developer-extras=true on content views fails; the scan finds direct calls; the binary fails on a seeded workspace. 1 test in vb-app/tests/env_scrub.rs covers the scrub (simulated; the effect on the engine is verified in 5.1).
- [x] 2.7 `BLOCKED: G0` Implement the local security event log with payload exclusion; verify `trust-boundaries/security-event-logging#log-contains-no-page-content`
  - Result: SecurityEvent has 6 kinds and no payload field; to_log_line writes names, kinds, hosts and redacted URLs only. DiagnosticsLog implements SecuritySink. tests/diagnostics.rs covers security-event-logging#log-contains-no-page-content: a rejected command whose payload holds unique page text and a URL query is logged, then all log files are scanned and contain neither.
- [x] 2.8 `BLOCKED: G0` Document trust zones, the grant matrix, per-engine isolation mechanisms, and how to add a command in `docs/architecture/trust-boundaries.md`; verify a test reads the documented grant table and matches it against the implemented one
  - Result: docs/architecture/trust-boundaries.md covers zones, caller-context derivation, the grant matrix (every command x 6 grantees), payload rules, per-engine isolation mechanisms, URL policy, forbidden-config enforcement, the security log, and how to add a command. vb-security/tests/grant_doc.rs parses the documented table and checks it against is_granted for every command and grantee; it fails on missing, duplicate or unknown rows.
- [x] 2.9 `BLOCKED: G0` Implement the IO actor thread, migration runner, backup-on-corruption, and the history schema (design D8); verify L1 tests for migrations and `browsing-history/durable-local-storage#corrupted-database`
  - Result: vb-storage: one IO actor thread for history and prefs (D6). Migration runner with embedded SQL (history v1 and prefs v1, user_version); migrations are idempotent, roll back on failure, and refuse a newer schema. History schema follows D8 plus a visits(url_id) index. Connections use WAL, secure_delete, foreign_keys and temp_store=MEMORY. A corrupt or not-a-database file, a failed quick_check, a failed migration or an unknown newer version: the file is moved to a timestamped backup and a fresh database is opened; OpenReport tells the core (HistoryReset/SettingsReset notices). Busy, permission or I/O errors leave the file alone and return an error. L1 tests in tests/storage.rs cover migrations, PRAGMAs, corruption (corrupted-database: byte-for-byte backup, fresh DB usable, healthy reopen) and a damaged page inside a valid file. Passed in the container gate at 40a55ca.
- [x] 2.10 `BLOCKED: G0` Implement `fold()` with NFC/NFD, mark stripping, and `đ` folding; verify L1 table tests with ≥ 50 Vietnamese cases including decomposed input (`localization/unicode-normalization#*`)
  - Result: vb_i18n::fold() (NFD, strip combining marks, map đ/Đ to d, lowercase) and nfc(). The table test has 69 Vietnamese cases, each checked as written, in NFD and in NFC; decomposed_input_matches_precomposed covers localization/unicode-normalization#decomposed-input-matches, as does a decomposed-query storage test.
- [x] 2.11 `BLOCKED: G0` Implement search with literal token quoting and ranking; verify L1 tests for `browsing-history/search-history#*` including operators, and record a 100k-entry benchmark on the host (informational, AC8-L)
  - Result: Search over FTS5 (folded title and URL): each user token is a quoted literal phrase prefix; pieces with no letters or digits are dropped; control characters become spaces; bm25 ranking (title 2.0, URL 1.0, then recency) in search(); query() pages newest-first. L1 tests cover diacritics-ignored, letter-đ-folded, accented-query-matches-unaccented-title and query-syntax-is-not-interpreted (OR, AND, NEAR, quotes, column:, parentheses, ^, -, *). The 100k benchmark runs in `cargo xtask perf` (suite perf, passed). On the host on 2026-12-08: text query medians 1.85-3.95 ms, p95 at most 4.08 ms. Recorded in docs/quality/performance-baseline.md (informational, AC8-L).
- [x] 2.12 `BLOCKED: G0` Implement deletion (entry, site, range) with FTS cleanup and `secure_delete`; verify L1 tests for `browsing-history/delete-history#delete-last-hour` and `browsing-history/delete-history#deleted-text-not-recoverable-from-search-index`, including a scan of the database file for a deleted unique word
  - Result: delete_visits, delete_host (exact host, IDN-normalized, any scheme or port), delete_range and delete_time_range, each in one transaction with FTS cleanup and optimize, then a WAL checkpoint(TRUNCATE); FTS5 secure-delete and PRAGMA secure_delete are on; counts are recalculated from the remaining visits. delete_last_hour_keeps_yesterday covers delete-last-hour. deleted_text_is_gone_from_search_and_database_files covers deleted-text-not-recoverable-from-search-index: it first confirms the unique ASCII word, the accented word, its folded form and the URL slug are in the raw database files, then finds none of them in search or in the raw -wal/-shm/main files after deletion, both while open and after shutdown. The 100k run found 0 of 500 deleted words afterwards. Open risk: only a VACUUM would guarantee no copies remain in upper index levels; to be decided with 3.9/3.10.
- [x] 2.13 `BLOCKED: G0` Implement input classification with a bundled public-suffix list, IP/localhost/port handling, IDN conversion, and the confusable display policy; verify L1 table tests for `omnibox/input-classification#*` and `omnibox/default-scheme-is-https#*`
  - Result: vb-omnibox::classify: script schemes (control characters stripped, case folded) are searches; any scheme followed by // is a URL; a fixed opaque-scheme list (about, blob, data, file, http, https, magnet, mailto, sms, tel, view-source, vietbrowser) is a URL without //, and other opaque text such as std::vector or spotify:x is a search; userinfo without a scheme is a search. Bundled public-suffix list (psl 2.1.274, private section included); decimal IPv4 and bracketed IPv6; http for localhost, *.localhost and private, loopback, link-local and ULA addresses, https otherwise; ports kept. IDN goes to punycode; display_host shows Unicode unless a label mixes scripts outside the UTS #39 Highly Restrictive sets. 13 classify tests and 3 display tests cover all 9 input-classification scenarios and default-scheme-is-https#scheme-less-public-host. Known gap, documented in src/display.rs: whole-script look-alikes (an all-Cyrillic label) are shown in Unicode; the spec covers mixed scripts only.
- [x] 2.14 `BLOCKED: G0` Implement search URL construction from the settings template; verify L1 tests for `omnibox/search-engine-query-construction#*`
  - Result: SearchTemplate::parse validates https, exactly the {searchTerms} placeholder, no placeholder in the authority, no credentials; url_for UTF-8 percent-encodes everything outside unreserved characters, spaces as %20, so a query cannot add parameters or a fragment. Built-in engines google, bing and coccoc. Tests: vietnamese_query_is_utf8_percent_encoded (phở bò gives q=ph%E1%BB%9F%20b%C3%B2, NFD input the same URL) and each_engine_uses_its_own_template cover both search-engine-query-construction scenarios; plus round-trip, injection and template-validation tests.
- [x] 2.15 `BLOCKED: G0` Implement the settings schema (with per-platform availability), defaults, validators, persistence, change events, and unknown-key preservation; verify L1/L2 tests for `browser-settings/typed-settings-with-defaults#*`, `browser-settings/validation-on-write#*`, `browser-settings/persistence-and-change-notification#survives-restart` and `browser-settings/settings-file-resilience#*`
  - Result: vb-core::settings: SCHEMA declares key, section, kind, default, rule, restart flag, less-safe value and availability (Always or ReputationService, by Platform). Validators: choice, bool, home page through url_policy (http/https, or the new tab page; javascript:, data:, file: and internal pages rejected), and search template through SearchTemplate (%s accepted as an alias of {searchTerms}). Cross-setting rules for custom search. A rejected write leaves the stored value unchanged and returns VALIDATION naming the key; messages never echo values. Less safe values need confirmed (CONFLICT otherwise). Writes go through PrefsBackend (vb_storage::PrefsHandle), persist before returning, and return a SettingsChanged event. Unknown keys are preserved; invalid stored values go to settings-invalid-<ms>.json and become defaults with the reset notice; a reset store gives defaults and the notice; reset_section; the first-run language is kept. 15 L2 tests in tests/settings.rs on a real prefs.sqlite cover default-on-first-run, invalid-home-page, invalid-search-template, survives-restart, corrupted-settings and settings-from-newer-version. Container gate passed at 0d3e1f8 (178 Rust tests).
- [x] 2.16 `BLOCKED: G0` Declare the foundation settings, including the built-in search engines and a reputation setting that exists only where the platform provides a service; verify L1 tests for `browser-settings/foundation-settings#built-in-search-engines`, and that the reputation setting is unavailable on a platform without a service
  - Result: Foundation settings: search.defaultEngine (google, bing, coccoc, custom; default google; the product docs name no default), search.customTemplate, startup.behavior (newTab or homePage), general.homePage (default the new tab page), newTab.content (topSites or blank), general.language (default from the first-run OS decision), general.contentLanguages (auto, vi,en or en,vi; the localization spec makes it user-changeable), and privacy.reputationChecking (default on, less safe value false, available only where Platform::has_reputation_service, i.e. Windows). search_engine_setting_offers_google_bing_coc_coc_and_custom covers foundation-settings#built-in-search-engines. reputation_setting_is_unavailable_without_a_reputation_service: on Linux it is available=false, reads false, and cannot be set; with a service (Windows platform value, logic only) it is on by default and turning it off needs confirmation. The Windows SmartScreen scenarios stay windows-only and deferred.
- [x] 2.17 `BLOCKED: G0` Set up Fluent catalogs for vi and en, shared by Rust and the UI, with parity and raw-literal checks in `cargo xtask check`; verify the check fails on a seeded missing key and on a seeded raw literal (`localization/supported-ui-languages#catalog-completeness`)
  - Result: locales/{vi,en}/{browser,pages,errors}.ftl: 180 messages, 43 attributes, 1 term, identical in both languages. The Rust vb-i18n Catalog embeds the catalogs at build time; the UI loads the same files through @fluent/bundle 0.19.1. The i18n-check binary (step "localization parity (i18n-check)" in `cargo xtask check`) checks syntax, file, message and attribute parity, variables, duplicates, references and allowed functions. The vb/no-raw-literals ESLint rule (UI lint step) rejects raw user-visible text. Seeded in a scratch worktree on 2026-12-08: removing `tab-strip` from locales/en made `localization parity` FAIL naming the message and its attribute; adding <p>Trình duyệt mới</p> to App.svelte made UI lint FAIL (vb/no-raw-literals); `xtask check: FAIL`. Unmodified, the container gate passes.
- [x] 2.18 `BLOCKED: G0` Implement locale-aware date, time and number formatting, and the first-run language decision from an operating-system language list; verify L1 tests for the formatting part of `localization/locale-aware-formatting#vietnamese-date` and for the language-selection decision table
  - Result: UI: formatDateLong/Short, formatTime, formatNumber and dayHeading (Today/Yesterday by calendar day in a time zone) through Intl with vi-VN/en-US. Rust: initial_language(languages) picks vi if Vietnamese comes before English or any other supported language, else en; linux_preferred_languages reads LANGUAGE, LC_ALL, LC_MESSAGES, LANG (ignoring C/POSIX). L1 tests cover the formatting part of locale-aware-formatting#vietnamese-date ("Thứ Năm, 15 tháng 1, 2026", 15/01/2026, 14:05, Asia/Ho_Chi_Minh) and the decision table, including vietnamese-operating-system-language and unsupported-os-language. Trace reports these engine-dependent scenarios as simulated-only until the app-level tests in Group 5.
- [x] 2.19 `BLOCKED: G0` Implement the timing-marker API and the redacting, rotating diagnostics log; verify L1 tests for `browser-shell/diagnostics-without-personal-data#url-redaction`, rotation at 5 x 5 MB, and that markers have no network sink (`browser-shell/performance-instrumentation#markers-disabled-from-network`)
  - Result: vb-core::diagnostics: DiagnosticsLog rotates diagnostics-0..4.log at 5 MiB, 5 files. Fields are typed (Static, Int, Float, Url(RedactedUrl)), so personal data cannot be logged. Markers: a monotonic clock from process start, with window_shown, omnibox_ready, tab_created and others written only to the local log. 7 tests: url-redaction (no path, query, credentials or fragment); rotation at 5 x 5 MB with limits shrunk; markers-disabled-from-network (a static check that vb-core has no network dependency or socket code).
- [x] 2.20 `BLOCKED: G0` Implement `tools/trace` per design D12: scenario scopes in `docs/quality/validation-scope.md`, per-platform statuses, `docs/quality/traceability.md`, report mode inside `cargo xtask check`, and `cargo xtask trace --strict`. Verify that:
  - strict mode fails when a scenario has neither a test nor a manual procedure
  - an engine-dependent scenario covered only at L2 is reported as `simulated-only` (`engine-host/engine-abstraction-for-testing#simulated-evidence-is-labelled`)
  - Windows-only scenarios and Windows acceptance are reported as `deferred` (`engine-host/platform-engine-adapters#deferred-platform-not-reported-as-passed`)
  - Result: tools/trace/trace.py reads scenarios from the delta specs (178; cross-checked against `openspec show --json --deltas-only` when the CLI exists), scopes from docs/quality/validation-scope.md (71 platform-independent, 97 engine-dependent, 10 windows-only), covers tags in Rust, TS and Python, procedures in docs/quality/manual-tests.md, and per-test results that xtask records in .vb-results/ (counted only for the current source fingerprint). It writes docs/quality/traceability.md; report mode runs in `cargo xtask check`. Verified: `cargo xtask trace --strict` exits 1 with 126 untraced scenarios (unit test: an untraced or failing scenario fails strict); navigation/navigate-to-url#navigate-to-https-url, covered only at L1, is reported simulated-only on Linux and deferred on Windows (unit test simulated-evidence-is-labelled); windows-only scenarios are n/a on Linux and deferred on Windows, all 178 are deferred on Windows, and the report states "Windows acceptance (M1-W): deferred" (unit test deferred-platform-not-reported-as-passed). 18 Python tests and 4 xtask parser tests pass. Strict mode checks windows-only scenarios only with --include-windows, because AC2 is completed with the Windows work.

## 3. Browser core and platform abstraction (platform-independent)

- **Status:** READY (2.1-2.3 completed; 2.9-2.12 completed). **Prerequisites:** protocol, validation and router from Group 2; storage tasks (2.9-2.12) before 3.9-3.10. No feasibility gate is needed.
- **Acceptance criteria:** engine interface, simulated engine, conformance suite, and every core reducer and policy with L2 tests on the simulator.
- **Validation:** `cargo xtask check`.
- **Completion:** all tasks checked; the conformance suite is green on the simulator, with `real-only` cases reported as skipped, never passed.

- [ ] 3.1 `READY` Define the `vb-engine` interface and `EngineEvent` types (design D4); verify the crate builds on Linux with no platform dependencies
- [ ] 3.2 `READY` Implement `vb-engine-sim` with scripted pages, navigation outcomes, failures, and permission, new-window and dialog requests; verify its own L1 tests, and that an L2 tab-management suite runs with no real engine (`engine-host/engine-abstraction-for-testing#tab-behavior-tested-without-the-real-engine`)
- [ ] 3.3 `READY` Implement the engine conformance suite, parameterized by adapter, with `real-only` cases; verify it passes on the simulator and reports `real-only` cases as skipped
- [ ] 3.4 `READY` Implement event normalization and late-event dropping in the core; verify L2 tests for `engine-host/engine-events-are-normalized#*` and `engine-host/web-view-per-tab#view-released-on-close` (simulated)
- [ ] 3.5 `READY` Implement the window and tab model and reducers: create, activate with the omnibox draft, move, close with the activation rule, last tab closes the window, missing-title fallback. Verify L2 tests for:
  - `tab-management/create-tab#*`, `tab-management/activate-tab#*`, `tab-management/reorder-tabs#*`
  - `tab-management/close-tab#close-active-middle-tab`, `tab-management/close-tab#close-rightmost-active-tab`
  - `tab-management/tab-identity-and-state#*`, `browser-shell/browser-windows#*`
- [ ] 3.6 `READY` Implement the reopen-closed ring buffer (25 entries; internal pages reopen in the privileged environment) and the new-window policy (gesture check, adjacent placement, opener link, blocked-popup state); verify L2 tests for `tab-management/reopen-closed-tab#*` and `tab-management/new-window-requests-from-pages#*` (simulated)
- [ ] 3.7 `READY` Implement the navigation commands (open, back, forward, reload, hard reload, stop, home), button state, and load-state reporting including same-document navigations; verify L2 tests for `navigation/navigate-to-url#*`, `navigation/history-navigation-controls#*` and `navigation/load-state-reporting#*`
- [ ] 3.8 `READY` Implement core policies for error-page selection, external-protocol prompts (gesture, blocklist), tab-scoped script dialog queues, and before-unload handling; verify L2 tests for `navigation/navigation-error-pages#*`, `navigation/external-protocol-handling#*`, `navigation/browser-owned-script-dialogs#*` and `tab-management/close-tab#page-blocks-unload` (simulated)
- [ ] 3.9 `READY` Implement visit recording with exclusions, transition types, title updates, and batched flushing; verify L2 tests for `browsing-history/record-visits#*`, and the shutdown flush for `browser-shell/graceful-shutdown#exit-with-pending-writes` (simulated)
- [ ] 3.10 `READY` Implement history suggestions, frecency ranking, inline autocomplete, suggestion removal, and stale-query discarding; verify L2 tests for `omnibox/history-suggestions#*` and `browsing-history/delete-history#deleted-entry-not-suggested`, and record a 100k-entry suggestion benchmark (informational)
- [ ] 3.11 `READY` Implement security-state derivation from committed documents, the certificate-error bypass policy (session, per host, HSTS rule), and HTTPS-first decisions (exemptions, fallback warning, session exemption); verify L1/L2 tests for `connection-security/security-state-indicator#*`, `connection-security/certificate-error-interstitial#*` and `connection-security/https-first-upgrade#*` (simulated)
- [ ] 3.12 `READY` Implement the deny-by-default permission policy, origin-scoped records, and the blocked-indicator lifecycle; verify L2 tests for every `site-permissions` scenario (simulated)
- [ ] 3.13 `READY` Implement reputation availability: the setting is offered only where a provider exists, and an "unavailable" state is shown otherwise; verify L2 tests for `safe-browsing/platforms-without-a-reputation-service#*` (simulated)
- [ ] 3.14 `READY` Implement recovery orchestration: renderer failure page, reload, and environment recreation with the three-failures-in-five-minutes limit; verify L2 tests for `engine-host/renderer-failure-recovery#*` and `engine-host/browser-process-failure-recovery#*` (simulated)
- [ ] 3.15 `READY` Implement settings change propagation to all windows, the language-switch event, and the `Accept-Language` value; verify L2 tests for `browser-settings/persistence-and-change-notification#language-change-applies-live` and `localization/content-language-preference#*` (simulated)

## 4. Browser UI and internal pages (platform-independent frontend)

- **Status:** COMPLETED (2026-12-08; mock-protocol evidence, completed on the real engine by Group 5). **Prerequisites:** generated protocol types and the localization catalogs. No feasibility gate is needed.
- **Acceptance criteria:** chrome, overlays, dialogs, interstitials and internal pages built against the mock protocol server, tested in Chromium and WebKit with Vitest and Playwright, with zero critical/serious axe violations.
- **Validation:** `cargo xtask check` (runs the UI suites and axe).
- **Completion:** all tasks checked; this evidence is `simulated` and is completed by Group 5 on the real engine.

- [x] 4.1 `READY` Implement the mock protocol server and the UI protocol client (snapshot request on a sequence gap, stale `queryId` dropping); verify Vitest tests and a Playwright smoke test in both engines
  - Result: ui/src/lib/protocol/client.ts (ProtocolClient over a Transport interface; per-window seq gap -> window.snapshot; superseded queryIds dropped), mock server ui/src/lib/mock/ (only in `--mode mock`; the production dist contains no mock code). Vitest client tests; ui/e2e/protocol.spec.ts (snapshot start, gap recovery, stale suggestions dropped, internal-page resync) in both engines. Container gate `cargo xtask devenv run cargo xtask check` PASS at a566afb (merge of group-4-ui): Vitest 64/64, Playwright 176/176 (88 Chromium + 88 WebKit). Mock-protocol evidence (simulated), completed by Group 5 on the real engine.
- [x] 4.2 `READY` Implement the chrome layout (tab strip, navigation controls, omnibox, security indicator, menu), which reports content insets; verify Playwright tests that insets update on resize, and that page titles containing markup render as text (UI part of `trust-boundaries/browser-chrome-isolation#web-page-text-cannot-inject-into-chrome`)
  - Result: ui/src/chrome/App.svelte + state.svelte.ts: tab strip, navigation controls, omnibox, security indicator, menu; `layout.setContentInsets` (insets + scale) sent on change (ResizeObserver, resize, DPR, fullscreen). ui/e2e/layout.spec.ts: insets follow resize (browser-chrome-layout#window-resize), overlays above content, markup in a page title renders as text (browser-chrome-isolation#web-page-text-cannot-inject-into-chrome, UI part), built document enforces the strict CSP (no unsafe-inline/unsafe-eval). Container gate `cargo xtask devenv run cargo xtask check` PASS at a566afb (merge of group-4-ui): Vitest 64/64, Playwright 176/176 (88 Chromium + 88 WebKit). Mock-protocol evidence (simulated), completed by Group 5 on the real engine.
- [x] 4.3 `READY` Implement the tab strip with drag and keyboard reorder and accessible tab semantics; verify Playwright tests for reorder and for `accessibility/keyboard-operability#tab-strip-by-keyboard` (mock)
  - Result: TabStrip.svelte (ARIA tablist/tab, drag and keyboard reorder, announcements). ui/e2e/tabs.spec.ts: drag reorder (reorder-tabs#drag-reorder), keyboard operation (keyboard-operability#tab-strip-by-keyboard), new tab, failed creation notice, omnibox draft kept on switch. Container gate `cargo xtask devenv run cargo xtask check` PASS at a566afb (merge of group-4-ui): Vitest 64/64, Playwright 176/176 (88 Chromium + 88 WebKit). Mock-protocol evidence (simulated), completed by Group 5 on the real engine.
- [x] 4.4 `READY` Implement the omnibox component: domain emphasis, committed URL only, suggestion list, keyboard interaction, and IME-safe submission. Verify Playwright tests in both engines for:
  - `omnibox/omnibox-display#*` and `omnibox/keyboard-interaction#*`
  - composition events (`localization/vietnamese-input-in-browser-ui#composition-not-submitted-early`, mock)
  - Result: Omnibox.svelte (registrable domain emphasized, committed URL only, suggestion listbox, keyboard handling, no submit during composition), ui/src/lib/url-display.ts, text/fold.ts with Vitest. ui/e2e/omnibox.spec.ts (10 tests): omnibox-display#display-emphasis, #pending-navigation-does-not-spoof, keyboard-interaction#escape-restores, #remove-suggestion, history-suggestions#inline-autocomplete, #backspace-cancels-autocomplete, vietnamese-input-in-browser-ui#composition-not-submitted-early (synthetic composition events). Telex with a real IME is left to 5.26. Container gate `cargo xtask devenv run cargo xtask check` PASS at a566afb (merge of group-4-ui): Vitest 64/64, Playwright 176/176 (88 Chromium + 88 WebKit). Mock-protocol evidence (simulated), completed by Group 5 on the real engine.
- [x] 4.5 `READY` Implement the overlay surfaces: suggestions, menu, security popover with certificate details or "details unavailable", permission indicator, blocked-popup indicator, fullscreen notice. Verify Playwright tests for the UI parts of:
  - `connection-security/certificate-details#*`
  - `site-permissions/denied-permission-indicator#*`
  - `safe-browsing/platforms-without-a-reputation-service#no-check-is-implied`
  - Result: Suggestions overlay, menu, security popover (certificate details or 'details unavailable'), permission indicator, blocked-popup indicator, fullscreen notice. ui/e2e/overlays.spec.ts (10 tests): certificate-details#view-certificate and #details-unavailable, denied-permission-indicator#indicator-after-denial and #indicator-cleared-on-navigation, platforms-without-a-reputation-service#no-check-is-implied (vi and en), fullscreen-exit-affordance#page-enters-fullscreen. In the mock these render in the chrome DOM; on Linux (D2) they become overlay views in 5.8. Container gate `cargo xtask devenv run cargo xtask check` PASS at a566afb (merge of group-4-ui): Vitest 64/64, Playwright 176/176 (88 Chromium + 88 WebKit). Mock-protocol evidence (simulated), completed by Group 5 on the real engine.
- [x] 4.6 `READY` Implement browser-owned dialogs, the certificate interstitial, the HTTPS-first warning, the external-protocol prompt, and localized error and renderer-failure pages; verify Playwright tests that each names the origin or host and offers the specified actions, and that Vietnamese text renders for `localization/supported-ui-languages#error-page-language` (mock)
  - Result: ContentSurfaces: script and before-unload dialogs, certificate interstitial, HTTPS-first warning, external-protocol prompt, localized error and renderer-failure pages; each names the origin or host. ui/e2e/content-surfaces.spec.ts (14 tests): browser-owned-script-dialogs#dialog-shows-origin and #alert-in-background-tab, close-tab#page-blocks-unload, certificate-error-interstitial#hsts-host, external-protocol-handling#mailto-link-clicked, navigation-error-pages#unknown-host + supported-ui-languages#error-page-language (Vietnamese), #offline, #error-page-cannot-be-spoofed-as-success. Container gate `cargo xtask devenv run cargo xtask check` PASS at a566afb (merge of group-4-ui): Vitest 64/64, Playwright 176/176 (88 Chromium + 88 WebKit). Mock-protocol evidence (simulated), completed by Group 5 on the real engine.
- [x] 4.7 `READY` Implement the history internal page (grouped by day, search, delete, clear-browsing-data option) and the new-tab page; verify Playwright tests for `browsing-history/history-page#grouped-listing` and Vietnamese date formatting (mock)
  - Result: ui/src/pages/history (grouped by day, diacritic-insensitive search, delete, clear-browsing-data dialog with range and kinds) and ui/src/pages/newtab (IME-safe search, top sites with remove); separate Vite entry points (docs/architecture/chrome-ui.md). Vitest group.test.ts; ui/e2e/history-newtab.spec.ts (12 tests): history-page#grouped-listing, locale-aware-formatting#vietnamese-date. Container gate `cargo xtask devenv run cargo xtask check` PASS at a566afb (merge of group-4-ui): Vitest 64/64, Playwright 176/176 (88 Chromium + 88 WebKit). Mock-protocol evidence (simulated), completed by Group 5 on the real engine.
- [x] 4.8 `READY` Implement the settings internal page: bilingual search, per-section reset, confirmation for less-safe changes, and a "protection unavailable" notice. Verify Playwright tests for:
  - `browser-settings/settings-page#*` and `browser-settings/security-sensitive-settings-require-confirmation#*`
  - `safe-browsing/platforms-without-a-reputation-service#protection-unavailable-notice` (mock)
  - Result: ui/src/pages/settings (mirrors the settings.rs schema; bilingual diacritic-insensitive search; per-section reset; CONFLICT reply then resend with confirmed=true for less-safe changes; protection-unavailable notice). Vitest labels.test.ts; ui/e2e/settings.spec.ts (10 tests): settings-page#find-setting-by-vietnamese-name and #reset-section, foundation-settings#built-in-search-engines, platforms-without-a-reputation-service#protection-unavailable-notice; the windows-only disable-smartscreen and privacy-disclosure flows are exercised with a mock Windows platform and stay deferred for Windows. Container gate `cargo xtask devenv run cargo xtask check` PASS at a566afb (merge of group-4-ui): Vitest 64/64, Playwright 176/176 (88 Chromium + 88 WebKit). Mock-protocol evidence (simulated), completed by Group 5 on the real engine.
- [x] 4.9 `READY` Implement F6 focus regions, visible focus, forced-colors and 200% text styles, and accessible names for every control, and add axe-core to `cargo xtask check`. Verify:
  - zero critical/serious violations in both engines
  - a seeded unlabeled control fails the check (`accessibility/automated-accessibility-checks#missing-label-fails-build`)
  - forced-colors and 200% emulation screenshots show no clipped control
  - Result: F6 regions (toolbar, tab strip, content), visible focus (>= 2px outline), forced-colors styles, rem sizing, catalog-backed accessible names, shortcuts.ts (Vitest). @axe-core/playwright 4.14.1 (wcag2a/aa, 21a/aa, 22aa) runs in the Playwright suite of `cargo xtask check`: 0 critical/serious violations in Chromium and WebKit across 6 scans (chrome, chrome with overlays open, browser-owned surfaces, settings with and without a reputation service, history with its dialog, new tab). The seeded `?fixture=unlabeled-control` (mock build only) makes the same helper return one critical button-name finding naming the control (automated-accessibility-checks#missing-label-fails-build). Forced-colors + 200% text: 4 tests per engine assert no clipped or collapsed control and attach full-page screenshots. Container gate `cargo xtask devenv run cargo xtask check` PASS at a566afb (merge of group-4-ui): Vitest 64/64, Playwright 176/176 (88 Chromium + 88 WebKit). Mock-protocol evidence (simulated), completed by Group 5 on the real engine.

## 5. Linux browser integration (real engine)

- **Status:** BLOCKED: Groups 3 and 4, plus the gates listed on each task. **Prerequisites:** Groups 3-4; L-gates from Group 1.
- **Acceptance criteria:** every engine-dependent scenario verified on Linux at L3-linux, L4-linux or M-linux, or recorded as a Linux limitation (design D18). The conformance suite passes on `vb-engine-webkitgtk`. A Linux build passes release verification (AC5-L).
- **Validation:** `cargo xtask test --all-linux`; M-linux procedures in `docs/quality/manual-tests.md`.
- **Completion:** all tasks checked; AC3-L, AC5-L and AC6 (automated, in the app) met.

- [ ] 5.1 `BLOCKED: 3.1, L4, L5` Implement the runtime minimum-version check; chrome and content contexts with XDG data directories (design D8); hardening; and forbidden-setting enforcement. Verify L3-linux tests for:
  - `engine-host/runtime-availability-check#runtime-present` and `engine-host/runtime-availability-check#runtime-below-minimum-version` (stubbed version)
  - `engine-host/engine-environments#*`
  - `trust-boundaries/separate-engine-environments#storage-is-not-shared`
  - `trust-boundaries/forbidden-engine-configuration#engine-debugging-enabled-through-the-environment`
- [ ] 5.2 `BLOCKED: 3.1, L2, L4` Implement per-tab view creation, visibility, bounds, and release; verify L3-linux tests for `engine-host/web-view-per-tab#*`
- [ ] 5.3 `BLOCKED: 5.2, L7, L9, L10` Map WebKitGTK signals to `EngineEvent`: navigation, title, favicon, history, new window, permissions, dialogs, external schemes, fullscreen, downloads, TLS. Verify:
  - L3-linux tests per event against local test pages
  - the conformance suite passes on the adapter (`engine-host/platform-engine-adapters#conformance-on-each-real-adapter`, Linux)
- [ ] 5.4 `BLOCKED: 5.2, L8` Implement web-process and network-process failure handling with the retry limit; verify L3-linux tests for `engine-host/renderer-failure-recovery#*` and `engine-host/browser-process-failure-recovery#*`, recording recovery time
- [ ] 5.5 `BLOCKED: 5.2, L4` Turn the probes from 1.3 into an L3-linux suite proving the content context exposes no bridge: `trust-boundaries/web-content-has-no-native-bridge#*` and `trust-boundaries/internal-pages-are-scoped#web-content-navigates-to-internal-scheme`
- [ ] 5.6 `BLOCKED: 5.1, L1, L11` Implement the Tauri app bootstrap on Linux, the chrome webview with strict CSP, the navigation lock, and the `e2e` harness; verify L4-linux tests for `trust-boundaries/browser-chrome-isolation#*`
- [ ] 5.7 `BLOCKED: 5.6, L2` Implement the content container and `layout.setContentInsets` with scale updates; verify L4-linux tests for `browser-shell/browser-chrome-layout#content-cannot-cover-chrome` and `browser-shell/browser-chrome-layout#window-resize` at scales 1 and 2
- [ ] 5.8 `BLOCKED: 5.7, L3` Implement overlay views with the `overlay` grant over the per-view channel; verify an L4-linux test for `browser-shell/browser-chrome-layout#overlay-ui-above-content`, and that an overlay cannot call commands outside its grant
- [ ] 5.9 `BLOCKED: 5.6` Implement single-instance forwarding and launch-argument filtering; verify L4-linux tests for `browser-shell/single-application-instance#*`
- [ ] 5.10 `BLOCKED: 5.6` Implement multiple windows and last-tab-closes-window in the app; verify L4-linux tests for `browser-shell/browser-windows#*`
- [ ] 5.11 `BLOCKED: 5.7, L2` Implement the shortcut table for chrome and content focus; verify L4-linux tests for `browser-shell/keyboard-shortcuts#*`
- [ ] 5.12 `BLOCKED: 5.7, L9` Implement the fullscreen notice and Escape exit; verify L4-linux tests for `browser-shell/fullscreen-exit-affordance#*`
- [ ] 5.13 `BLOCKED: 5.6` Implement graceful shutdown (flush, release, engine-process termination check); verify L4-linux tests for `browser-shell/graceful-shutdown#*`
- [ ] 5.14 `BLOCKED: 5.6` Wire timing markers into the app; verify an L4-linux test for `browser-shell/performance-instrumentation#start-up-markers-recorded`
- [ ] 5.15 `BLOCKED: 5.3, 5.6` Wire tabs and new-window handling end to end: opener preserved, blocked-popup indicator, tab states, missing-title fallback. Verify L4-linux tests for:
  - `tab-management/new-window-requests-from-pages#*`
  - `tab-management/tab-identity-and-state#*`
  - `tab-management/create-tab#new-tab-creation-fails` (fault injection)
- [ ] 5.16 `BLOCKED: 5.15, L9` Wire before-unload confirmation and reopen-closed; verify L4-linux tests for `tab-management/close-tab#page-blocks-unload` and `tab-management/reopen-closed-tab#*`
- [ ] 5.17 `BLOCKED: 5.3, 5.6` Wire navigation, error pages (internal scheme, chrome context) for DNS, refused, timeout and offline, and the omnibox route to internal pages. Verify L3/L4-linux tests for:
  - `navigation/navigate-to-url#*`, `navigation/history-navigation-controls#*`, `navigation/load-state-reporting#*`
  - `navigation/navigation-error-pages#*`, using a local test server and a network namespace without connectivity
  - `trust-boundaries/internal-pages-are-scoped#user-opens-an-internal-page`
- [ ] 5.18 `BLOCKED: 5.17, L9` Wire external-protocol confirmation, browser-owned script dialogs, and default downloads; verify L4-linux tests for `navigation/external-protocol-handling#*`, `navigation/browser-owned-script-dialogs#*` and `navigation/downloads-before-download-management#file-download`
- [ ] 5.19 `BLOCKED: 5.17` Wire visit recording, the history page, and engine-data clearing. Verify L4-linux tests for:
  - `browsing-history/record-visits#*` and `browsing-history/history-page#grouped-listing`
  - `browsing-history/engine-browsing-data-cleared-with-history#clear-cookies-with-history`
  - the kill test for `browsing-history/durable-local-storage#crash-durability`
- [ ] 5.20 `BLOCKED: 5.8, 5.17` Wire the omnibox end to end. Verify:
  - L4-linux tests for `omnibox/omnibox-display#*`, `omnibox/keyboard-interaction#*` and `omnibox/history-suggestions#inline-autocomplete`
  - a traffic capture shows no request containing the typed text (`omnibox/history-suggestions#suggestions-stay-local`)
- [ ] 5.21 `BLOCKED: 5.6` Wire the settings page and live language switching; verify L4-linux tests for `browser-settings/settings-page#*` and `browser-settings/persistence-and-change-notification#language-change-applies-live`
- [ ] 5.22 `BLOCKED: 5.3, 5.8, L10` Wire connection security on the real engine: indicator, certificate popover, interstitial with session bypass, HTTPS-first, mixed-content downgrade. Verify L3/L4-linux tests for every `connection-security` scenario against local HTTPS test servers, applying the HSTS outcome recorded by L10
- [ ] 5.23 `BLOCKED: 5.3, L6` Wire permission denial and indicators on the real engine; verify L3/L4-linux tests for every `site-permissions` scenario
- [ ] 5.24 `BLOCKED: 5.21, L14` Show the Linux "protection unavailable" state in settings and the security indicator; verify L4-linux tests for `safe-browsing/platforms-without-a-reputation-service#*`
- [ ] 5.25 `BLOCKED: 5.6` Wire the first-run language from the Linux locale, and the engine's preferred languages; verify L4-linux tests for `localization/initial-language-selection#*` (locale variables), and a captured request header for `localization/content-language-preference#vietnamese-preference`
- [ ] 5.26 `BLOCKED: 5.20, L3` Verify Vietnamese input in the real app:
  - an L4-linux composition test where feasible
  - the IBus Unikey Telex procedure, written into `docs/quality/manual-tests.md` and passed (`localization/vietnamese-input-in-browser-ui#*`, M-linux)
- [ ] 5.27 `BLOCKED: 5.8, 5.11` Verify accessibility in the real app: axe in the Linux chrome and internal pages, F6 cycling into content and back, and AT-SPI exposure of names, roles and states (scripted where possible, Orca procedure otherwise). Verify:
  - L4-linux tests for `accessibility/keyboard-operability#*`
  - M-linux results for `accessibility/assistive-technology-exposure#*`, recorded as supplementary Linux evidence
- [ ] 5.28 `BLOCKED: 5.15` Add the 50-tab responsiveness benchmark; verify `tab-management/responsiveness-with-many-tabs#fifty-tabs-open` runs on Linux, and record tab-switch latency (informational baseline; the budget is binding on Windows)
- [ ] 5.29 `BLOCKED: 5.1-5.28` Run `cargo xtask release-verify` on a Linux build: forbidden-configuration scan for both adapters, inspector and debugging endpoint probe with tabs open, `e2e` feature absent. Verify `trust-boundaries/forbidden-engine-configuration#remote-debugging-port-probe` passes on Linux (AC5-L)

## 6. Windows and macOS platform integration

- **Status:** DEFERRED: needs a Windows 10 and 11 x64 machine or VM (and Windows 11 ARM64 for W12); macOS for 6.13. **Prerequisites:** Groups 3-5 for shared code. Windows tasks also need the W-gates they list.
- **Acceptance criteria:** design D15 Windows gates recorded with a go decision (AC1-W); the WebView2 adapter passes the shared conformance suite; Windows-only scenarios verified at L3-win, L4-win or M-win; macOS portability recorded (M1).
- **Validation:** `cargo xtask test --level l3-win|l4-win` on Windows; M-win procedures; `cargo xtask check` on macOS.
- **Completion:** all tasks checked; AC1-W, AC3-W (with 7.7), AC6 Windows manual, AC3-M.

- [ ] 6.1 `DEFERRED: Windows` Build the throwaway prototype `spikes/webview2-host/`: a Tauri window, a content-host child window, and two raw WebView2 controllers in a separate environment. With screenshots, verify:
  - W1 on Windows 10 and 11: resize, DPI 100/150/200%, focus, `AcceleratorKeyPressed`
  - W2: overlay popup placement, focus, Vietnamese IME, dismissal, Narrator
- [ ] 6.2 `DEFERRED: Windows` Verify and record:
  - W3: IPC probe
  - W4: certificate details via CDP, `ServerCertificateErrorDetected`, HSTS
  - W5: SmartScreen with Microsoft's test URLs
  - W6: Google sign-in with the default user agent, no spoofing
  - W7: every permission kind denied, engine prompt suppressed
  - W8: new window with opener `postMessage`
  - W9: renderer crash, unresponsive renderer, browser-process exit recovery
  - W11: dialogs, before-unload, external schemes
- [ ] 6.3 `DEFERRED: Windows` Measure W10 (cold start, new tab and 10-page memory for Edge and the prototype on the reference machine, with machine specification and raw numbers) and W12 (the app runs on Windows 11 ARM64). Add the Windows section of `docs/architecture/feasibility-report.md` with the minimum WebView2 runtime version and the go/no-go decision. Verify it is reviewed, and start an update-change for any failed security-, architecture- or spec-affecting gate before 6.4 onward
- [ ] 6.4 `DEFERRED: Windows; BLOCKED: W3, W7` Implement:
  - runtime detection with the minimum version, and native dialogs for a missing or old runtime
  - environment creation with data directories and minimal content options (extensions off, password autosave off, general autofill off, allowlisted arguments)

  Verify L3-win tests for `engine-host/runtime-availability-check#*` (stubbed version query) and `engine-host/engine-environments#*`
- [ ] 6.5 `DEFERRED: Windows; BLOCKED: W1` Implement per-tab controller creation, visibility, bounds and release, and the content-host child window with DPI-aware layout; verify L3-win tests for `engine-host/web-view-per-tab#*` and L4-win tests for `browser-shell/browser-chrome-layout#*` at 100/150/200% DPI
- [ ] 6.6 `DEFERRED: Windows; BLOCKED: W2` Implement overlay popup windows with the `overlay` grant; verify an L4-win test for `browser-shell/browser-chrome-layout#overlay-ui-above-content`
- [ ] 6.7 `DEFERRED: Windows; BLOCKED: W4, W8, W11` Map WebView2 events to `EngineEvent` and implement the CDP allowlist (design D9). Verify:
  - L3-win tests per event
  - an L3-win test that a non-allowlisted CDP method is rejected and allowlisted calls are awaited in order
  - the conformance suite on WebView2 (`engine-host/platform-engine-adapters#conformance-on-each-real-adapter`, Windows)
- [ ] 6.8 `DEFERRED: Windows; BLOCKED: W9` Implement renderer and environment failure recovery; verify L3-win tests for `engine-host/renderer-failure-recovery#*` and `engine-host/browser-process-failure-recovery#*`, recording recovery time
- [ ] 6.9 `DEFERRED: Windows; BLOCKED: W3` Verify the content environment exposes no bridge with an L3-win probe test: `trust-boundaries/web-content-has-no-native-bridge#*` and `trust-boundaries/separate-engine-environments#storage-is-not-shared`
- [ ] 6.10 `DEFERRED: Windows; BLOCKED: W5` Wire SmartScreen: setting, OS-override detection, disclosure, disabling confirmation. Verify L3-win tests with Microsoft's SmartScreen test URLs for:
  - `safe-browsing/reputation-checking-enabled-by-default#*`, `safe-browsing/warning-page#*`
  - `safe-browsing/reputation-setting-change-applies-to-all-tabs#*`, `safe-browsing/privacy-disclosure#*`
  - `browser-settings/security-sensitive-settings-require-confirmation#*`

  List any scenario that cannot be automated in `docs/quality/manual-tests.md`
- [ ] 6.11 `DEFERRED: Windows` Run the Group 5 L4 suites as L4-win on Windows x64 (shell, tabs, navigation, history, omnibox, settings, connection security, permissions, localization with the Windows display language) and fix Windows-specific gaps; verify all pass on Windows x64
- [ ] 6.12 `DEFERRED: Windows` Write and run the M-win procedures in `docs/quality/manual-tests.md`, and verify each passes with results recorded:
  - Narrator: `accessibility/assistive-technology-exposure#*`
  - Windows contrast themes and 200% text size: `accessibility/visual-accessibility#*`
  - Windows Telex: `localization/vietnamese-input-in-browser-ui#telex-in-omnibox`
- [ ] 6.13 `DEFERRED: macOS` Verify gate M1: platform-independent crates build and pass L1/L2 on macOS with `cargo xtask check`; record the result in the feasibility report (AC3-M)

## 7. Cross-platform validation and release readiness

- **Status:** 7.1-7.3 BLOCKED: Group 5; 7.4-7.8 DEFERRED. **Prerequisites:** Group 5 for Linux acceptance; Group 6 for Windows acceptance.
- **Acceptance criteria:** design D16. This group holds integration checks only; each earlier group lands its own tests and documentation.
- **Validation:** full suites, `cargo xtask trace --strict`, perf job, release verification, security review.
- **Completion:** M1-L after 7.1-7.3; M1-W after 7.4-7.8.

- [ ] 7.1 `BLOCKED: Group 5` Run the full Linux suite on the host: `cargo xtask check`, `cargo xtask test --all-linux`, `cargo xtask fuzz` and `cargo xtask release-verify`, plus the container check. Verify all are green and `cargo xtask trace --strict` reports 100% coverage with Linux statuses. Covers AC2 (Linux), AC3-L, AC4, AC5-L, AC6 (automated), AC7 and AC9
- [ ] 7.2 `BLOCKED: Group 5` Run `cargo xtask perf` (20 runs) on the host and write the Linux section of `docs/quality/performance-baseline.md`, marked informational: L12 numbers, 100k-entry benchmarks, recovery time, 50-tab latency (AC8-L)
- [ ] 7.3 `BLOCKED: Group 5` Review the security of the trust boundaries implemented on Linux against design D14 and D18, and record findings and resolutions in `docs/architecture/security-review.md`; verify there is no open high-severity finding, then record M1-L as met after the owner's review
- [ ] 7.4 `DEFERRED: remote repository` Create the remote repository and GitHub Actions jobs that run the `xtask` commands (lint and L1/L2 on Linux, Windows and macOS; L3/L4-win; Windows ARM64 build check) with pinned action versions; verify a PR run shows all jobs green (gate C1)
- [ ] 7.5 `DEFERRED: Windows` Run the release-verification job on a Windows release build: forbidden switches, debugging endpoint probe with tabs open, `e2e` feature excluded. Verify `trust-boundaries/forbidden-engine-configuration#remote-debugging-port-probe` passes on Windows (AC5-W)
- [ ] 7.6 `DEFERRED: Windows reference machine` Run the performance job (20 runs) on the reference machine and add the Windows section of `docs/quality/performance-baseline.md`, with medians and p95 against Edge and the provisional gates; verify the review decision on binding gates is recorded (AC8-W)
- [ ] 7.7 `DEFERRED: Windows, macOS` Run the full L1-L4 suite on Windows x64 and L1/L2 on macOS. Verify:
  - all green (AC3-W, AC3-M)
  - axe zero critical/serious and the M-win checklist passed (AC6)
  - `cargo xtask trace --strict` shows no `deferred` scenario left (AC2)
- [ ] 7.8 `DEFERRED: Windows` Extend the security review to the Windows adapter (W3/W7 isolation, CDP allowlist, forbidden switches) in `docs/architecture/security-review.md`; verify there is no open high-severity finding, and record M1-W as met after the owner's review

## Mapping from revision 1 tasks

| Revision 1 | Revision 2 |
|---|---|
| 1.1-1.8, 1.10 (Windows spike, global go/no-go) | 6.1-6.3 (W1-W12, deferred); Linux gates 1.1-1.9 |
| 1.9 (macOS workflow, ARM64 VM, setup doc) | 6.13 (M1), 6.3 (W12), 0.9 (Linux setup doc) |
| 2.1-2.3 (workspace, lint, UI scaffold) | 0.4-0.6 |
| 2.4 (GitHub Actions as initial gate) | 7.4 (deferred); local gate 0.7 |
| 2.5 (CONTRIBUTING) | 0.9 |
| 3.1-3.8 (protocol and security core) | 2.1-2.8 |
| 4.1-4.3 (engine abstraction, simulator) | 3.1-3.4 (plus conformance suite 3.3) |
| 5.1-5.7 (WebView2 host) | 6.4-6.9 (deferred); Linux adapter 5.1-5.5 |
| 6.1-6.9 (shell and windows) | 5.6-5.14 (Linux); 6.5, 6.6, 6.11 (Windows); 2.19 (diagnostics) |
| 7.1-7.5 (tabs) | 3.5, 3.6, 4.3, 5.15, 5.16, 5.28 |
| 8.1-8.6 (navigation) | 3.7, 3.8, 4.6, 5.17, 5.18 |
| 9.1-9.6 (storage and history) | 2.9-2.12, 3.9, 4.7, 5.19 |
| 10.1-10.5 (omnibox) | 2.13, 2.14, 3.10, 4.4, 5.20 |
| 11.1-11.3 (settings) | 2.15, 2.16, 3.15, 4.8, 5.21 |
| 12.1-12.4 (connection security) | 3.11, 4.5, 4.6, 5.22 |
| 13.1 (SmartScreen) | 6.10 (Windows); Linux "unavailable" state 3.13, 4.8, 5.24 |
| 13.2-13.3 (permissions) | 3.12, 4.5, 5.23 |
| 14.1-14.3 (localization) | 2.17, 2.18, 3.15, 4.4, 5.25, 5.26, 6.12 |
| 15.1-15.3 (accessibility) | 4.9, 5.27, 6.12 |
| 16.1 (trace) | 2.20 (tool); 7.1, 7.7 (100%) |
| 16.2 (release verification) | 5.29 (Linux), 7.5 (Windows) |
| 16.3 (performance) | 7.2 (Linux), 7.6 (Windows) |
| 16.4 (full suites) | 7.1, 7.7 |
| 16.5 (security review) | 7.3, 7.8 |

## Workflow follow-up

- Validate with `openspec validate establish-vietbrowser-foundation --strict` after any artifact update.
- When a gate changes status, update `docs/architecture/feasibility-report.md` and the tags of the tasks it covers in the same commit.
- If M1-L is met while Windows infrastructure is still unavailable, decide whether to keep Groups 6-7 deferred in this change or to move them to a follow-up change through the update-change workflow.
- Archive only after M1-L and M1-W are met and reviewed (or after the split decision above), then verify the archived specs under `openspec/specs/`.
- Start the next change from `docs/product/roadmap.md` (M2 group).

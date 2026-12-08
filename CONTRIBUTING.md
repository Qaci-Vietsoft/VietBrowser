# Contributing to VietBrowser

VietBrowser is a desktop web browser for Vietnamese users: a Rust core, a Tauri 2 shell, and
platform engine adapters (WebView2 on Windows, the release platform; WebKitGTK on Linux, the
development and integration platform). Start with [docs/development/setup.md](docs/development/setup.md).

## Workspace layout

| Path | What lives there |
|---|---|
| `crates/vb-protocol` | Versioned UI-to-core command, response and event types; generates `ui/src/protocol/` |
| `crates/vb-security` | Trust zones, caller context, grant matrix, URL policy, forbidden engine configuration, security events |
| `crates/vb-core` | Browser state, reducers, the command router, settings, diagnostics; reaches engines only through `vb-engine` |
| `crates/vb-engine` | The engine-independent interface and the shared conformance suite |
| `crates/vb-engine-sim` | Deterministic simulated engine for L2 tests on any OS |
| `crates/vb-engine-webkitgtk` | Linux adapter (`cfg(target_os = "linux")`) |
| `crates/vb-engine-webview2` | Windows adapter (`cfg(windows)`; deferred) |
| `crates/vb-omnibox` | Input classification, search URL construction, suggestions ranking |
| `crates/vb-storage` | SQLite (bundled) history and preferences, IO actor, migrations |
| `crates/vb-i18n` | Fluent catalogs, Vietnamese text folding, locale formatting |
| `crates/vb-app` | Tauri application and platform glue |
| `xtask/` | The local gate and developer commands (`cargo xtask ...`) |
| `ui/` | Chrome UI, overlays and internal pages (Svelte 5, TypeScript strict) |
| `locales/` | Fluent catalogs (`vi`, `en`) shared by Rust and the UI |
| `tools/` | Development tools: `devenv` (container), `trace` (traceability) |
| `scripts/` | Machine setup scripts |
| `docs/` | Product, architecture, development and quality documentation |
| `spikes/` | Throwaway feasibility prototypes, outside the workspace |
| `openspec/` | Specifications and changes (the source of truth for requirements) |

## Platform gating and safety rules

- `vb-engine-webview2` compiles only on Windows and `vb-engine-webkitgtk` only on Linux; on other
  platforms each is an empty crate. Every other crate must build and pass its L1/L2 tests on
  Linux now, and on Windows and macOS when those are available.
- `#![forbid(unsafe_code)]` holds in every crate except the two engine adapters and `vb-app`.
  There, every `unsafe` block carries a `// SAFETY:` comment (clippy denies undocumented ones).
- Engine configuration lives in each adapter's `engine-config.toml`. Never enable a setting,
  switch or environment variable on the forbidden list in `crates/vb-security/src/forbidden.rs`
  outside `e2e`-only code; `cargo xtask check` scans for them.
- The UI never uses `innerHTML`, `outerHTML`, `insertAdjacentHTML`, `document.write` or
  `{@html}` (ESLint fails the build), loads no remote assets, and takes every user-visible string
  from the localization catalogs.
- Commands from the UI are authorized by the core from the view that delivered them, never from
  payload fields. A new command needs a protocol type, range checks, a grant-matrix entry, and a
  row in `docs/architecture/trust-boundaries.md`.

## Tests and evidence

- Tests declare the scenarios they cover with a comment on the line above:
  `// covers: tab-management/close-tab#close-rightmost-active-tab` (`# covers:` in Python). An
  unknown key, or a tag that is not directly above a test, fails `cargo xtask check`.
- The test's location sets its level: L1 unit (pure crates), L2 behavior (core on the simulated
  engine, UI on the mock protocol), L3-linux (real WebKitGTK), L4-linux (the built app). Windows
  levels are deferred.
- Simulated results never count as verification of engine behavior. Do not mark a scenario,
  task or acceptance criterion as passed on the strength of mocked, skipped, deferred or blocked
  results.

## Workflow

1. Requirements change only through OpenSpec: `openspec/changes/<change>/` holds the proposal,
   design, spec deltas and tasks. Validate with `openspec validate <change> --strict`.
2. Each task group gets a branch named `group-<n>-<topic>` (for example `group-2-shared-foundation`).
3. Commits follow [Conventional Commits](https://www.conventionalcommits.org/):
   `feat(core): ...`, `fix(xtask): ...`, `docs: ...`, `test(protocol): ...`, `build: ...`.
4. Before marking a task `[x]` in `tasks.md`: implement it, run its own verification, run
   `cargo xtask check`, and add a `Result:` line saying what was verified and where (host or
   container). Never check off a blocked or deferred task.
5. When a feasibility gate changes status, update `docs/architecture/feasibility-report.md` and
   the task tags it affects in the same commit.
6. A change is archived only after its milestones are met and the owner approves.

## Useful commands

```sh
cargo xtask doctor                                         # tool versions, missing packages
cargo xtask check                                          # the local gate
cargo xtask test --level l1                                # one test level
cargo xtask trace                                          # traceability report
cargo test -p vb-protocol --features ts-export export_bindings   # regenerate ui/src/protocol/
cargo xtask devenv run cargo xtask check                   # the gate in the ubuntu:22.04 container
```

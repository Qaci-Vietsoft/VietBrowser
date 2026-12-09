# Development setup (Linux-first)

This guide sets up a VietBrowser development machine on **Ubuntu 22.04 x86_64**, the
development and integration platform for the foundation change (design D1, D13). Windows is the
release platform; Windows and macOS work is deferred until those machines are available, and
nothing in this guide stands in for Windows validation.

Every command below was run as written. Each section says where: **host** (an Ubuntu 22.04
machine, as a normal user) or **container** (the `tools/devenv` image, see
[Reproducible container](#reproducible-container)).

## 1. Repository

The repository is a local Git repository; no remote, GitHub CLI or hosted CI is needed yet
(gate C1 is deferred). `old/`, `models/` and `envs/` are unrelated local directories and are
ignored.

```sh
git status --ignored --short      # host: old/ shows as ignored
```

## 2. System packages

`scripts/setup-ubuntu.sh` installs the Tauri 2 prerequisites, WebKitGTK 4.1 and its WebDriver,
Xvfb, D-Bus, AT-SPI tools, IBus with Unikey (for the manual Vietnamese input procedures), GNOME
Web (the informational performance baseline), and the system libraries Playwright's Chromium and
WebKit need. It is idempotent: it installs only what is missing, asks for `sudo` only then, and a
second run reports `no changes`.

```sh
scripts/setup-ubuntu.sh --check   # host: lists missing packages, changes nothing, exit 1 if any
scripts/setup-ubuntu.sh           # container (as root); on the host it needs sudo
scripts/setup-ubuntu.sh           # second run: "setup-ubuntu: no changes ..."
```

The Playwright part of the list comes from Playwright's own dry run, which simulates
`apt-get install`; it needs the apt package lists, so the script refreshes them when installing
and reports the dependencies as unknown (exit 1) in `--check` mode when the lists are missing.

## 3. Toolchains

Node.js 26.14.0 (pinned in `.nvmrc` and `ui/package.json` `engines`). Any installer works; the
host uses the official tarball without sudo:

```sh
mkdir -p ~/.local/lib/nodejs ~/.local/bin
curl -fsSLO https://nodejs.org/dist/v26.14.0/node-v26.14.0-linux-x64.tar.xz
curl -fsSL https://nodejs.org/dist/v26.14.0/SHASUMS256.txt | grep ' node-v26.14.0-linux-x64.tar.xz$' | sha256sum -c -
tar -xJf node-v26.14.0-linux-x64.tar.xz -C ~/.local/lib/nodejs
ln -sf ~/.local/lib/nodejs/node-v26.14.0-linux-x64/bin/{node,npm,npx} ~/.local/bin/
```

Rust and the pinned cargo tools (no sudo; installs rustup if needed):

```sh
scripts/install-toolchains.sh     # host and container
```

It installs the stable toolchain pinned in `rust-toolchain.toml` (with `rustfmt` and `clippy`),
`nightly-2026-12-01` (used only by `cargo fuzz`), `cargo-deny` 0.22.3, `cargo-fuzz` 0.13.2,
`tauri-cli` 2.13.0 and `tauri-driver` 2.2.0, skipping anything already at the pinned version, and
checks that `node --version` matches `.nvmrc`.

Then install the UI dependencies from the lockfile:

```sh
cd ui && npm ci                   # host and container
```

## 4. Check the machine

```sh
cargo xtask doctor                # host and container
```

`doctor` prints every tool version and lists missing system packages. It exits 0 only when
nothing is missing.

## 5. The local gate

One command runs every check a change must pass before a task is marked complete:

```sh
cargo xtask check                 # container: PASS; host: BLOCKED until step 2 has run with sudo
```

It runs, in order: `cargo fmt --check`, `cargo clippy -D warnings`, `cargo deny check`, the
Rust L1/L2 tests (and doc tests), `npm ci` (when `ui/node_modules` is missing or was installed
from a different `package-lock.json`), UI lint (including the `vb/no-raw-literals` rule for
user-visible text), typecheck, Vitest, the UI build, the feature-gated Linux code (clippy for the
Tauri shell in its `shell` and `e2e` feature sets and the WebKitGTK adapter's `real-engine`
feature, and `vb-app`'s tests with the shell compiled in; `BLOCKED` without
`libwebkit2gtk-4.1-dev`), Playwright in Chromium and WebKit against the mock protocol, the
protocol drift check, the localization parity check (`i18n-check`), the
forbidden engine configuration scan (`config-scan`), the trace tool's own tests, and the
traceability report. A step whose tool has not been built yet prints `SKIP (not configured yet)`
and is not counted as a pass.

The test steps record each test's outcome in `.vb-results/` (ignored by Git) for the
traceability report; see [section 7](#7-traceability-fuzzing-and-benchmarks).

### Results and exit codes

| Exit | Verdict | Meaning |
|---|---|---|
| 0 | `PASS` | Every step that ran passed, and at least one step ran. |
| 1 | `FAIL` | A step failed. Failure wins over every other result. |
| 2 | (usage) | Unknown command or arguments. |
| 3 | `DEFERRED (not a pass)` | A step needs infrastructure that does not exist yet (Windows, macOS, a remote repository). |
| 4 | `BLOCKED (not a pass)` | A step cannot run on this machine (for example missing system packages), or nothing ran because nothing is configured yet. |

`DEFERRED` and `BLOCKED` are never reported as passed, and no tool in this repository turns them
into a pass.

## 6. Test levels

```sh
cargo xtask test --level l1        # unit tests (Rust and Vitest)
cargo xtask test --level l2        # behavior tests: simulated engine, UI on the mock protocol
cargo xtask test --level l3-linux  # real WebKitGTK integration, headless
cargo xtask test --level l4-linux  # built app end to end (tauri-driver + WebKitWebDriver), headless
cargo xtask test --level all-linux # l1 + l2 + l3-linux + l4-linux
cargo xtask test --level l4-win    # on Linux: DEFERRED (exit 3), never PASS
```

`l3-linux` runs under `xvfb-run` (screen 1600x1000x24) inside `dbus-run-session`, so no
display or desktop session is needed. `l4-linux` runs `tests/e2e-linux/run.sh`: it builds the UI,
the `e2e` test build and the release build of the `vietbrowser` binary, then runs the Python
`unittest` suite in `tests/e2e-linux/`, which starts its own Xvfb display, D-Bus session and fresh
XDG directories for each test (see `tests/e2e-linux/harness.py`). One test file or test, or
repeated runs: `cargo xtask devenv run bash tests/e2e-linux/run.sh -k test_smoke --repeat 5`. The WebKitGTK web process
sandbox (bubblewrap) needs unprivileged user namespaces. Ubuntu 22.04 allows them by default;
check with:

```sh
sysctl kernel.unprivileged_userns_clone   # host: must be 1
unshare -Ur true && echo ok              # host: prints ok
```

`l1` covers the pure crates and the Vitest tests; `l2` covers `vb-core`, `vb-engine`,
`vb-engine-sim` and `vb-app` and the Playwright tests. The same path rules give each test its
level in the traceability report (`LEVEL_RULES` in `tools/trace/trace.py`).

Evidence rule (design D4, D12): L1/L2 results, including everything that runs on the simulated
engine or the mock protocol, are *simulated* evidence. An engine-dependent scenario counts as
verified on Linux only with L3-linux, L4-linux or manual Linux evidence, and on Windows only with
Windows evidence.

## 7. Traceability, fuzzing and benchmarks

```sh
cargo xtask trace                 # host and container: writes docs/quality/traceability.md
cargo xtask trace --strict        # acceptance (AC2): fails while any scenario is untraced
cargo xtask fuzz                  # host: command-router fuzzing, 1,000,000 runs (AC4)
cargo xtask perf                  # host: benchmarks, informational (AC8-L)
```

- **Traceability** (design D12). `tools/trace/trace.py` lists every scenario of the change with
  its `covers:` tests, manual procedures (`docs/quality/manual-tests.md`) and status per platform:
  `verified`, `simulated-only`, `deferred`, `missing`, or `n/a` (Windows-only scenarios on
  Linux). Scopes are in `docs/quality/validation-scope.md`. A test counts only through a recorded
  result in `.vb-results/` whose source fingerprint matches the current sources, so results from
  older sources, or a test that was not run, never count. Run `cargo xtask check` (and
  `cargo xtask perf` for benchmarks) before `cargo xtask trace` to record fresh results.
  `--strict` checks Windows-only scenarios only with `--include-windows`.
- **Fuzzing** uses `nightly-2026-12-01` and `cargo-fuzz` (installed by
  `scripts/install-toolchains.sh`). `--runs N` changes the iteration count. New inputs go to the
  ignored `crates/vb-core/fuzz/corpus/`; the committed seeds and dictionary are in
  `crates/vb-core/fuzz/`.
- **Benchmarks** are `#[ignore]`d tests named `bench_*`, run in release mode by
  `cargo xtask perf`. Their numbers go in `docs/quality/performance-baseline.md`; Linux numbers
  are informational.

## Reproducible container

`tools/devenv/Dockerfile` builds an `ubuntu:22.04` image that runs the same setup and toolchain
scripts (design D13, AC9). It is the reference environment while the host lacks the system
packages, and the clean-room check for AC9.

```sh
cargo xtask devenv build                       # host: builds vietbrowser-devenv:local
cargo xtask devenv run cargo xtask check       # host: runs the local gate in the container
cargo xtask devenv check --no-cache            # host: AC9, a no-cache build whose last step is `cargo xtask check`
```

`devenv run` mounts the repository at `/work`, runs as your user id, and keeps the cargo home
in the named volume `vietbrowser-devenv-home` and the target directory in a volume named
`vietbrowser-devenv-target-<hash>`, where the hash is of the checkout's path. Each checkout or
worktree therefore gets its own target directory: cargo identifies workspace members by
relative path, so two checkouts sharing one target directory would reuse each other's stale
build artifacts. Remove volumes of deleted worktrees with `docker volume rm`. It passes `--security-opt seccomp=unconfined`,
`apparmor=unconfined` and `systempaths=unconfined` so that WebKitGTK's bubblewrap sandbox can
create its namespaces inside the container; this relaxes the container's confinement, never the
browser's sandbox, and the image is for development only.

## Status tags and gates

Tasks in `openspec/changes/establish-vietbrowser-foundation/tasks.md` carry a status tag:

- `READY`: prerequisites and gates met; can start now.
- `BLOCKED: <tasks or gates>`: waits for those tasks, or for those gates to be `PASSED` in
  `docs/architecture/feasibility-report.md`.
- `DEFERRED: <infrastructure>`: needs Windows, macOS, a Windows reference machine or a remote
  repository.
- `[x]` (COMPLETED): implemented, verified with the stated evidence, and `cargo xtask check`
  passing. Each completed task has a `Result:` note saying what was verified and where.

Blocked and deferred tasks are never checked off. Gate statuses (`PENDING`, `PASSED`, `FAILED`,
`DEFERRED`) live in the feasibility report and change in the same commit as the task tags they
affect.

## Troubleshooting

- **`UI L2: Playwright` is BLOCKED on the host.** The browser system libraries are missing. Run
  `scripts/setup-ubuntu.sh` (needs sudo), or run the gate in the container with
  `cargo xtask devenv run cargo xtask check`.
- **`cargo: command not found` in a new shell.** Run `source ~/.cargo/env` or open a login shell.
- **Generated protocol types are stale.** Regenerate them with
  `cargo test -p vb-protocol --features ts-export export_bindings` and commit `ui/src/protocol/`.

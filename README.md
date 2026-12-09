# VietBrowser

VietBrowser is a desktop web browser for Vietnamese users. The plan is a Windows browser built on Microsoft Edge WebView2 (Chromium), with:
- a Vietnamese-first interface;
- privacy by default;
- an AI assistant that can read and act on pages;
- a trusted gateway to the Store and F-Coin ecosystem.

The browser has three layers:
- a **Rust core** that holds the browser state and rules;
- a **Tauri 2 shell** whose interface is written in **Svelte**;
- **platform engine adapters** that host web content: WebView2 on Windows, the release platform, and WebKitGTK on Linux, the development and integration platform.

The project is specification-driven: requirements live in [`openspec/`](openspec/) and every scenario is traced to tests.

> **Status: development preview, version 0.1.0. Not ready for everyday browsing.** The built app shows the browser interface, but it does not load web pages yet (see [Current status](#current-status)).

## Current status

| | |
|---|---|
| Version | `0.1.0` (workspace, UI and app) |
| Milestone | **M1-L, the Linux foundation**: in progress |
| Active change | [`establish-vietbrowser-foundation`](openspec/changes/establish-vietbrowser-foundation/): 62 of 112 tasks done (2026-12-09) |
| Release platform | Windows 10/11, x64 and ARM64: **not built or tested yet** (deferred until Windows machines are available) |
| Development platform | Ubuntu 22.04 x86_64, with the real WebKitGTK 2.50 engine |
| Traceability (Linux) | 86 scenarios verified, 63 verified only with the simulated engine, 19 without evidence yet, 10 not applicable ([report](docs/quality/traceability.md)) |

Progress of the foundation change, by task group:

| Group | Status |
|---|---|
| 0. Development environment | Done, except installing host packages, which needs `sudo` (everything runs in the dev container) |
| 1. Linux feasibility gates L1-L14 | Run; the report awaits owner review; the fullscreen check (L9) is pending |
| 2. Shared foundation (protocol, security, storage, i18n) | Done |
| 3. Core and engine abstraction | Done (tested with the simulated engine) |
| 4. Browser interface on the mock protocol | Done (tested with the mock protocol) |
| 5. Linux integration with the real engine | In progress. The WebKitGTK adapter passes its integration tests: view lifecycle, crash and network-process recovery, content isolation and sandbox. Connecting it to the app (task 5.6) is under way. |
| 6. Windows and macOS | Deferred |
| 7. Validation and release | Not started |

**What "it does not load web pages yet" means.** The app still runs with a placeholder engine that creates no web views. Windows, tabs, the omnibox, settings and the internal pages work, but no website opens. Plugging the WebKitGTK adapter into the app is foundation tasks 5.6-5.8.

## Features

Status labels:
- **Built**: implemented in the core and interface and covered by tests. It reaches the running app once Group 5 connects the real engine.
- **Engine-tested**: also verified against the real WebKitGTK engine on Linux.
- **Planned (Mx)**: scheduled for that milestone in the [roadmap](docs/product/roadmap.md).

Nothing has been verified on Windows yet.

### In the foundation (milestone M1)

| Area | What it does | Status |
|---|---|---|
| Windows and tabs | Several windows; create, close and drag-or-keyboard reorder tabs; closing the last tab closes the window; reopen up to 25 closed tabs; pages that open new windows get a tab with the opener kept | Built |
| Pop-ups | Pop-ups without a user click are blocked, with an indicator | Built |
| Navigation | Back, forward, reload, stop, home; load state | Built |
| Error pages | Vietnamese and English error pages for DNS failure, refused connection, timeout and offline | Built |
| Page dialogs | Browser-drawn alert, confirm and prompt dialogs; confirmation when a page tries to block closing | Built |
| External apps | Links such as `mailto:` ask before opening another app, only after a click; dangerous schemes are blocked | Built |
| Omnibox | One box for addresses and searches; Google, Bing, Cốc Cốc or a custom engine; suggestions from local history, also when typed without diacritics | Built |
| History | Stored on the device, grouped by day, searchable with or without Vietnamese diacritics (including `đ`), deletable | Built |
| Settings | Typed, validated and saved; search engine, home page, start-up page, language; reset to defaults if the file is damaged | Built |
| Connection security | Security indicator, certificate details, warning page for certificate errors (continue for the session), HTTPS-first | Engine-tested |
| Site permissions | Camera, microphone, location, notifications and others are denied by default, with an indicator | Engine-tested |
| Phishing and malware protection | Microsoft SmartScreen on Windows; on Linux the browser says plainly that protection is unavailable | Built (Windows deferred) |
| Crash recovery | A crashed or hung page shows a recovery page and reloads; a failed engine restarts (Linux: about 0.3 s to reload all tabs) | Engine-tested |
| Isolation and sandbox | Web pages cannot reach the browser interface or the app; the engine sandbox is always on | Engine-tested |
| Languages | Vietnamese and English interface, switched without a restart; the first run follows the system language | Built |
| Vietnamese typing | Telex and VNI through the system input method (IBus, Unikey) | Built (desktop check pending) |
| Accessibility | Full keyboard use, F6 between areas, screen-reader names and states, WCAG 2.2 AA checks | Built |
| Keyboard shortcuts | Ctrl+T, Ctrl+W, Ctrl+Shift+T, Ctrl+L, Ctrl+Tab and others, also while a page has focus | Built |
| Fullscreen | A notice naming the site and an exit with Escape | Pending (feasibility gate L9) |
| Performance markers | Start-up, new tab and first paint timings kept locally | Built; baseline being measured |
| PDF viewing | The engine's built-in viewer | Engine default (Windows) |

### Not implemented yet

| Milestone | Features |
|---|---|
| M2: daily driver | Signed installer and auto-update, session restore, bookmarks, download manager, permission prompts and management, page tools (find, zoom, screenshots, print, developer tools), opt-in crash reporting |
| M3: private and smart (MVP) | Private browsing, ad and tracker blocking, reader mode, AI page assistant, pinned tabs and tab search, sleeping tabs, import from Chrome/Edge, multiple profiles, **vertical tabs** (proposed: [`add-vertical-tabs`](openspec/changes/add-vertical-tabs/)) |
| M4: Store ecosystem | Password manager and autofill, Store sign-in with Google, Store app windows, F-Coin payments |
| M5: sync and agent | End-to-end encrypted sync, AI agent, page translation |
| M6: GA | Progressive web apps, browser extensions (after a feasibility spike) |
| Later or unscheduled | Tab groups, remote search suggestions, enterprise policies, a cross-platform engine decision |
| After M6 | **Android and iOS apps**: a feasibility spike comes first (proposed: [`spike-mobile-apps`](openspec/changes/spike-mobile-apps/)) |

Linux and macOS are not release platforms. Linux is used to develop and test the browser.

## Getting started

### Requirements

- Ubuntu 22.04 x86_64 is the reference machine. Other Linux distributions and macOS can build the platform-independent parts only.
- Docker, for the reproducible dev container, which is the reference environment.
- Git, and Node.js 26.14.0 (pinned in `.nvmrc`). Rust 1.100.1 (pinned in `rust-toolchain.toml`) and the cargo tools are installed by the script below.

The full guide, with exit codes and troubleshooting, is [docs/development/setup.md](docs/development/setup.md).

### 1. Clone and install toolchains

```sh
git clone https://github.com/Qaci-Vietsoft/VietBrowser.git
cd VietBrowser
scripts/install-toolchains.sh          # Rust and cargo tools, user-local, no sudo; checks Node.js
```

### 2a. Work in the dev container (recommended)

```sh
cargo xtask devenv build                    # builds the vietbrowser-devenv:local image
cargo xtask devenv run cargo xtask check    # runs the local gate inside the container
```

`cargo xtask devenv run <command>` runs any command below inside the container. The container relaxes only Docker's own seccomp, AppArmor and `/proc` restrictions, so that WebKit's sandbox can start. The browser's sandbox stays on.

### 2b. Or work on the host

```sh
sudo scripts/setup-ubuntu.sh           # system packages (WebKitGTK, Xvfb, build tools)
cargo xtask doctor                     # checks the machine
cargo xtask check                      # the local gate: format, lint, tests, traceability
```

### 3. Run the tests

```sh
cargo xtask test --level l1         # unit tests (Rust and Vitest)
cargo xtask test --level l2         # behavior tests: simulated engine; interface on the mock protocol
cargo xtask test --level l3-linux   # the real WebKitGTK engine, headless
cargo xtask test --level l4-linux   # the built app end to end, headless
cargo xtask test --level all-linux  # all of the above
cargo xtask trace                   # regenerates docs/quality/traceability.md
```

Simulated and mock results are reported as such and never count as verification on a real platform. Windows levels report `DEFERRED` on Linux, never `PASS`.

### 4. Build and run the app (Linux)

```sh
npm --prefix ui ci && npm --prefix ui run build
cargo build -p vb-app --features shell --release
./target/release/vietbrowser
```

This needs a desktop session (X11 or Wayland) and the packages from step 2b.

### 5. Try the preview in a web browser (any OS, including Apple Silicon Macs)

[`package/Dockerfile.mac`](package/Dockerfile.mac) builds the app from source for the CPU of the machine that builds it, x86-64 or ARM64. Despite its name, it works on any OS with Docker. The image shows the app in your web browser through noVNC:

```sh
docker build -f package/Dockerfile.mac -t vietbrowser-app:local .
docker run --rm --shm-size=1g \
  --security-opt seccomp=unconfined --security-opt apparmor=unconfined --security-opt systempaths=unconfined \
  -p 127.0.0.1:6080:6080 vietbrowser-app:local
```

Open <http://localhost:6080/vnc.html?autoconnect=true&resize=scale>. The password is `vietbrowser`; pass `-e VNC_PASSWORD=...` to change it.
- The security options let WebKit's own sandbox start inside the container; they do not turn it off.
- Do not run the image under CPU emulation, for example `--platform linux/amd64` on Apple Silicon: emulators cannot install the sandbox's seccomp filter, and the engine refuses to start.

## Repository layout

| Path | Contents |
|---|---|
| `crates/vb-core` | Browser state, command router, settings, diagnostics |
| `crates/vb-protocol` | Versioned interface-to-core commands and events; generates TypeScript types |
| `crates/vb-security` | Trust zones, permission grants, URL policy, forbidden engine settings |
| `crates/vb-engine`, `vb-engine-sim` | Engine interface, shared conformance suite, simulated engine |
| `crates/vb-engine-webkitgtk`, `vb-engine-webview2` | Linux and Windows engine adapters |
| `crates/vb-omnibox`, `vb-storage`, `vb-i18n` | Omnibox logic; SQLite history and preferences; translations and Vietnamese text folding |
| `crates/vb-app` | The Tauri application |
| `ui/` | Browser interface and internal pages (Svelte 5, TypeScript) |
| `locales/` | Vietnamese and English translation catalogs |
| `xtask/`, `scripts/`, `tools/` | Local gate, setup scripts, dev container, traceability tool |
| `tests/e2e-linux/` | End-to-end tests of the built app |
| `spikes/` | Throwaway feasibility prototypes |
| `openspec/` | Specifications and changes |
| `docs/` | Product, architecture, development and quality documents |

[CONTRIBUTING.md](CONTRIBUTING.md) has the full layout and the conventions.

## Specifications and documents

- **OpenSpec changes** ([`openspec/changes/`](openspec/changes/)):
  - [`establish-vietbrowser-foundation`](openspec/changes/establish-vietbrowser-foundation/): the current work. It has a proposal, a design, 13 capability specs and the task list with recorded results.
  - [`add-vertical-tabs`](openspec/changes/add-vertical-tabs/): proposed, M3.
  - [`spike-mobile-apps`](openspec/changes/spike-mobile-apps/): proposed, after M6.
- The main specs directory, `openspec/specs/`, fills in as changes are archived. None has been archived yet.
- Product documents: [capability map](docs/product/capability-map.md) and [roadmap](docs/product/roadmap.md).
- Architecture documents: [feasibility report](docs/architecture/feasibility-report.md), [trust boundaries](docs/architecture/trust-boundaries.md), [chrome UI](docs/architecture/chrome-ui.md).
- Quality documents: [traceability](docs/quality/traceability.md), [validation scope](docs/quality/validation-scope.md), [manual tests](docs/quality/manual-tests.md), [performance baseline](docs/quality/performance-baseline.md).

## Contributing

Read [CONTRIBUTING.md](CONTRIBUTING.md) and [docs/development/setup.md](docs/development/setup.md). Changes to behavior start as an OpenSpec change, and `cargo xtask check` must pass before a commit.

# Design: VietBrowser Foundation

Labels: **[V]** verified against current documentation or by inspecting the development host during discovery (revision 2: 2026-12-08); **[K]** documented behavior not re-verified - confirmed by a validation gate (D15); **[A]** assumption; **[P]** proposed target, to be baselined, never assumed.

Revision 2 (Linux-first) - see "Revision history" at the end for what changed relative to the approved revision 1.

## Context

- Greenfield repository: no code, no existing specs (see proposal.md - Why).
- Release target (unchanged): Windows 10 22H2+ and Windows 11, x64 and ARM64.
- Development environment [V]: one Ubuntu 22.04.5 x86_64 host (24 cores, 62 GB RAM), headless (no display server), Docker available, Node.js 26.14 installed, Rust not yet installed. No Windows or macOS machine, WebView2, Edge, Windows ARM64 VM, Windows accessibility tools, GitHub CLI, or remote repository. One developer working with AI coding agents.
- Stack direction: Tauri 2, Rust, Microsoft Edge WebView2 (Chromium) on Windows, SQLite with FTS5. Discovery showed that Tauri's model (one trusted webview with IPC) differs from a browser's (many untrusted webviews, deep engine control), and revision 2 showed that the Windows engine cannot run at all on the development host. Both shape the decisions below.
- Requirements are in `specs/`; product scope, priorities, and future changes are in `docs/product/capability-map.md` and `docs/product/roadmap.md`.

### Verified platform constraints

| # | Constraint | Status | Consequence |
|---|---|---|---|
| C1 | Tauri multi-webview per window (`WebviewBuilder`, `Window::add_child`) is behind the `unstable` feature in Tauri 2 and still in the Tauri 3 alpha; `add_child` regressed in 2.0.5 | [V] | Do not build tab hosting on Tauri multiwebview (D2) |
| C2 | Tauri/wry renders with WKWebView on macOS and WebKitGTK on Linux; WebView2 Rust bindings are Windows-only | [V] | Engine-independent core; per-platform engine adapters (D1, D4) |
| C3 | WebView2 CDP is callable in-process (`CallDevToolsProtocolMethod`, session variant) without a remote debugging port; calls may complete out of order unless awaited | [V] | CDP stays core-only on Windows; ordered calls are awaited (D9) |
| C4 | SmartScreen: `IsReputationCheckingRequired` defaults to true, applies per user data folder (true if any WebView2 in the folder sets true), and is overridden when disabled in Windows | [V] | One content data folder; settings show OS override (safe-browsing spec) |
| C5 | Extensions: `AreBrowserExtensionsEnabled` must be set at environment creation; otherwise `AddBrowserExtension` fails `ERROR_NOT_SUPPORTED`; reconnecting with a different value fails `ERROR_INVALID_STATE`; only unpacked extensions from a local folder | [V] | Environment options are a one-way decision per data folder; extensions are P3 and need their own environment plan |
| C6 | Google blocks OAuth in embedded webviews (`disallowed_useragent`), with community reports involving WebView2 | [V] | Store sign-in must use the system browser (future); general Google sign-in is gates W6/L13 |
| C7 | WebView2 Evergreen runtime is serviced by Microsoft | [K] | Chromium security patches are not our release burden on Windows (D3) |
| C8 | WebView2 COM objects must be used on the thread that created them (STA UI thread) | [K] | Single browser thread for engine + state (D6) |
| C9 | Certificate objects are exposed on `ServerCertificateErrorDetected`; details of valid connections need CDP `Security`/`Network` domains (partly experimental) | [K] | Certificate details may be unavailable on Windows; spec defines that case |
| C10 | Built-in password autosave and general autofill store data opaquely in the user data folder with no enumeration API | [K] | Both stay **off** in the foundation; password management is a future change |
| C11 | WebView2 is documented for Windows only; Microsoft has said it will not publicly release it for Linux or macOS (reported secondhand); running it under Wine is not viable | [V] | The Windows adapter cannot be exercised on the development host; Windows gates are deferred (D15) |
| C12 | Ubuntu 22.04 (jammy-updates) ships WebKitGTK 2.50.4 for both `webkit2gtk-4.1` (GTK 3) and `webkitgtk-6.0` (GTK 4), plus `webkit2gtk-driver` (WebKitWebDriver) | [V] (local `apt-cache`) | A current, distribution-serviced real engine is available on the host (D3) |
| C13 | Tauri 2 on Linux runs wry on GTK 3 with `webkit2gtk-4.1` (prerequisites: `libwebkit2gtk-4.1-dev build-essential curl wget file libxdo-dev libssl-dev libayatana-appindicator3-dev librsvg2-dev`); GTK 3 and GTK 4 cannot be initialized in one process | [V] | The Linux adapter uses the `webkit2gtk-4.1` API in the same process as the Tauri 2 shell |
| C14 | WebKitGTK provides: per-context URI scheme registration; a context with its own website data manager (2.10); the main resource's certificate (`get_tls_info`); `load-failed-with-tls-errors` and per-host certificate allowance (2.6); `permission-request`; `script-dialog`; `create` with a related view (2.4); `decide-policy`; `web-process-terminated`; `is-web-process-responsive` and `terminate_web_process` (2.34); sandboxing (2.26); `download-started`; preferred languages | [V] | Every `EngineEvent` (D4) has a Linux source; certificate details need no developer protocol on Linux |
| C15 | WebKitGTK has no integrated reputation service. Epiphany removed its Google Safe Browsing integration in 2019, citing Google's terms. The Safe Browsing API is for non-commercial use only, and commercial use requires Web Risk | [V] | Linux has no phishing/malware protection in this change (D18; safe-browsing spec) |
| C16 | Google sign-in has intermittently refused WebKitGTK browsers ("This browser or app may not be secure"); the current status is unknown | [V] (bug reports 2017-2022) | L13 records the outcome; no user-agent spoofing |
| C17 | Tauri 3.0 alpha (from September 2026) adds a CEF runtime for Windows, macOS and Linux, chosen at build time, one runtime per binary; it is not available in Tauri 2; its Linux build uses GTK 4; multiwebview remains `unstable` | [V] | CEF is not adopted now; it is a re-evaluation trigger (D1) |
| C18 | Tauri WebDriver testing (`tauri-driver`) supports Linux (WebKitWebDriver) and Windows (Edge Driver), not macOS | [V] | End-to-end tests can run on Linux now (L4-linux, D12) |
| C19 | The host is headless; Xvfb 21.1 and Weston 9 are installable; bubblewrap 0.6.1 and AT-SPI are installed | [V] (local) | Headful tests run under Xvfb; the WebKitGTK sandbox needs unprivileged user namespaces, available on the host and usually not in default Docker [K] |
| C20 | WebKitGTK renderer isolation is not equivalent to Chromium site isolation | [A] | Measured by L5; recorded as a Linux limitation (D18) |

## Goals / Non-Goals

**Goals:**
- Validate each architectural and security assumption with the smallest capability-specific gate before building on it, so that an unavailable platform never blocks unrelated work (D15).
- Do as much implementation and testing as possible on Ubuntu 22.04 with a real engine, keeping the code structured for Windows and future platforms.
- Fix the trust zones, command/event protocol, engine abstraction, storage conventions, and data ownership that later changes extend rather than rewrite.
- Ship a minimum browser that exercises every contract end to end on Linux, and on Windows once its deferred validation runs.
- Make requirements traceable to tests with per-platform evidence, and make performance measurable from day one.

**Non-Goals:**
- Linux or macOS as release platforms in this change. The Linux adapter exists for development and integration; promoting Linux is a future change.
- Replacing WebView2 as the Windows release engine (CEF is a re-evaluation trigger, D1).
- Engine adapters other than Linux, Windows, and the simulated engine.
- Multiple profiles, private mode, sync, AI, Store, extensions, installer/auto-update (future changes; see roadmap).
- Any VietBrowser backend service.
- Fixed performance targets before the baseline exists.
- Hosted CI as the initial development gate.

## Decisions

### D1. Architecture: engine-independent core, Tauri 2 shell, platform engine adapters

```mermaid
flowchart TB
  subgraph App["vietbrowser (Rust, one process per user session)"]
    Shell["vb-app: Tauri 2 bootstrap, windows, IPC registration, platform glue"]
    Core["vb-core: BrowserState, reducers, command router"]
    Engine["vb-engine (trait + conformance suite)"]
    WV2["vb-engine-webview2 (cfg windows)"]
    WKG["vb-engine-webkitgtk (cfg linux)"]
    Sim["vb-engine-sim (any OS, tests)"]
    Omni["vb-omnibox"]
    Store["vb-storage (history, prefs) - IO actor thread"]
    Sec["vb-security: zones, URL/scheme policy, validation"]
    I18n["vb-i18n: Fluent catalogs"]
  end
  ChromeUI["Chrome UI webview (Tauri, chrome env)"]
  Overlay["Overlay views (chrome env)"]
  Internal["Internal page views (chrome env, vietbrowser://)"]
  Content["Content views (content env, NO bridge)"]

  ChromeUI -- "Tauri IPC: vb_dispatch / vb://event" --> Shell
  Overlay -- "Tauri IPC (Windows) / per-view engine channel (Linux), overlay grant" --> Shell
  Internal -- "per-view engine channel, per-page grant" --> Engine
  Shell --> Core
  Core --> Sec
  Core --> Omni
  Core --> Store
  Core --> Engine
  Engine --> WV2
  Engine --> WKG
  Engine --> Sim
  WV2 -- "COM / in-process CDP" --> Content
  WKG -- "GObject API" --> Content
```

| Concern | Windows (release) | Linux (development and integration) | macOS (optional dev host) |
|---|---|---|---|
| Shell | Tauri 2 (wry on WebView2) | Tauri 2 (wry on WebKitGTK, GTK 3) | not built |
| Content engine adapter | `vb-engine-webview2` (raw WebView2 controllers) | `vb-engine-webkitgtk` (raw WebKitWebView, `webkit2gtk-4.1`) | none (simulated engine only) |
| Content hosting | child HWND content host (D2) | GTK widget tree in the Tauri window (D2) | - |
| Overlays | owned borderless Tauri popup windows | chrome-context overlay views inside the window | - |
| Engine servicing | Evergreen runtime (Microsoft) | distribution packages (Ubuntu) | - |
| Reputation service | SmartScreen | none (D18) | - |
| End-to-end automation | `tauri-driver` + Edge Driver, `e2e` harness | `tauri-driver` + WebKitWebDriver under Xvfb, `e2e` harness | - |
| Validation | Windows gates W1-W12, deferred | Linux gates L1-L14, now | gate M1, deferred |

- **Why:** this keeps the approved Windows architecture (Tauri where it is strong; raw WebView2 where a browser needs full control). It adds a real Linux engine that is the same stack Tauri 2 already uses on Linux, so there is no second engine in the process and no GTK 3/GTK 4 conflict (C13). It proves the engine abstraction against two real engines instead of one plus a simulator.
- **Alternatives evaluated** (criteria requested for revision 2):

| Option | Feasible on the host now | Browser capabilities | Security | Maintainability (one developer) | Resources | Cross-platform | Fidelity to the Windows release engine | Verdict |
|---|---|---|---|---|---|---|---|---|
| **A+L. Tauri 2 + WebView2 (Windows) + WebKitGTK (Linux)** | Yes (C12, C13) | All `EngineEvent`s have a source (C14); native certificate access; no reputation service (C15) | Engine serviced by Microsoft / Ubuntu; bubblewrap sandbox; weaker renderer isolation on Linux (C20) | Two thin adapters + simulator behind one interface and one conformance suite; stable APIs | No bundled engine on either platform | Windows, Linux | Low for engine behavior (WebKit vs Chromium); high for core, protocol, UI, storage | **Chosen** |
| C-L. Tauri 2 shell + raw CEF content adapter on Linux | Risky: CEF's Linux integration uses GTK 4 while the Tauri 2 shell is GTK 3 (C13, C17); windowed CEF is historically X11-only [K]; message-loop integration | Chromium hooks close to WebView2 | We would ship and patch Chromium for Linux builds | Highest integration cost; bindings track CEF releases closely | Bundles Chromium (on the order of 100+ MB) [K] | Windows, macOS, Linux | High | Fallback if WebKitGTK fails L2, L4 or L5 (with a Linux shell of its own) |
| C-3. Tauri 3 CEF runtime on every platform | Alpha only (C17) | Chromium everywhere | We own the Chromium patch cadence everywhere; loses Evergreen servicing (C7) | One real adapter, but alpha APIs and a Tauri 2 to 3 migration | Bundles Chromium on every platform | Windows, macOS, Linux | Highest | Re-evaluate when stable (trigger c); not adopted now, as that would replace the release stack without evidence |
| E. Electron (`WebContentsView`, session partitions) | Yes | Mature browser primitives; Chromium everywhere | Node.js in the main process; patching follows Electron releases | Rust core only through a native addon; shell and IPC rewritten | Bundles Chromium and Node.js | Windows, macOS, Linux | High | Rejected: no capability gap justifies replacing the stack |
| B-L. Pure GTK 3 (gtk-rs) + WebKitGTK shell on Linux | Yes | Same as A+L | Same as A+L | Separate Linux shell; only `vb-app` differs | Same as A+L | Linux only | Same as A+L | Fallback if L1 or L2 fails for the Tauri window |
| B-W. Pure Win32 + WebView2 (no Tauri) | Not on the host | Same as A on Windows | Same as A | Only `vb-app` differs | Same as A | Windows only | n/a | Unchanged Windows fallback if W1-W3 fail |
| S. Servo/Verso, Ladybird | Partly | Web compatibility not sufficient for a daily browser [A] | Unproven | Immature embedding APIs [A] | Small | Varies | Low | Rejected |

- **Re-evaluation triggers** (each requires an update-change to this design): (a) WebKitGTK fails L2, L4 or L5 → evaluate B-L, then C-L; (b) W1-W3, W7, W8 or W9 fails on Windows → B-W or C-3; (c) Tauri 3 becomes stable with stable CEF multiwebview → roadmap item 28 evaluates C-3 for all platforms; (d) the product decides to ship on Linux (capability-map Q6) → Linux release requirements (reputation provider, packaging, isolation review).

### D2. Content hosting per platform

Each browser window keeps one full-size chrome webview created by Tauri. The chrome UI reports its layout with the `layout.setContentInsets` command; the core validates it (non-negative, within the window) and sizes the content area. Scale or DPI changes re-run layout. Only the active tab's view is visible. Shortcuts typed while content has focus are routed to the same command table as chrome shortcuts.

- **Windows (validated by W1/W2, unchanged):** the engine host creates a child HWND ("content host") above the chrome webview in z-order, sized to the content rectangle; all tab controllers for that window are parented to it. Overlays (omnibox suggestions, menus, permission and security popovers, browser-owned dialogs) render in owned, borderless, transparent Tauri popup windows above the content host, in the chrome environment with an `overlay` grant. Shortcuts in content use the controller's `AcceleratorKeyPressed` event [K]. `CompositionController` remains the W2 fallback.
- **Linux (validated by L2/L3):** Tauri 2 exposes the window's GTK container on Linux [K]. The adapter places the chrome webview and a content container in a `GtkOverlay`. The content container sits above the chrome webview, sized to the content rectangle, and holds each tab's `WebKitWebView`. Overlays are chrome-context `WebKitWebView`s added as overlay children above the content container. This avoids separate top-level popup windows, whose positions Wayland does not let clients set [K]. Shortcuts are intercepted at the GTK window before the focused page receives the key event [A].
- **Why not Tauri multiwebview:** C1.

### D3. Engine runtime per platform

- **Windows (unchanged):** WebView2 Evergreen, not Fixed Version (C7). The minimum runtime version is the highest "introduced in" version among the APIs used, recorded by the Windows gates and checked at startup (engine-host spec).
- **Linux:** the distribution's WebKitGTK (`webkit2gtk-4.1`), serviced by Ubuntu (C12). The minimum version is the highest "since" version among the APIs used (at least 2.34 per C14; the final value is recorded by Group 1). It is checked at startup against the running library. The package dependency makes the "runtime missing" case not applicable on Linux (engine-host spec).
- **Content environment options** are fixed per data folder (C5) and kept minimal:
  - Windows: extensions disabled, password autosave off, general autofill off, SmartScreen per setting, `Language` and `Accept-Language` from localization settings, no extra browser arguments except an allowlist.
  - Linux: a separate `WebKitWebContext` with its own website data manager directories; sandbox enabled; TLS errors enforced; preferred languages from localization settings. Content views get no script message handlers and no user scripts. Developer extras are off outside the `e2e` build, and universal file-URL access is off. Media capture is enabled only so that camera/microphone requests reach the permission handler and are denied with the standard result (verified by L6).

### D4. Engine abstraction, simulated engine and conformance suite

`vb-engine` defines an engine-independent interface. `vb-engine-webview2` (Windows) and `vb-engine-webkitgtk` (Linux) are the real implementations; `vb-engine-sim` is a deterministic simulated engine used by behavior tests on any OS.

```rust
// Illustrative contract (names may change; behavior may not)
trait EngineHost {
    fn create_view(&mut self, req: CreateView) -> Result<ViewId, EngineError>;
    fn close_view(&mut self, view: ViewId);
    fn navigate(&mut self, view: ViewId, url: ValidatedUrl, kind: NavKind) -> Result<(), EngineError>;
    fn go_back(&mut self, view: ViewId); fn go_forward(&mut self, view: ViewId);
    fn reload(&mut self, view: ViewId, bypass_cache: bool); fn stop(&mut self, view: ViewId);
    fn set_visible(&mut self, view: ViewId, visible: bool);
    fn set_bounds(&mut self, host: HostId, rect: Rect);
    fn respond_permission(&mut self, req: PermissionReqId, decision: Decision);
    fn clear_browsing_data(&mut self, kinds: DataKinds, range: TimeRange) -> Pending<()>;
}
// Engine -> core, always tagged with ViewId; unknown/closed views are dropped.
enum EngineEvent {
    NavigationStarting { view, nav_id, url, is_user_initiated, is_redirect },
    NavigationCommitted { view, nav_id, url, is_same_document },
    NavigationCompleted { view, nav_id, outcome: NavOutcome /* Ok | Failed(ErrorClass) */ },
    TitleChanged { view, title }, FaviconChanged { view, url },
    HistoryAvailability { view, can_back, can_forward },
    SecurityStateChanged { view, state: SecurityState },
    CertificateError { view, nav_id, host, error: CertErrorKind, is_hsts: Option<bool> },
    NewWindowRequested { view, url, user_gesture, deferral: NewWindowDeferral },
    PermissionRequested { view, req, origin, embedding_origin, kind },
    ExternalSchemeRequested { view, uri, origin, user_gesture, deferral },
    ScriptDialog { view, kind, origin, message, deferral },
    BeforeUnloadDialog { view, deferral },
    FullscreenChanged { view, fullscreen }, DownloadStarting { view, file_name },
    RendererFailed { view, kind: RendererFailure /* Crashed | Unresponsive */ },
    EnvironmentFailed { env, kind },
}
```

- **Conformance suite** (test-only, owned by `vb-engine`): one set of cases parameterized by adapter, covering view lifecycle, navigation outcomes, titles, history availability, new windows with opener, permission denial, dialogs, failures, and late events. It runs against the simulated engine at L2 and against each real adapter at L3 on its platform. Cases the simulator cannot model faithfully are marked `real-only` and are skipped, not passed, at L2.
- **Evidence rule:** L1/L2 results (unit tests, simulated engine, UI on a mock protocol) prove engine-independent logic only. A scenario whose behavior depends on the engine counts as verified on a platform only with L3/L4/manual evidence from that platform (D12).
- `vb-core` depends only on `vb-engine`. `#![forbid(unsafe_code)]` applies everywhere except the two real adapter crates and `vb-app` platform glue.

### D5. Trust zones and authorization

```mermaid
flowchart LR
  subgraph Z0["Z0 Native core (trusted)"]
    Router["Command router: authorizes by CallerContext"]
  end
  subgraph Z1["Z1 Browser chrome + overlays (trusted UI, bundled assets, strict CSP)"]
  end
  subgraph Z2["Z2 Internal pages vietbrowser:// (privileged, per-page grants)"]
  end
  subgraph Z3["Z3 Web content (untrusted) - separate env, no bridge"]
  end
  subgraph Z4["Z4 External services: SmartScreen (Windows), search provider"]
  end
  Z1 -- "Tauri IPC / per-view engine channel" --> Router
  Z2 -- "per-view engine channel (source checked)" --> Router
  Z3 -. "engine events only (no script channel)" .-> Router
  Z3 -- "HTTPS" --> Z4
```

- `CallerContext { zone, window_id, page: Option<InternalPage> }` is derived from **which view delivered the message** (Tauri webview label, internal view id, overlay view id), never from payload fields.
- Grant matrix (foundation, unchanged):

| Namespace | Z1 chrome | Z1 overlay | Z2 settings | Z2 history | Z2 new-tab | Z3 content |
|---|---|---|---|---|---|---|
| `window.*`, `tab.*`, `nav.*`, `layout.*` | yes | `tab.activate` only | no | `nav.open` only | `nav.open` only | never |
| `omnibox.*` | yes | yes | no | no | yes | never |
| `history.query/delete` | no | no | no | yes | `history.top` only | never |
| `settings.get` | yes | no | yes | no | yes (read subset) | never |
| `settings.set` | no | no | yes | no | no | never |
| `browsingData.clear` | no | no | yes | yes | no | never |

- Isolation mechanisms per engine:

| Control | WebView2 (Windows) | WebKitGTK (Linux) |
|---|---|---|
| Content has no bridge | No `AddHostObjectToScript`, no `AddScriptToExecuteOnDocumentCreated` from untrusted sources, `WebMessageReceived` not subscribed, `IsWebMessageEnabled` false [K] | Content views get a user content manager with no script message handlers and no user scripts; Tauri's scripts live only in the chrome view [K] |
| Separate environments | Separate user data folders (`Shell\`, `Profiles\Default\Engine\`) | Separate `WebKitWebContext` with separate website data manager directories |
| Internal scheme only in the chrome environment | `vietbrowser://` registered in the chrome environment; content `NavigationStarting`, `NewWindowRequested`, `FrameNavigationStarting` cancel internal targets | `vietbrowser://` registered only on the chrome context; content `decide-policy` cancels internal, `ipc:` and `tauri:` targets [K] |
| Internal page and overlay channel | `WebMessageReceived` on internal and overlay views only | Script message handler registered only on internal and overlay views |
| Developer protocol | In-process CDP behind an allowlist (D9) | Not used; inspector disabled outside the `e2e` build |

- Chrome webview: assets via Tauri's bundled protocol; CSP `default-src 'self'; script-src 'self'; object-src 'none'; frame-src 'none'; connect-src ipc: http://ipc.localhost`; navigation handler cancels anything not bundled. Frontend lint forbids `innerHTML`/`{@html}`. L1 confirms the CSP and IPC origins on Linux; W-gates on Windows.
- Forbidden engine configuration (every build except the `e2e` test build):
  - Common: remote debugging or inspector endpoints, disabled web security, disabled renderer sandbox, disabled site isolation where the engine provides it, ignored certificate errors, extensions enabled (until the extensions change).
  - WebView2: `--remote-debugging-port`, `--remote-debugging-pipe`, `--disable-web-security`, `--no-sandbox`, `--disable-site-isolation-trials`, `--allow-running-insecure-content`, `--ignore-certificate-errors`, `AreBrowserExtensionsEnabled=true`.
  - WebKitGTK [K]: sandbox disabled (API or `WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS`), `WEBKIT_INSPECTOR_SERVER` / `WEBKIT_INSPECTOR_HTTP_SERVER`, `enable-developer-extras` on content views, `allow-file-access-from-file-urls`, `allow-universal-access-from-file-urls`, the ignore-TLS-errors policy, and `enable-write-console-messages-to-stdout` (it would copy page content into logs).
  - Enforced by: (1) a build-time scan of each adapter's engine configuration constants; (2) a startup scrub of engine-related environment variables, with a security event; (3) a release-verification probe per platform for debugging and inspector endpoints. The `e2e` cargo feature is excluded from release artifacts.

### D6. Threading and event flow

- **Browser thread** (Tauri main/UI thread; on Linux the GTK main thread, which WebKitGTK objects require [K]): engine host, `BrowserState`, command router, reducers. No locks around browser state.
- **IO actor thread**: owns SQLite connections; receives typed requests over a channel; replies via oneshot. Batches history writes (flush every 1 s or 50 visits, and on shutdown) - meets "≤ 2 s loss" in browsing-history.
- Core publishes **state deltas** per window to the chrome UI; the UI never derives truth on its own.

```mermaid
sequenceDiagram
  actor U as User
  participant UI as Chrome UI (Z1)
  participant R as Command router (Z0)
  participant O as vb-omnibox
  participant E as Engine host
  participant W as Content view (Z3)
  participant S as IO actor
  U->>UI: types "vnexpress.net" + Enter
  UI->>R: omnibox.submit {v:1, windowId, tabId, text}
  R->>R: authorize(Z1, omnibox.submit), validate schema
  R->>O: classify(text)
  O-->>R: Url(https://vnexpress.net/)
  R->>E: navigate(view, url, Typed)
  E->>W: Navigate
  W-->>E: NavigationStarting / Committed
  E-->>R: EngineEvent::NavigationCommitted
  R->>S: history.record_visit(url, Typed)
  R-->>UI: event tab.updated {url, loading:true, security}
  W-->>E: NavigationCompleted(Ok)
  E-->>R: EngineEvent::NavigationCompleted
  R-->>UI: event tab.updated {loading:false, title, favicon}
```

### D7. Command and event protocol (v1)

Envelope (JSON, serde-typed in Rust; TypeScript types generated with `ts-rs` and checked into `ui/src/protocol/` - the local check, and later CI, fail on drift). The chrome view uses Tauri IPC on both platforms; overlays use Tauri IPC on Windows and the per-view engine channel on Linux, with the same envelope and `CallerContext` rules.

```jsonc
// command (UI -> core)
{ "v": 1, "id": "c-184", "type": "tab.close", "payload": { "windowId": 1, "tabId": 7 } }
// response
{ "v": 1, "id": "c-184", "ok": true, "result": null }
{ "v": 1, "id": "c-184", "ok": false, "error": { "code": "VALIDATION", "message": "tabId required", "field": "tabId" } }
// event (core -> UI), pushed on Tauri event "vb://event" scoped to the window
{ "v": 1, "type": "tab.updated", "windowId": 1, "seq": 9123, "payload": { "tabId": 7, "title": "…", "loading": false } }
```

Error codes: `VALIDATION`, `UNAUTHORIZED`, `UNSUPPORTED_VERSION`, `NOT_FOUND`, `ENGINE`, `STORAGE`, `CONFLICT`. Events carry a per-window monotonically increasing `seq`; on a gap the UI requests `window.snapshot`.

| Commands (foundation) | Events |
|---|---|
| `window.new`, `window.close`, `window.snapshot` | `window.snapshot`, `window.closing` |
| `tab.create{afterTabId?, url?}`, `tab.close`, `tab.activate`, `tab.move{tabId,toIndex}`, `tab.reopenClosed` | `tab.created`, `tab.updated` (partial), `tab.closed`, `tab.moved`, `tab.activated` |
| `nav.open{tabId?, url, disposition}`, `nav.back`, `nav.forward`, `nav.reload{bypassCache}`, `nav.stop`, `nav.home` | `nav.progress`, `nav.error`, `security.state`, `permission.blocked`, `popup.blocked` |
| `omnibox.query{tabId,text,cursor}`, `omnibox.submit{tabId,text,disposition}`, `omnibox.removeSuggestion` | `omnibox.suggestions{queryId, items}` (stale `queryId`s are ignored) |
| `layout.setContentInsets`, `fullscreen.exit` | `fullscreen.changed` |
| `dialog.respond{dialogId, accept, text?}`, `interstitial.respond`, `externalScheme.respond` | `dialog.show`, `interstitial.show`, `externalScheme.prompt` |
| `history.query{text?, before?, limit}`, `history.delete{ids|host|range}`, `history.top` | `history.changed` |
| `settings.get{keys}`, `settings.set{key,value}`, `settings.reset{section}` | `settings.changed{key,value}` |
| `browsingData.clear{kinds, range}` | `browsingData.cleared` |

Versioning: additive fields are minor and allowed in v1; removing/renaming fields or changing semantics requires v2 with the core accepting v1 for one release.

### D8. Data model and storage

Per-platform locations, resolved by one platform module (tests use temporary directories):

```
Windows: %LOCALAPPDATA%\VietBrowser\
  Shell\                 chrome-environment user data folder
  Profiles\Default\
    Engine\              content-environment user data folder (cookies, cache, engine state)
    history.sqlite
    prefs.sqlite
  Logs\diagnostics-*.log (rotated, 5 x 5 MB)

Linux:   $XDG_DATA_HOME/vietbrowser/            (default ~/.local/share/vietbrowser/)
  Shell/                 chrome-context website data
  Profiles/Default/
    Engine/              content-context website data
    history.sqlite
    prefs.sqlite
         $XDG_CACHE_HOME/vietbrowser/           engine caches (chrome and content separated)
         $XDG_STATE_HOME/vietbrowser/logs/      diagnostics-*.log (rotated, 5 x 5 MB)
```

Browser state (in memory): `Window { id, tabs: Vec<TabId>, active, bounds }`, `Tab { id, window, kind: Web{view}|Internal{page}, url, title, favicon, load: Idle|Loading|Failed(ErrorClass)|Crashed, can_back, can_forward, security: SecurityState, blocked: Vec<BlockedPermission>, omnibox_draft: Option<String>, opener: Option<TabId> }`, `ClosedTab { url, title, window, index, kind }` ring buffer (25).

History schema (v1):

```sql
PRAGMA journal_mode=WAL; PRAGMA secure_delete=ON; PRAGMA foreign_keys=ON;
CREATE TABLE urls (
  id INTEGER PRIMARY KEY, url TEXT NOT NULL UNIQUE, title TEXT NOT NULL DEFAULT '',
  visit_count INTEGER NOT NULL DEFAULT 0, typed_count INTEGER NOT NULL DEFAULT 0,
  last_visit_ms INTEGER NOT NULL);
CREATE TABLE visits (
  id INTEGER PRIMARY KEY, url_id INTEGER NOT NULL REFERENCES urls(id) ON DELETE CASCADE,
  visit_ms INTEGER NOT NULL, transition INTEGER NOT NULL);   -- typed|link|reload|form|redirect|other
CREATE INDEX visits_time ON visits(visit_ms);
CREATE VIRTUAL TABLE urls_fts USING fts5(title_f, url_f, tokenize='unicode61 remove_diacritics 0');
-- rowid = urls.id; maintained in the same transaction as urls; schema_version in user_version
```

- **Vietnamese folding** (`fold()`): NFC normalize -> NFD -> drop combining marks (U+0300-U+036F) -> map `đ/Đ` to `d` -> lowercase. Applied to indexed `title_f`/`url_f` and to queries. `remove_diacritics` is not relied on because it does not fold `đ`.
- **Query building**: user text -> `fold()` -> split on whitespace -> each token emitted as a quoted FTS5 string with prefix `*` and joined with AND; user text is never passed as FTS syntax (spec: "query syntax is not interpreted").
- **Deletion**: delete from `urls` (cascade visits) and `urls_fts` in one transaction; periodic `INSERT INTO urls_fts(urls_fts) VALUES('optimize')` and `secure_delete` reduce residue.
- **Ranking** (suggestions): frecency = Σ over last 10 visits of transition weight x recency bucket weight; typed host matches boosted; prefix match on host beats title match.
- **Migrations**: forward-only numbered SQL files, run at startup in a transaction; failure -> keep backup, open fresh DB, notify (spec).
- **Prefs**: `prefs(key TEXT PRIMARY KEY, value_json TEXT NOT NULL, updated_ms INTEGER)`; schema (key, type, default, validator, sensitivity, restart_required, platform availability) declared in Rust; unknown keys preserved.
- SQLite is bundled with the Rust binding (not the system library) so that FTS5 and behavior are identical on every platform [A, confirmed in Group 0].

### D9. Developer protocol usage

- **Windows:** only `vb-engine-webview2` calls CDP, through an allowlist of domains/methods (initially `Security.enable`, `Security.visibleSecurityStateChanged`, `Network.getCertificate` - subject to W4). No CDP method name is accepted from any IPC payload. Order-dependent calls are awaited sequentially (C3).
- **Linux:** no developer protocol is used. Security state and certificates come from the WebKitGTK API (C14). The remote inspector is forbidden (D5).
- The trust-boundaries requirement "in-process protocol access is core-only" holds on both platforms.

### D10. Internationalization

Project Fluent catalogs (`locales/vi/*.ftl`, `locales/en/*.ftl`) shared by Rust (native dialogs, error pages) and the UI. The local check (later CI) checks key parity and scans UI sources for raw user-visible literals. All text inputs to search/storage pass through NFC normalization. Engine languages follow the UI language: WebView2 `Language` on Windows [K]; the context's preferred languages on Linux [V]. Initial language: the Windows display-language list on Windows; on Linux, the locale order from `LANGUAGE`, `LC_ALL`, `LC_MESSAGES`, `LANG` [K]. Vietnamese input methods: Windows IMEs (deferred validation); IBus or Fcitx with Unikey on Linux (`ibus-unikey` is packaged for 22.04 [V]).

### D11. Frontend

TypeScript (strict) + Vite + Svelte 5 for the chrome UI, overlays, and internal pages. Chosen for small runtime and fast start-up; replaceable without spec change. Rules: no `innerHTML`/`{@html}`, no remote assets, all strings via the i18n layer, components must have accessible names (axe-core in the local check). The chrome UI runs inside WebView2 on Windows and WebKitGTK on Linux. UI component and page tests therefore run against a mock protocol server in both a Chromium and a WebKit browser engine on Linux (Playwright). They count as L2 evidence (D12).

### D12. Requirement-to-test traceability with per-platform evidence

- **Requirement key:** `<capability>/<requirement-slug>` and **scenario key:** `<capability>/<requirement-slug>#<scenario-slug>` (slugs are kebab-case of the headers, e.g. `tab-management/close-tab#close-rightmost-active-tab`).
- Tests declare coverage with a structured comment on the line above the test: `// covers: tab-management/close-tab#close-rightmost-active-tab` (Rust) or `// covers: ...` (TS). The test's location determines its level (configured in `tools/trace`).
- Test levels and evidence classes:

| Level | Scope | Runs on | Evidence class |
|---|---|---|---|
| L1 unit | Pure crates | Any OS (Linux now) | platform-independent |
| L2 behavior/contract | Core + `vb-engine-sim`; conformance suite on the simulator; UI components and pages on the mock protocol (Chromium + WebKit) | Any OS (Linux now) | simulated |
| L3-linux | `vb-engine-webkitgtk` integration with real WebKitGTK, under Xvfb | Linux now | real engine, Linux |
| L4-linux | Built app end to end under Xvfb (`tauri-driver` + WebKitWebDriver, `e2e` harness) | Linux now | real app, Linux |
| M-linux | Manual procedures (Orca/AT-SPI, IBus Telex) | Linux now | manual, Linux |
| L3-win / L4-win / M-win | Real WebView2 / built app / Narrator, high contrast, 200 % text, Windows Telex | Windows, deferred | real engine/app/manual, Windows |
| L1/L2-mac | Portability of platform-independent crates | macOS, deferred | platform-independent |
| CI | The same commands on a hosted matrix | deferred | CI |

- Every scenario has a **validation scope** in `docs/quality/validation-scope.md`: `platform-independent`, `engine-dependent` (the default), or `windows-only`. `tools/trace` reads scenarios from `openspec show <change-or-spec> --json`, scans `covers:` tags and recorded local results, and writes `docs/quality/traceability.md`. That file lists each scenario's tests by level and its status per platform: `verified`, `simulated-only`, `deferred`, or `missing`.
- Rules: an `engine-dependent` scenario is `verified` on a platform only with L3/L4/manual evidence from that platform. `windows-only` scenarios stay `deferred` until Windows evidence exists. During development `cargo xtask check` runs `tools/trace` in report mode. `cargo xtask trace --strict` (used for acceptance) fails when a scenario has neither an automated test nor a manual procedure in `docs/quality/manual-tests.md`. Neither mode reports `simulated-only` or `deferred` as `verified`.

### D13. Development conventions (Linux-first)

- **Workspace:** `crates/{vb-app, vb-core, vb-engine, vb-engine-webview2, vb-engine-webkitgtk, vb-engine-sim, vb-omnibox, vb-storage, vb-security, vb-i18n, vb-protocol}`, `xtask/`, `ui/`, `locales/`, `tools/`, `scripts/`, `docs/`; throwaway prototypes in `spikes/` are excluded from the workspace.
- **Platform gating:** `vb-engine-webview2` is `cfg(windows)` and `vb-engine-webkitgtk` is `cfg(target_os = "linux")`. Every other crate must build and pass L1/L2 on Linux now, and on Windows and macOS when they are available (deferred).
- **Toolchains:** Rust stable pinned in `rust-toolchain.toml` (edition 2024, so ≥ 1.85) with `rustfmt` and `clippy`; nightly only for `cargo-fuzz`. Node.js 26 (installed 26.14) pinned via `.nvmrc` and `engines`; `npm ci` with a committed lockfile. Cargo tools (`cargo-deny`, `tauri-cli` 2.x, `cargo-fuzz`) pinned by version in the setup script.
- **System dependencies:** `scripts/setup-ubuntu.sh` (idempotent) installs the Tauri prerequisites (C13), `webkit2gtk-driver`, `xvfb`, `dbus-x11`, `at-spi2-core`, `sqlite3`, and `ibus`/`ibus-unikey` for manual IME tests, plus Playwright's browser dependencies.
- **One local gate:** `cargo xtask check` runs fmt, `clippy -D warnings`, `cargo deny check`, L1/L2 tests, UI lint/typecheck/test/build, protocol drift, localization parity, the forbidden-configuration scan, and `tools/trace`. `cargo xtask test --level l3-linux|l4-linux` runs the headful levels under Xvfb with a D-Bus session. `cargo xtask doctor` reports tool versions and missing system packages. A level that cannot run on the current machine prints `DEFERRED` and is never reported as passed. A task is marked complete only after `cargo xtask check` and its own verification pass.
- **Reproducibility:** `tools/devenv/Dockerfile` (based on `ubuntu:22.04`) runs the setup script and `cargo xtask check` from a clean image. L3/L4-linux run on the host or in the dev container through `cargo xtask devenv run`, which relaxes only the container (seccomp, AppArmor and procfs masking) so that the engine sandbox can create its unprivileged user namespaces (C19); the browser's own sandbox stays on. Until the host packages are installed (task 0.2), every gate runs in the container, and evidence records the environment.
- **Version control:** local Git at the repository root, where `openspec/` and `docs/` already live. `.gitignore` excludes the unrelated local directories `old/`, `models/` and `envs/`, plus build outputs and secrets. Each task group is a branch, with Conventional Commits. A remote and hosted CI come later (gate C1, Group 7); CI will run the same `xtask` commands.
- Rust stable, `rustfmt`, `clippy -D warnings`, `cargo-deny` (advisories, licenses: no GPL-family in shipped binaries), `#![forbid(unsafe_code)]` outside platform crates; every `unsafe` block has a `// SAFETY:` comment.
- **Development on other hosts:** macOS can develop core and UI with the simulated engine; the chrome UI can be developed in a plain browser against the mock protocol server.
- Architecture decisions change only through an OpenSpec change that updates this design. Task status tags in `tasks.md` and gate statuses in the feasibility report are updated together.

### D14. Security threat model

Assets: user browsing history and cookies; integrity of browser UI (address/security indicators); native capabilities (file system, process launch, settings); future Store tokens and payments (not present yet).

| STRIDE | Threat | Entry point | Mitigation | Spec |
|---|---|---|---|---|
| Elevation | Web page invokes native commands | Content view | No bridge in content env; zone from delivering view; grant matrix | trust-boundaries |
| Elevation | Content navigates/frames `vietbrowser://` | Navigation, iframes, popups | Scheme registered only in chrome env; navigation handlers cancel | trust-boundaries |
| Spoofing | Fake address bar / security state | Pending navigations, fullscreen, titles | Show committed URL only; fullscreen notice; text-only titles; IDN display policy | omnibox, connection-security, browser-shell |
| Spoofing | Lookalike browser dialogs | `alert`, external scheme prompts | Browser-owned dialogs naming origin, tab-scoped | navigation |
| Tampering | Malformed/hostile IPC from compromised chrome | Command router | Schema validation, no partial apply, fuzz tests | trust-boundaries |
| Tampering | XSS in chrome via page-controlled strings | Titles, URLs, favicons | Strict CSP, no `innerHTML`, lint rule | trust-boundaries |
| Info disclosure | Remote debugging/inspector exposes all tabs | Engine args, environment variables | Forbidden-config build check, startup scrub, runtime probe | trust-boundaries |
| Info disclosure | Logs leak URLs/content | Diagnostics, engine console output | Host-only redaction, no payloads, console-to-stdout forbidden | browser-shell, trust-boundaries |
| Info disclosure | Deleted history recoverable | SQLite/FTS residue | Transactional delete, `secure_delete`, FTS optimize | browsing-history |
| Info disclosure | Silent permission grants | Engine default prompts or defaults | Deny-by-default, every request type handled explicitly, prompts suppressed | site-permissions |
| Repudiation | Unknown security failures | All | Security event log (local) | trust-boundaries |
| DoS | Renderer hang/crash kills browser | Content | Process isolation; tab failure page; environment recovery with limit | engine-host |
| DoS | Popup/dialog spam | `window.open`, dialogs | Gesture requirement; tab-scoped dialogs | tab-management, navigation |
| Elevation | Launching local apps via schemes | External protocols | Confirmation + gesture + blocklist | navigation |
| Spoofing | Phishing/malware | Web | SmartScreen on by default on Windows; honest "unavailable" state on Linux | safe-browsing |
| Elevation | Renderer sandbox unavailable (no user namespaces, restricted containers, CPU emulation such as Rosetta or QEMU, which cannot install the sandbox's seccomp filter) | Linux runtime environment | Sandbox-off is forbidden outside `e2e`: the engine fails to start instead of running unsandboxed; L5 verifies the sandbox is active | trust-boundaries |
| Elevation | Weaker renderer isolation on the Linux development engine (C20) | Cross-site iframes | Linux is not a release platform; gap recorded (D18) | trust-boundaries |
| Tampering | Outdated distribution engine | Linux packages | Startup minimum-version check; Ubuntu security updates; engine version in every test report | engine-host |
| Tampering | Supply chain (crates/npm) | Build | `cargo-deny`, lockfiles, `npm ci`, pinned tool versions, pinned actions (when CI exists) | design D13 |
| Process | Simulated or mocked results mistaken for real-engine evidence | Test reporting | Evidence classes and per-platform trace statuses (D12) | engine-host |

### D15. Incremental validation gates (replaces the single go/no-go spike)

**Gate model**

- Each gate has an ID, a question, a pass criterion, a criticality (`security-critical`, `architecture-critical`, `spec-affecting`, `informational`), the components it unblocks, and a fallback.
- A gate's status is `PENDING`, `PASSED`, `FAILED` or `DEFERRED`. It is recorded with evidence (commands, logs, screenshots, engine and tool versions) in `docs/architecture/feasibility-report.md`. Only `PASSED` unblocks tasks. `DEFERRED` means the required infrastructure is unavailable, and a deferred gate is never reported as passed.
- Blocking rules:
  1. A task lists the gates it needs and is `BLOCKED` until they are `PASSED`.
  2. A `FAILED` security- or architecture-critical gate keeps the components it covers blocked until an update-change revises the design for them. Unrelated groups continue.
  3. A `FAILED` spec-affecting gate requires an update-change for the affected requirement and platform before its tasks continue.
  4. Informational gates never block; they inform targets and product risks.
  5. Platform-independent work (Groups 2-4) needs no feasibility gate, only the development gate G0.
- **G0 (development environment):** the setup script, pinned toolchains, and `cargo xtask check` pass on the host and in the clean container (AC9).

**Linux feasibility matrix** (run now; throwaway prototype in `spikes/linux-webkitgtk-host/`; probe pages and test servers may be promoted to test fixtures):

| ID | Question | Pass criterion | Criticality | Unblocks | If it fails |
|---|---|---|---|---|---|
| L1 | Tauri 2 shell on Ubuntu 22.04 | App builds and runs under Xvfb; chrome loads bundled assets; CSP enforced; chrome navigation to a remote URL cancelled; IPC round trip works | architecture | Linux shell tasks | Linux shell B-L (D1) |
| L2 | Content hosting in the Tauri window | Raw WebKitWebView in a separate context sized to the content rectangle; resize; scale 1 and 2; focus moves in and out; Ctrl+T and Ctrl+L handled while the page captures all keys | architecture | content hosting, shortcuts | B-L, then C-L evaluation |
| L3 | Overlays above content | Overlay view placement, focus and dismissal; Vietnamese IBus composition in an overlay-backed omnibox; AT-SPI exposes overlay item names | architecture | overlay UI | Popover-hosted view; otherwise spec amendment of the overlay layout |
| L4 | Content isolation | Probe page finds no application globals or message handlers; `ipc:`, `tauri:` and `vietbrowser:` targets unreachable by navigation, iframe, popup and fetch; storage not shared with the chrome context | security | every Linux task that loads web content | Block; redesign isolation |
| L5 | Engine hardening | Sandbox active for content web processes (process namespaces checked); inspector variables scrubbed and no inspector listening; forbidden settings off; TLS errors enforced; renderer-isolation behavior recorded | security | same as L4 | Block; redesign, or a recorded Linux limitation decision |
| L6 | Permission denial | Every permission request type the engine reports is denied explicitly; no engine UI appears; camera, microphone, geolocation and notifications return the standard denied result; unsupported kinds recorded | security | permission tasks; Linux acceptance | Block permission tasks; spec amendment if a kind cannot be denied in the standard way |
| L7 | New windows | A new-window request yields a related view shown as a tab; opener `postMessage` works; the user-gesture flag is available | architecture | popup tasks | Spec amendment for Linux popups |
| L8 | Failure recovery | Web-process termination is reported with a reason; unresponsiveness is detected; network-process failure recovers; recovery time recorded | architecture | recovery tasks | Adapter redesign or spec amendment |
| L9 | Engine UX hooks | Asynchronous browser-owned script dialogs including before-unload; external schemes intercepted with gesture information; downloads saved without auto-open; fullscreen enter/leave; mixed-content detection | spec-affecting | dialogs, external protocols, downloads, fullscreen, indicator downgrade | Update-change for the Linux scope |
| L10 | Certificates | Subject, issuer, validity and SHA-256 fingerprint from the main resource's certificate; TLS error signal for top-level loads; per-host session allowance; subresource errors blocked; HSTS detectability recorded | spec-affecting | connection-security Linux tasks | "Details unavailable" path; HSTS rule revised for Linux through an update-change |
| L11 | Headless automation | `tauri-driver` + WebKitWebDriver drive the chrome UI under Xvfb; the `e2e` harness drives content views; a smoke suite passes 20 consecutive runs | architecture (test level) | all L4-linux verification | L4 through the `e2e` harness only |
| L12 | Linux performance baseline | Cold start, new tab, 10-page memory and recovery time recorded against GNOME Web (same engine) on the host | informational | none | - |
| L13 | Google sign-in | Outcome of signing in at `accounts.google.com` in the Linux content context with the default user agent, without spoofing | informational | none (product-risk input) | Record; W6 remains the product decision point |
| L14 | Reputation service on Linux | Confirms no integrated reputation service is available to the Linux adapter | spec-affecting | safe-browsing Linux behavior (already specified) | - |

**Windows gates** (`DEFERRED` until a Windows 10/11 machine or VM is available; pass criteria unchanged from revision 1):

| ID | Question (revision 1 ID) | Pass criterion | Criticality | If it fails |
|---|---|---|---|---|
| W1 | Content-host child window over the Tauri chrome webview: resize, DPI, focus, `AcceleratorKeyPressed` (S1) | All behave on Win10 + Win11, 100%/150%/200% DPI | architecture | B-W (pure Win32 shell) |
| W2 | Owned popup overlays: placement, focus, IME, dismissal, Narrator (S2) | Omnibox dropdown fully usable over content | architecture | CompositionController spike |
| W3 | Content env exposes no host objects, Tauri IPC, or message channel (S3) | Probe page finds nothing; no handler invoked | security | Block Windows adapter; redesign isolation |
| W4 | Certificate details via CDP; `ServerCertificateErrorDetected`; HSTS detectability (S4) | Subject/issuer/validity/fingerprint obtainable; HSTS known or not | spec-affecting | "Details unavailable"; HSTS rule revised |
| W5 | SmartScreen interstitial behavior, language, subframes, back-to-safety (S5) | Meets safe-browsing spec or gap list recorded | spec-affecting | Spec amendment or custom interstitial |
| W6 | Google account sign-in in the content env (S6) | Recorded outcome (pass/fail, UA used) | informational | **Escalate product risk**; does not block the foundation |
| W7 | `PermissionRequested` deny + suppress engine prompt for all kinds (S7) | No engine prompt appears | security | Block Windows adapter |
| W8 | `NewWindowRequested` -> new tab with opener preserved (S8) | OAuth-style popup `postMessage` works | architecture | Block Windows popups |
| W9 | Renderer and browser-process failure kinds, recovery (S9) | Recovery path works | architecture | Block Windows recovery |
| W10 | Baseline vs Edge on the reference machine: cold start, new tab, memory (10 tabs) (S10) | Numbers recorded | informational | Inform targets |
| W11 | Script dialogs, before-unload, external scheme events customizable (S11) | Browser-owned UI possible | spec-affecting | Spec amendment |
| W12 | Windows 11 ARM64 runs the app (S12, ARM64 part) | App runs; L4-win smoke passes | architecture | ARM64 release deferred |

- **Windows adapter go rule (unchanged):** W1 (or the W2 fallback), W3, W7, W8 and W9 pass. A Windows failure blocks the Windows adapter and Windows release acceptance only.
- **M1 (macOS, `DEFERRED`):** platform-independent crates build and pass L1/L2 on macOS (S12, macOS part). A failure documents macOS as an unsupported development host; it blocks nothing else.
- **C1 (hosted CI, `DEFERRED`):** a remote repository with hosted CI runs `cargo xtask check` on Linux, Windows and macOS, L3/L4-win on Windows, and the Windows ARM64 build check, with pinned action versions.

### D16. Measurable acceptance criteria for this change

| ID | Criterion | Measurement | Platform / now |
|---|---|---|---|
| AC1-L | Linux feasibility report with L1-L14 recorded; L1, L2, L4, L5, L6 and L11 passed, or the affected components re-planned through an update-change; Linux adapter decision recorded | `docs/architecture/feasibility-report.md` reviewed | Linux, now |
| AC1-W | Windows gates W1-W12 recorded with a WebView2 go decision | Same report, Windows section reviewed | Windows, deferred (release-binding) |
| AC2 | 100% of scenarios traced to an automated test or a documented manual procedure, with per-platform status; no `simulated-only` or `deferred` scenario reported as `verified` | `cargo xtask trace --strict` (report mode in `cargo xtask check`) | Linux now; final with Windows |
| AC3-L | L1, L2, L3-linux and L4-linux pass on Ubuntu 22.04 | `cargo xtask test --all-linux` | Linux, now |
| AC3-W | L1-L4 pass on Windows x64 | Windows run / CI | Windows, deferred (release-binding) |
| AC3-M | L1/L2 pass on macOS | macOS run / CI | macOS, deferred |
| AC4 | Zero findings in IPC fuzzing (≥ 1,000,000 generated commands, no panic, no state change on invalid input) | `cargo xtask fuzz` | Linux, now |
| AC5-L | Forbidden-configuration scan passes for both adapters; a Linux build exposes no inspector or debugging endpoint | `cargo xtask release-verify` | Linux, now |
| AC5-W | Windows release build: no forbidden switch, no debug endpoint | release-verify on Windows | Windows, deferred (release-binding) |
| AC6 | Zero critical/serious automated accessibility violations (chrome and internal pages, on the mock protocol in Chromium and WebKit, and in the Linux app); Windows UI Automation/Narrator manual procedures pass | axe in `cargo xtask check` and L4-linux; manual checklist | Automated: Linux now; Windows manual deferred |
| AC7 | Localization catalog parity 100%, zero raw literals | localization check | Linux, now |
| AC8-L | Linux baseline (L12) and 100k-entry omnibox/history benchmarks recorded on the host (informational) | `cargo xtask perf` | Linux, now |
| AC8-W | Windows baseline recorded; provisional gates [P]: cold start median ≤ 1.2x Edge, new-tab first paint ≤ 1.2x Edge, private working set for 10 reference pages ≤ 1.2x Edge, omnibox suggestions p95 ≤ 50 ms and history search p95 ≤ 200 ms at 100k entries, content-env recovery ≤ 5 s; gates become binding only after review of the baseline | perf job (20 runs, median/p95) on the reference machine | Windows, deferred (release-binding) |
| AC9 | Reproducible environment: a clean `ubuntu:22.04` container runs the setup script and `cargo xtask check` successfully | `tools/devenv` container run | Linux, now |

- **M1-L (Linux foundation):** AC1-L, AC2 (Linux statuses), AC3-L, AC4, AC5-L, AC6 (automated), AC7, AC8-L, AC9.
- **M1-W (Windows foundation, release-binding):** AC1-W, AC3-W, AC3-M, AC5-W, AC6 (Windows manual), AC8-W, and gate C1.
- The change is archived only after M1-L and M1-W are met. If Windows infrastructure is still unavailable when M1-L is met, the owner may decide, through an update-change, to move the deferred Windows/macOS work into a follow-up change.

### D17. Validation scope by capability

| Capability | Platform-independent (L1/L2, Linux now) | Real engine on Linux (L3/L4/M-linux, now) | Windows-only (deferred) |
|---|---|---|---|
| trust-boundaries | Protocol validation, grant matrix, URL/scheme policy, fuzzing, log redaction, forbidden-config scan | No-bridge probe, chrome isolation, separate environments, internal scheme, inspector probe | WebView2 probes (W3), release debug-port probe |
| engine-host | Simulated behavior, normalization, late events, conformance on the simulator | WebKitGTK conformance, environments, recovery, minimum version | WebView2 runtime detection and missing-runtime dialog, Windows recovery |
| browser-shell | Window model, shortcut table, redaction, markers API | Layout, overlays, single instance, shortcuts, fullscreen, shutdown, markers | Child HWND at 150% DPI, Windows conventions |
| tab-management | Reducers, activation rule, ring buffer, popup policy | Tab strip, new windows with opener, before-unload, 50-tab run (informational) | 50-tab budget on the reference machine |
| navigation | Commands and button state, scheme policy, error classification | Real navigation, error pages, external protocols, dialogs, downloads | `ms-msdt:` and Windows protocol handlers |
| omnibox | Classification, search URLs, suggestions, benchmarks | Display, keyboard, no network leak | - |
| browsing-history | Storage, folding, search, deletion, corruption | Visit recording, crash durability, history page, clearing cookies | - |
| browser-settings | Schema, validation, persistence, resilience | Settings page, confirmation flow | SmartScreen toggle and its confirmation |
| connection-security | State derivation, HTTPS-first and bypass policy | Indicator, certificate popover, interstitial, HTTPS-first | WebView2 certificate details via CDP (W4) |
| safe-browsing | Setting availability logic | "Protection unavailable" behavior | SmartScreen scenarios (W5) |
| site-permissions | Deny policy, origin scoping, indicator lifecycle | Real denial without prompts (L6) | W7 |
| localization | Catalogs, parity, NFC/folding, formatting | First-run language from the Linux locale, `Accept-Language`, IBus Telex (M-linux) | Windows display language, Windows Telex (M-win) |
| accessibility | axe on the mock protocol (Chromium + WebKit) | F6 and tab-strip keyboard in the app; AT-SPI/Orca (M-linux) | UI Automation/Narrator, high contrast, 200% text (M-win) |

### D18. Requirements Linux cannot satisfy under the revised architecture

| Requirement / scenarios | Why | Handling |
|---|---|---|
| safe-browsing: reputation checking by default, warning page, setting change, privacy disclosure | No reputation service in WebKitGTK; Google Safe Browsing is non-commercial only and Web Risk is a paid service outside this change (C15) | Linux shows "protection unavailable" (safe-browsing: platforms without a reputation service). SmartScreen scenarios are `windows-only` and deferred. Linux is not a release platform |
| browser-settings: SmartScreen enablement, confirmation when disabling it | Same | `windows-only`; the toggle is not offered on Linux |
| engine-host: runtime missing | The engine is a package dependency on Linux | Not applicable on Linux (spec text); the minimum-version check applies |
| accessibility: UI Automation, Narrator, Windows high contrast, Windows text size 200% | Windows APIs and tools | AT-SPI/Orca procedures give supplementary Linux evidence (M-linux); the Windows scenarios stay release-binding and deferred (M-win) |
| localization: Windows display language, Windows input methods | Windows-only | Linux locale and IBus covered; Windows deferred |
| trust-boundaries: "SHALL NOT disable site isolation" parity | WebKitGTK isolation differs (C20) | Behavior recorded in L5; Linux builds are not release builds; Windows unchanged |
| browser-shell: 150% DPI behavior | Fractional scaling is a Windows (W1) concern; GTK 3 on X11 uses integer scales [K] | Linux tests scales 1 and 2 |
| AC8 performance relative to Edge | Edge and WebView2 unavailable | Linux informational baseline; Windows binding gates deferred |
| Google sign-in viability (product risk) | Different engine | L13 informational; W6 remains the decision point |
| connection-security: HSTS host scenario | HSTS status may not be observable through the WebKitGTK API [A] | Depends on L10; if unobservable, an update-change defines the Linux rule. The Windows rule is unchanged |

## Risks / Trade-offs

- [The Linux engine (WebKit) differs from the Windows release engine (Chromium), so green on Linux does not mean green on Windows] -> evidence classes and per-platform statuses (D12); Windows gates and AC3-W are release-binding; both adapters run the same conformance suite.
- [Two real adapters raise maintenance cost for one developer] -> thin adapters behind one interface and one conformance suite; Windows adapter work starts only when Windows infrastructure exists.
- [Deferred Windows validation may reveal architecture problems late (W1-W3)] -> Windows specifics are confined to `vb-engine-webview2` and `vb-app` glue; the B-W fallback keeps every other crate; obtaining Windows infrastructure early is the top open question.
- [Tauri's GTK container may resist reparenting or overlays on Linux] -> L2/L3; B-L fallback.
- [The WebKitGTK sandbox needs unprivileged user namespaces and may fail in containers] -> L3/L4-linux run on the host; the container covers build, lint and L1/L2; sandbox-off is forbidden outside `e2e`.
- [Headless rendering under Xvfb can be slow or flaky] -> L11 stability criterion; security tests are never retried to green.
- [Ubuntu security updates change the WebKitGTK version underneath us] -> minimum-version check at startup; engine version recorded in every test report.
- [Experimental CDP domains for certificate details may change on Windows] -> allowlist + spec-defined "details unavailable" state.
- [Google may block sign-in inside VietBrowser on either engine] -> L13 and W6; escalate before any marketing commitment; no workaround that violates Google policy.
- [Environment options are one-way per data folder (C5)] -> keep content env options minimal; future extensions/profiles change plans data-folder layout explicitly.
- [Engine-provided pages (SmartScreen, default downloads) may not be fully localized or customizable] -> recorded by W5/L9; future changes replace them when needed.
- [Single browser thread may stall under heavy event load] -> all IO off-thread; profile with 50 tabs (tab-management spec); revisit if budgets fail.
- [The local-only gate can drift between machines before CI exists] -> clean-container check (AC9); CI later runs the same `xtask` commands.
- [Trade-off: built-in password autosave off in foundation] -> users cannot save passwords until the password-management change; safer than adopting an opaque store that cannot be migrated.
- [Trade-off: deny-by-default permissions break camera/mic sites] -> visible indicator; site-permissions prompts are the first P1 follow-up.
- [Trade-off: no phishing/malware protection on Linux] -> Linux is not a release platform; the UI states that protection is unavailable instead of implying it.

## Migration Plan

Greenfield; no data migration. Rollout: local Linux development builds now; internal Windows builds once Windows infrastructure exists; no installer or updater in this change. Rollback = discard the build. A failed security- or architecture-critical gate triggers an update-change for the affected components only; deferred gates do not stop Linux work.

## Open Questions

Deferrable without changing specs, approach, or tasks:
- How Windows infrastructure is obtained (physical machine, VM on another host, or hosted runner) and the exact reference hardware for performance runs. This affects only when Groups 6-7 start.
- Code-signing certificate provider (needed by the future installer change).
- Remote Git hosting and whether Windows ARM64 runners are hosted or self-hosted (needed for gate C1 only).

Product-level questions (business driver, AI cost model, Store contracts, sync backend, whether Linux becomes a release platform) do not affect this change and are tracked in `docs/product/capability-map.md`.

## Revision history

- **Revision 1 (approved):** a single go/no-go spike (S1-S12) on Windows 10/11, an ARM64 VM and macOS, required before any foundation code; macOS + Windows as development and CI hosts.
- **Revision 2 (2026-12-08):** Linux-first revision for the actual development environment.
  1. **Gates (D15):** the single spike became incremental gates. Linux gates L1-L14 run now; S1-S11 became the deferred Windows gates W1-W11 with unchanged criteria; S12 was split into W12 (ARM64) and M1 (macOS); hosted CI became gate C1. Failures block only the components a gate covers.
  2. **Engine (D1-D4):** added the Linux engine adapter (`vb-engine-webkitgtk`), the platform matrix, the alternatives comparison with re-evaluation triggers, the conformance suite, and the evidence rule.
  3. **Isolation (D5, D9, D14):** per-engine isolation mechanisms, the WebKitGTK forbidden-configuration list, and new threat-model rows.
  4. **Tests (D12):** per-platform test levels, evidence classes and validation scopes.
  5. **Conventions (D13):** Linux-first toolchains, setup script, one local gate, container reproducibility, local Git; hosted CI deferred.
  6. **Acceptance (D16):** criteria split into Linux-now and Windows/macOS-deferred, plus AC9; milestones M1-L and M1-W. Added D17 (validation scope) and D18 (requirements Linux cannot satisfy).
  7. **Contradictions removed:** "spike before writing foundation code" (Goals); "all other crates must build and pass L1/L2 on macOS and Windows" (D13); "spike failure ... before implementation tasks beyond group 1 start" (Migration Plan); the global gate in revision-1 task 1.10; and GitHub Actions as an initial gate (revision-1 task 2.4).
  - **Unchanged:** product scope, the protocol (D7), the grant matrix (D5), the storage schema and folding (D8), and the Windows architecture (D1 option A, D2/D3/D9 for Windows).

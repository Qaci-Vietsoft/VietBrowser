# Trust boundaries

How VietBrowser keeps untrusted web content away from native and privileged functionality
(design D5, D9, D14; capability `trust-boundaries`). This document is checked by tests: the
[grant matrix](#grant-matrix) table is compared with the implementation in
`crates/vb-security/src/grants.rs` by `crates/vb-security/tests/grant_doc.rs`.

## Trust zones

| Zone | What runs there | Trust |
|---|---|---|
| Z0 native core | Rust core: router, browser state, storage, engine host | trusted |
| Z1 browser chrome | Chrome webview of each window and its overlay views (suggestions, menu, popovers), bundled assets only, strict CSP | trusted UI |
| Z2 internal pages | `vietbrowser://settings`, `vietbrowser://history`, `vietbrowser://newtab`, in the privileged (chrome) engine environment | privileged, per-page grants |
| Z3 web content | Every web page and frame, in the separate content environment, with no script channel to the core | untrusted |
| Z4 external services | The default search provider (navigations only); SmartScreen on Windows (deferred) | external |

## Caller context

Every command is authorized by the core from the **view that delivered it**, never from anything
in the message (`crates/vb-security/src/views.rs`):

- The core registers each view it creates in a `ViewRegistry`: the chrome webview by its Tauri
  label, overlays and internal pages by engine view id, content views by engine view id.
- An internal view's current page is updated when the core commits an internal page in it; a
  content view's origin (scheme and host, for logs only) is updated on commit.
- A message from an unregistered view is refused. A message from a content view is refused
  whatever it contains (content has no channel in the first place; this is defense in depth).

The router (`crates/vb-core/src/router.rs`) checks, in order: caller context, envelope (version,
id, type), the command type against the grant matrix, the payload schema and ranges, then
payload-dependent grants. Every rejection is written to the security log with the caller's zone
and origin and the error code, never the payload. Nothing changes state before all checks pass.

## Grant matrix

`yes`: granted. `subset`: granted with the payload restriction below. `no`: refused with
`UNAUTHORIZED`. Web content (Z3) is granted nothing.

| Command | Z1 chrome | Z1 overlay | Z2 settings | Z2 history | Z2 new-tab | Z3 content |
|---|---|---|---|---|---|---|
| `window.new` | yes | no | no | no | no | no |
| `window.close` | yes | no | no | no | no | no |
| `window.snapshot` | yes | no | no | no | no | no |
| `tab.create` | yes | no | no | no | no | no |
| `tab.close` | yes | no | no | no | no | no |
| `tab.activate` | yes | yes | no | no | no | no |
| `tab.move` | yes | no | no | no | no | no |
| `tab.reopenClosed` | yes | no | no | no | no | no |
| `nav.open` | yes | no | no | yes | yes | no |
| `nav.back` | yes | no | no | no | no | no |
| `nav.forward` | yes | no | no | no | no | no |
| `nav.reload` | yes | no | no | no | no | no |
| `nav.stop` | yes | no | no | no | no | no |
| `nav.home` | yes | no | no | no | no | no |
| `omnibox.query` | yes | yes | no | no | yes | no |
| `omnibox.submit` | yes | yes | no | no | yes | no |
| `omnibox.revert` | yes | yes | no | no | yes | no |
| `omnibox.removeSuggestion` | yes | yes | no | no | yes | no |
| `layout.setContentInsets` | yes | no | no | no | no | no |
| `focus.content` | yes | no | no | no | no | no |
| `fullscreen.exit` | yes | no | no | no | no | no |
| `dialog.respond` | yes | no | no | no | no | no |
| `interstitial.respond` | yes | no | no | no | no | no |
| `externalScheme.respond` | yes | no | no | no | no | no |
| `history.query` | no | no | no | yes | no | no |
| `history.delete` | no | no | no | yes | no | no |
| `history.top` | no | no | no | no | yes | no |
| `settings.get` | yes | no | yes | no | subset | no |
| `settings.set` | no | no | yes | no | no | no |
| `settings.reset` | no | no | yes | no | no | no |
| `browsingData.clear` | no | no | yes | yes | no | no |
| `app.restart` | yes | no | no | no | no | no |

Payload-dependent rules:

- **Own window only.** A caller hosted in a window (chrome, overlay, internal page) may only name
  its own `windowId`.
- **New-tab settings subset.** The new-tab page may read only `general.language` and
  `search.defaultEngine`.

Reading of the design table: design D5 lists grants by namespace. The commands it does not list
follow the most restrictive reading: `fullscreen.exit`, `dialog.respond`,
`interstitial.respond` and `externalScheme.respond` answer browser-owned UI and are chrome-only;
`focus.content` (move keyboard focus into the active tab's web view) and `app.restart` (restart
after automatic recovery stopped) act for the whole window or the browser and are chrome-only;
`settings.reset` is a settings write and is granted to the settings page only, like
`settings.set`; `omnibox.revert` belongs to `omnibox.*`.

Browser shortcuts pressed while a tab's web view has focus do not use a command channel: the
engine adapter intercepts them before the page sees the key and reports them as an engine event
(design D2), and the core carries out the same command the chrome sends for that shortcut, for
the window of that view. Page script cannot produce these events: synthetic DOM key events never
reach the native key handling.

## Isolation mechanisms per engine

| Control | WebKitGTK (Linux, implemented in Group 5) | WebView2 (Windows, deferred) |
|---|---|---|
| Content has no bridge | Content views get a user content manager with no script message handlers and no user scripts; Tauri's scripts live only in the chrome webview | No host objects, no scripts from untrusted sources, `WebMessageReceived` not subscribed, `IsWebMessageEnabled` false |
| Separate environments | Separate `WebKitWebContext` with its own website data manager directories (`Shell/` vs `Profiles/Default/Engine/`) | Separate user data folders |
| Internal scheme only in the chrome environment | `vietbrowser://` registered only on the chrome context; content `decide-policy` cancels internal, `ipc:` and `tauri:` targets | Registered in the chrome environment; content navigation and new-window events cancel internal targets |
| Internal page and overlay channel | Script message handler registered only on internal and overlay views | `WebMessageReceived` on internal and overlay views only |
| Developer protocol | Not used; inspector disabled outside the `e2e` build | In-process CDP behind an allowlist (design D9) |

The Linux mechanisms are verified by feasibility gates L4/L5 and the L3-linux suites (tasks 1.3,
1.4, 5.1, 5.5); the Windows ones by gates W3/W7 (deferred).

## URL and scheme policy

`crates/vb-security/src/url_policy.rs` decides every navigation of a web content tab:

- Top-level web content may load `http`, `https`, `about:blank`, `data:` URLs whose media type
  is an image other than SVG or plain text, and local files the user opened explicitly.
- `javascript:` and `vbscript:` URLs are never loaded. Typed into the omnibox they are a search.
- The internal scheme opens internal pages only from browser-owned UI; web content cannot
  navigate, frame or open it.
- The application's IPC and asset schemes and origins (`ipc:`, `tauri:`, `asset:`,
  `ipc.localhost`, `tauri.localhost`, `asset.localhost`) are never loaded in a content view.
- Other schemes go to an external application only after the browser-owned prompt and only with
  a user gesture; schemes on the blocklist (for example `ms-msdt:`, `search-ms:`, Office URI
  schemes, `file:` from web pages) are blocked without a prompt.

Compatibility consequence: top-level navigation to `blob:` URLs (used by some sites to show a
generated PDF or image in a new tab) is blocked, because the navigation requirement lists the
allowed top-level schemes. Subframes may load `blob:` URLs.

## Forbidden engine configuration

Defined in `crates/vb-security/src/forbidden.rs` and enforced at three points:

1. **Build-time scan.** `cargo xtask check` runs `config-scan`, which checks each adapter's
   `engine-config.toml` and searches adapter and application sources for forbidden calls,
   switches and variables. Every forbidden WebKitGTK setting must be stated as `false`
   explicitly. Test-only code lives in `e2e.rs` modules or `e2e/` directories.
2. **Startup scrub.** Engine-related environment variables (inspector servers, sandbox disabling,
   injected bundles, JavaScriptCore options, WebView2 argument and folder overrides) are removed
   before the engine starts, each with a security event naming the variable, not its value.
3. **Release verification probe.** `cargo xtask release-verify` probes for debugging and
   inspector endpoints with tabs open (task 5.29 on Linux, 7.5 on Windows).

The `e2e` cargo feature (WebDriver automation) is excluded from release artifacts.

## Security event log

Security events (`crates/vb-security/src/events.rs`) are typed and have no field that could hold
a payload, page text, form data or credentials: rejected commands, blocked navigations, forbidden
configuration, ignored environment variables, certificate errors, ignored launch arguments. They
are written to the local diagnostics log (`crates/vb-core/src/diagnostics.rs`), which logs URLs
only as scheme and host and rotates at 5 x 5 MB.

## Adding a command

1. Add the payload type, its range checks (`Validate`) and the variant to the `commands!` table
   in `crates/vb-protocol/src/command.rs`; add a result type if it returns data.
2. Regenerate the UI types: `cargo test -p vb-protocol --features ts-export export_bindings`.
3. Decide its grants in `crates/vb-security/src/grants.rs` (`is_granted`, and
   `authorize_command` for payload-dependent rules) and add its row to the table above; the
   documentation test fails until both agree.
4. Add round-trip and validation cases in `crates/vb-protocol/tests/`, and router tests for its
   grants in `crates/vb-core/tests/router.rs`.
5. Handle it in the core's `CommandHandler`.

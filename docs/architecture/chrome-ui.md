# Chrome UI

The browser chrome, its overlays and the internal pages are a Svelte 5 + TypeScript application
in `ui/` (design D11). This note records how it is put together for Group 4 and what Group 5
must provide when it loads the UI into Tauri.

## Entry points

Each document is a separate Vite HTML entry point (multi-page build, `ui/vite.config.ts`):

| Document | Entry | Served as (Group 5) | Zone (D5) | Gap policy |
|---|---|---|---|---|
| Browser chrome | `ui/index.html` -> `src/main.ts` -> `src/chrome/App.svelte` | the window's chrome webview | Z1 chrome | `window.snapshot` |
| Settings | `ui/settings.html` -> `src/pages/settings/main.ts` | `vietbrowser://settings/` | Z2 settings | resync |
| History | `ui/history.html` -> `src/pages/history/main.ts` | `vietbrowser://history/` | Z2 history | resync |
| New tab | `ui/newtab.html` -> `src/pages/newtab/main.ts` | `vietbrowser://newtab/` | Z2 new-tab | resync |

Internal pages share `src/pages/start.ts` (connect, protocol client, mount) and
`src/pages/ConfirmDialog.svelte`. The internal-scheme handler maps each page to its built HTML file
and the hashed assets under `assets/`.

The chrome's overlays (suggestions, menu, security/permission/pop-up popovers) and the surfaces
drawn over the content area (script dialogs, interstitials, the external-protocol prompt, error
and renderer-failure pages) are components inside the chrome document for now, each a separate
component with no shared DOM state:

- Overlays: `src/chrome/Omnibox.svelte` (suggestion list), `MenuButton.svelte`,
  `SecurityIndicator.svelte`, `PermissionIndicator.svelte`, `PopupBlockedIndicator.svelte`,
  `Popover.svelte`, `FullscreenNotice.svelte`.
- Content-area surfaces: `src/chrome/content/*.svelte`, chosen by `ContentSurfaces.svelte`.

On Linux the native content view sits above the chrome webview's content area (D2), so Group 5
must host these as separate views (overlay views, or a browser-owned view over the content area)
or hide the native view while one is shown. The components only read `ChromeState` and send
commands, so each can be mounted in its own document with its own transport.

## Content Security Policy

Every built document carries a strict policy, inserted by the `vb-csp` Vite plugin from the
`__VB_CSP__` placeholder in each HTML file:

```
default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self'; font-src 'self';
object-src 'none'; frame-src 'none'; base-uri 'none'; connect-src 'self' ipc: http://ipc.localhost
```

No inline scripts, inline style elements, style attributes in markup, `eval`, `{@html}` or
`innerHTML` are used (ESLint enforces the markup sinks). Dynamic styles use Svelte `style:`
directives, which go through the CSSOM. The dev server (`npm run dev`) adds `'unsafe-inline'` to
`style-src` for hot reload and allows its websocket. Group 5 may replace the meta element with an
HTTP header from the scheme handler; the policy itself should stay the same. Favicons are not
loaded (a generic icon is shown) until the core serves them from the internal scheme.

Every Playwright test fails on a CSP violation, an uncaught page error or a console error
(`ui/e2e/support.ts`).

## Transport and protocol client

- `src/lib/protocol/transport.ts`: the `Transport` interface (send a command envelope, subscribe
  to event envelopes) and `ViewContext` (which view this is, its window and, for internal pages,
  its tab).
- `src/lib/protocol/client.ts`: `ProtocolClient`. It correlates responses, delivers events in
  `seq` order, drops duplicates, and recovers from gaps: the chrome requests `window.snapshot`
  and replays newer buffered events; internal pages (not granted `window.snapshot`) re-read their
  own state. It drops `omnibox.suggestions` for superseded `queryId`s.
- `src/lib/bootstrap.ts`: picks the transport. Only the `mock` build mode has one today; the
  production build throws `NoTransportError` until Group 5 adds the Tauri IPC transport (chrome)
  and the per-view engine channel (overlays and internal pages on Linux).

## Mock mode

`vite --mode mock` (`npm run dev`) and `vite build --mode mock --outDir dist-mock` (the
Playwright web server) include `src/lib/mock/`: an in-page `MockServer` that mirrors the core's
grant matrix, own-window rule, settings schema and validators, and simulates engine events. The
production build does not contain it (dynamic import behind `import.meta.env.MODE`).
`src/lib/mock/drift.test.ts` compares its tables with `crates/vb-core/src/settings.rs`,
`crates/vb-omnibox/src/search.rs`, `crates/vb-security/src/grants.rs` and
`docs/architecture/trust-boundaries.md`.

URL options of the mock build: `?fixture=default|single|empty-history|unlabeled-control`,
`&platform=linux|windows` (whether a reputation service exists), `&lang=vi|en`. Tests reach the
server as `window.__vbMock`. `fixture=unlabeled-control` adds a seeded unlabeled button that the
accessibility check must report.

L2 evidence from these tests is `simulated` (D12): it shows the UI's behaviour given what the core
reports, not the engine's.

## UI-local protocol types

Declared in `src/lib/protocol/local.ts` and `src/lib/protocol/transport.ts`, implemented by the
mock, and to be added to `crates/vb-protocol` (additive, D7) or provided by the transport in
Group 5:

| Item | Kind | Why |
|---|---|---|
| `display: { host, registrableDomain? }` on `TabInfo` / `TabUpdate` | field | The omnibox emphasizes the registrable domain from the core's host display policy; the UI has no Public Suffix List. Must be sent with every `url` change: the UI drops a `display` that came with an older URL. |
| `focus.content { windowId }` | command, chrome only | F6 and the second Escape move focus into the native content view, which the chrome document cannot focus. |
| `focus.chrome { tabId, region, selectAll }` | event | The core intercepts F6, Shift+F6 and Ctrl+L in content (D2) and hands focus back to the chrome. |
| `app.restart {}` | command, chrome only | The `recoveryStopped` notice offers a restart. |
| `ViewContext { kind, windowId, tabId? }` | transport | A view must know its window (and an internal page its tab) to fill payloads; the core still checks them against the delivering view. |
| `<html lang>` of internal pages | scheme handler | The history page may not read settings; it takes the UI language from the document and follows `settings.changed`. |

Other gaps found while building the UI:

- `WindowSnapshot` carries no certificate details, so after a (re)start the security popover says
  "details unavailable" until the next `security.state`.
- The new-tab page cannot read `newTab.content` (outside its settings subset), so it always shows
  top sites.
- There is no command for "wait" on an unresponsive page; the UI only dismisses the failure page.
- Interstitials: the protocol says which host they are about, not what the tab shows meanwhile.
  The mock (and the UI's assumptions) treat an interstitial like an error page: the tab reports the
  attempted URL with a not-secure state, and "go back" restores the previous entry. The security
  indicator never shows "secure" while an interstitial, an error page or a failure page is shown.

## Accessibility

- ARIA patterns: tablist with roving tabindex, combobox with listbox, menu button, dialogs
  (native `<dialog>` in internal pages), live regions for tab moves and notices.
- F6 / Shift+F6 cycle toolbar -> tab strip -> content (a browser-owned surface over the content
  takes focus in the chrome; otherwise `focus.content`).
- Sizes are in rem/em; forced-colors styles use system colors. Tests check forced colors with
  200% root text for clipped controls and attach screenshots.
- axe-core (`@axe-core/playwright`, WCAG 2.2 A/AA tags) runs on every document and overlay in
  both engines within `cargo xtask check` (the Playwright step) and fails on critical or serious
  violations.

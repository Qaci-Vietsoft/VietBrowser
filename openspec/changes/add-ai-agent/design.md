# Design

## Context

See `proposal.md` for the motivation and the developer's three decisions. The parts that shape the design:

- **The two projects in `external/`.**
  - Both put the model in Claude Code and the tools in the browser.
  - `browser-harness` (MIT, Python) drives Chrome over the DevTools Protocol (CDP). It connects through Chromium's own remote debugging: the "Allow remote debugging for this browser instance" toggle in `chrome://inspect`, then an Allow dialog for each connection. It has opt-out telemetry to PostHog and cloud features from Browser Use.
  - `open-claude-in-chrome` is a Manifest V3 extension, a native messaging host and a Node.js MCP server. Its `LICENSE` is PolyForm Noncommercial 1.0.0. Only its README was read.
- **What VietBrowser inherits.**
  - VietBrowser (Chromium 156.0.8078.149) has the same `chrome://inspect` toggle (`kDevToolsRemoteDebuggingAllowed`), so `browser-harness` can drive it today. With that path, a client gets the whole browser: every tab, every CDP domain (`Runtime.evaluate`, `Network.getCookies`), and no site rule.
- **What the overlay can reuse.**
  - `ai_panel/`: the panel, its native header and the provider choice. Its navigation throttle is registered by patch 0043, in `chrome_content_browser_client_navigation_throttles.cc`.
  - `ai_summary/`: the page's main text (`PageText`, from annotated page content), the password-field check (`HasKnownPasswordField`) and the rules for unavailable pages (`availability.cc`).
- **Chromium has what the tools need, without new engine code:**
  - `content::DevToolsAgentHost::GetOrCreateFor()` and `AttachClient()` open a CDP session from inside the browser. The client can refuse local files and unsafe operations (`MayReadLocalFiles`, `MayWriteLocalFiles`, `AllowUnsafeOperations`, `MayAttachToURL`), as `chrome.debugger` does.
  - `net::UnixDomainServerSocket` checks the peer's credentials.
  - `TabStripModel::AddToNewGroup` creates tab groups.
  - `AutomationInfoBarDelegate` shows a bar while the browser is automated.
- **Build types.** `vietbrowser_release_build` (`//vietbrowser/build/config.gni`) tells release builds from development builds. Linux builds are development builds only.

## Goals / Non-Goals

**Goals:**
- One local MCP endpoint that Claude Code can use with a single `claude mcp add` command, on Linux, Windows and later macOS.
- Every rule of the spec enforced in the browser process, where neither the model nor the connector can bypass it.
- Few Chromium patches: one new patch, with hooks only.
- Tests that drive the real browser through the real connector with a scripted agent, and no model.

**Non-Goals:**
- An agent loop in the browser, or any call to a model API from VietBrowser.
- Parity with Anthropic's Claude in Chrome tools or tool names.
- Changing or turning off Chromium's `chrome://inspect` remote debugging.
- Persisting site permissions across sessions, and more than one session at a time.
- Typing that imitates a human, or any other way around bot detection.

## Decisions

### D1. Claude Code drives the browser through MCP

The developer chose this. MCP is the protocol Claude Code uses for tools, and any other MCP client can use the same connector later.

Alternatives:
- **Chromium's remote debugging, as `browser-harness` does.** Rejected. It gives the client raw CDP for the whole browser, so no rule in the spec could be enforced: the client could read other tabs and cookies, or run script. It needs a toggle that weakens the whole browser. It is not something to show to ordinary users.
- **An extension with native messaging, as `open-claude-in-chrome` and Claude in Chrome do.** Rejected. VietBrowser's AI features are native (`add-ai-side-panel` D1). A component extension would add a second code base in JavaScript, plus an extension ID and a registered native host. The rules would sit in extension code, next to page-facing APIs.
- **A loop in the panel with an API key, or VietSoft's gateway.** Out of scope (proposal), and it waits for Q3.

### D2. External code: clean room, credits, nothing committed

- No file of `external/open-claude-in-chrome/` is read beyond its README, copied or adapted. The tool set, the names and the schemas of D6 are VietBrowser's own, from the MCP specification and the CDP documentation.
- Ideas taken from `browser-harness` (MIT) are credited in `docs/architecture/third-party-ideas.md` with its licence notice, for example the accessibility tree with references and the hand-over to the user. None of its code is shipped. Its telemetry, cloud sign-in, CAPTCHA and stealth features are not reproduced.
- `external/` is added to `.gitignore`, so the clones are never committed.

### D3. The local channel and the connector

```
Claude Code --stdio (MCP, JSON lines)--> vietbrowser-agent-mcp --local channel (same bytes)--> browser process
                                                                                          |
                                                              AgentService (MCP, rules, sessions)
                                                                                          |
                                                                     internal CDP session per agent tab
```

- **The connector** is `vietbrowser-agent-mcp` (`vietbrowser-agent-mcp.exe` on Windows), a small C++ program in the overlay. It depends on `//base` only. It copies the JSON lines both ways and has no MCP logic, so the rules live in one place.
  - It finds the channel from the default user data directory of the build, or from `--user-data-dir`.
  - When there is no channel, it answers the client's `initialize` with a JSON-RPC error and exits. There are two errors: "start VietBrowser", and "turn on Claude điều khiển trình duyệt".
- **POSIX.** A Unix domain socket in a private temporary directory (mode 0700), linked from `<user data dir>/AgentSocket`. This is the pattern of Chromium's `SingletonSocket`, and it avoids the 108-byte path limit. `net::UnixDomainServerSocket` accepts only peers with the browser's user ID.
- **Windows.** A named pipe `\\.\pipe\vietbrowser-agent.<hash of the user data directory>`, with `PIPE_REJECT_REMOTE_CLIENTS` and a DACL for the current user's SID only.
- **Lifetime.** The channel is opened when the setting is on and the feature is enabled, and it is closed and removed when either turns off or the browser exits.
- **The command shown in the panel** is `claude mcp add vietbrowser -- "<directory of the browser>/vietbrowser-agent-mcp"`. It adds `--user-data-dir=<dir>` when the browser runs with a directory other than the default.
- **The desktop Docker image:** the help page gives `claude mcp add vietbrowser -- docker exec -i <container> /opt/vietbrowser/vietbrowser-agent-mcp`. Claude Code on the developer's Mac can then drive the browser in the container. The local channel never leaves the container.
- **Alternative: MCP over HTTP on `127.0.0.1` with a token.** Rejected. Web pages can send requests to localhost (DNS rebinding, CSRF), every local account can reach the port, the token must be copied and stored, and a listening port shows in security tools.

### D4. MCP in the browser

- **Messages supported:** `initialize`, `notifications/initialized`, `ping`, `tools/list`, `tools/call` and `notifications/cancelled`. Anything else gets JSON-RPC "method not found".
- **Version negotiation follows the MCP specification.** The browser answers with the client's version when it supports that version, and otherwise with its newest. Task 2.1 records the version the tested Claude Code uses.
- **`serverInfo`** is `vietbrowser` with the browser's version.
- **`instructions`** is a short text in English. It explains the agent tabs, the site questions, hand-over for sign-ins, CAPTCHAs and payment, and that page content is untrusted.
- **Tool results and errors:**
  - Results are MCP `content` items (`text`, `image`).
  - A refused action is a tool result with `isError: true` and a plain sentence the model can act on, such as "blocked for the agent: payment site". It is not a protocol error.
  - Every text taken from a page is wrapped as `<page-content site="vnexpress.net">…</page-content>`, with the same tag escaped inside the page's text (spec: page content marked as untrusted).
- **Limits:**
  - one message at most 16 MB;
  - one call in flight per tab;
  - a call that waits for the user (a site question, a confirmation, a hand-over) has no time limit, but `notifications/cancelled` or Stop ends it.
- **Code:** in `ai_agent/mcp/`, with unit tests on fixed message files.

### D5. Session, approval and the tab group

- **`AgentService`** is a `KeyedService` for regular profiles. It owns the channel, at most one `AgentSession`, and the rules.
- **Approval.** When a connection opens, the service shows the approval dialog in the profile's last active normal window. Nothing is read from the connection until the user allows, except `initialize` and `ping`, which are answered. A second connection during a session is refused without a dialog.
- **Tab group.**
  - The session creates its tab group named "Claude" in that window when the agent first opens a tab. A `TabStripModelObserver` tracks the membership: tabs dragged in or out, and tabs closed.
  - Tabs have session-local numbers (1, 2, 3…), never reused within the session.
- **Allowed sites** are a set of sites (scheme and registrable domain) kept in memory only.
- **Ending a session.** The session ends on Stop, on the setting turning off, on the connection closing, on the window closing, and on profile shutdown. Ending it does four things:
  - it closes the connection;
  - it detaches the CDP sessions;
  - it removes the bars;
  - it ungroups nothing, so the tabs stay as the user sees them.

### D6. Tools and how they act

All tools take `tab`, a session tab number, except `tabs_list` and `tab_open`.

| Tool | Input | Result |
|---|---|---|
| `tabs_list` | — | tab numbers, titles, addresses (agent tabs only) |
| `tab_open` | `url` (optional) | new tab in the group |
| `tab_close` | `tab` | — |
| `navigate` | `tab`, `url` or `back` / `forward` / `reload` | title and address after the load |
| `screenshot` | `tab` | JPEG of the visible area, at most 1280 px wide, with the scale |
| `read_page` | `tab`, `interactive_only` | accessibility tree as text, elements with `ref` numbers |
| `page_text` | `tab` | main text (`ai_summary::PageText`), cut to 50,000 characters |
| `find` | `tab`, `query` | matching elements with `ref` numbers |
| `click` | `tab`, `ref` or `x`, `y`, `button`, `count` | — |
| `type` | `tab`, `text`, `ref` (optional) | — |
| `key` | `tab`, `keys` (for example `Enter`, `Control+A`) | — |
| `scroll` | `tab`, `ref` or `x`, `y`, `dx`, `dy` | — |
| `set_value` | `tab`, `ref`, `value` (select, checkbox, radio) | — |
| `wait` | `tab`, `seconds` (at most 10) or `load` | — |
| `hand_over` | `tab`, `message` | returns `continued` or `stopped` |

How the tools act:
- **Through the browser's own CDP session.** Each agent tab gets one internal CDP session, through `DevToolsAgentHost::AttachClient`. Its client refuses local files, unsafe operations and attaching to browser pages.
- **Fixed commands.** The service sends only fixed commands, and the agent never sends CDP:
  - `Page.captureScreenshot`;
  - `Accessibility.getFullAXTree` and `DOM.getBoxModel`;
  - `DOM.scrollIntoViewIfNeeded` and `DOM.getNodeForLocation`;
  - `Input.dispatchMouseEvent`, `Input.dispatchKeyEvent` and `Input.insertText`;
  - `Page.setInterceptFileChooserDialog`.
- **Navigation** goes through `NavigationController::LoadURLWithParams`, so the rules of D7 and D8 apply to it as to a click.
- **References** map to the CDP `backendDOMNodeId`. They are valid until the next `read_page` or `find` of that tab, or until it navigates. A stale reference fails with "read the page again".
- **Text input** uses `Input.insertText`, so Vietnamese with diacritics is typed exactly, without an input method.
- **Alternative: content APIs directly** (`RequestAXTreeSnapshot`, `ForwardMouseEvent`). Rejected for the first version. It needs more code for hit-testing and node mapping, which CDP already does for Chromium's own automation.

### D7. Rules enforced by the browser

Every tool call passes these checks, in this order. The first refusal ends the call.

1. A session is active, and the user does not have control (hand-over).
2. The tab is in the group.
3. The tab's address:
   - browser pages (`chrome:`, `chrome-untrusted:`, `devtools:`), `file:`, error and interstitial pages: refused;
   - a blocked site: refused.
4. The site's permission: allowed, denied (refused), or not asked yet (the question is shown, and the call waits).
5. For `click`, `type`, `key`, `scroll` and `set_value`, the target is found by hit-test (`DOM.getNodeForLocation`), or for keys and typing by the focused element. The call is refused when the target is:
   - a password field;
   - a payment-card field: an `autocomplete` of `cc-*`, or Autofill's credit card type when it has one;
   - in a frame whose origin is a known challenge host (`www.google.com/recaptcha`, `www.recaptcha.net`, `*.hcaptcha.com`, `challenges.cloudflare.com`).
6. Read results drop the values of password and payment-card fields.

More about the rules:
- **The blocked list** is `ai_agent/blocked_sites.json`, embedded at build time like `ai_panel/providers.json`. Each entry has a category (bank, payment, e-wallet, crypto) and registrable domains. A host matches its registrable domain.
  - The first list covers Vietnamese banks (for example Vietcombank, VietinBank, BIDV, Agribank, Techcombank, MB, ACB, VPBank, TPBank, Sacombank), e-wallets (MoMo, VNPay, ZaloPay, ShopeePay, Viettel Money), international payment services (PayPal, Stripe, Wise) and large crypto exchanges.
  - The owner reviews it (task 0.2).
- **Code:** `AgentPolicy` is a class with no UI. It has unit tests for each step.

### D8. Navigation, forms, downloads and file choosers

- **A navigation throttle for agent tabs during a session**, registered by the new patch next to Chromium's other throttles. It sits more than 3 lines away from patch 0043's line, to keep the rule that no patch changes another patch's context.
  - At start and on each redirect it cancels navigations to blocked sites and browser pages.
  - It defers a renderer-initiated `POST` main-frame navigation and asks "Claude muốn gửi biểu mẫu tới <site>. Cho phép?". It then resumes or cancels.
  - It is inert for tabs outside the group and while the user has control.
- **Downloads.** A `DownloadManager` observer pauses a new download whose web contents is an agent tab during a session, and asks. Allow resumes it; refusal cancels it and removes the partial file.
- **File choosers.** `Page.setInterceptFileChooserDialog` is on in agent tabs, so a chooser opened by the agent is never shown, and the agent is told to hand over. Hand-over turns the interception off until "Tiếp tục".
- **Requests made by script (`fetch`).** These cannot be told apart from page activity in general, so they are not held. This is a known limit, covered by the site permission and listed in Risks.

### D9. What the user sees

- **The bar** is an infobar in every agent tab: "Claude đang điều khiển tab này" with "Dừng". During a hand-over it shows the agent's message with "Tiếp tục" and "Dừng". It cannot be closed while the session is active.
- **The dialogs:**
  - the approval dialog is modal to the window;
  - the site, form and download dialogs are modal to their tab.
  - Each dialog names the site as the address bar does (registrable domain, punycode decoded only where safe).
- **The toolbar.** While a session is active, the AI button gets an "active" badge and a tooltip "Claude đang điều khiển trình duyệt".
- **The AI panel**, with Claude chosen, shows an "Agent" section under the header: off, waiting or active (spec). In the active state it lists the allowed sites and has "Dừng".
- **The settings.** "Claude điều khiển trình duyệt" is a toggle in the AI section of `chrome://settings/ai`, below the panel's providers (patch 0037's section). A new boolean pref `vietbrowser.ai_agent.enabled` backs it, default false. Patch 0037 is regenerated, as for `add-ai-side-panel` task 3.5.
- All strings are in Vietnamese and English.

### D10. Feature flag and build types

- `kVietBrowserAiAgent` gates everything (service, settings, panel section, connector answer). Its default comes from `VIETBROWSER_RELEASE_BUILD`: on in development builds, off in release builds.
- With the feature on, the pref still defaults to off.
- `verify.py` gains a check that release configurations leave the feature off.

### D11. Code layout and the patch

- **`//vietbrowser/browser/ai_agent/`:**
  - `agent_service`: the service and its factory;
  - `local_channel`: POSIX and Windows;
  - `mcp/`;
  - `agent_session`: the tab group and the allowed sites;
  - `agent_tools`: the CDP sessions;
  - `agent_policy`;
  - `blocked_sites.json`;
  - `agent_navigation_throttle`;
  - `agent_downloads`;
  - `agent_bar`;
  - `agent_dialogs`;
  - `agent_settings`;
  - `features`;
  - `prefs`.
- **`//vietbrowser/browser/ai_agent/connector/`:** `executable("vietbrowser_agent_mcp")`. It is a data dependency of `group("vietbrowser")`, which `chrome` already depends on, so it is built with the browser.
- **Patch `0044-ai-agent-hooks`:**
  - one infobar identifier (`components/infobars/core/infobar_delegate.h`);
  - the throttle line and its include;
  - the connector in the Linux package list (`chrome/installer/linux/common/installer.py` or its file list);
  - the Windows installer list (`chrome/installer/mini_installer/chrome.release`).
- `fork/scripts/desktop_image.py` adds the connector to its `FILES`.

### D12. Tests

- **Unit tests:**
  - MCP framing and negotiation, against fixed message files;
  - each `AgentPolicy` step;
  - matching against the blocked list;
  - the `<page-content>` wrapping and escaping;
  - the connector's channel discovery and its "not running" answer.
- **Browser tests:**
  - A test agent speaks MCP to the real local channel, and starts the real connector binary where the platform allows. Pages come from local test servers.
  - The host resolver maps the names of the scenarios (`vnexpress.net`, `www.vietcombank.com.vn`, `momo.vn`, `challenges.cloudflare.com`) to those servers, and the tests check which requests reached them.
  - Dialogs are answered through test hooks. One test per spec scenario, each naming the scenario it covers, as `ai_panel_browsertest.cc` does.
- **Traffic:** a scenario `ai-agent-idle` in `traffic_test.py`. It runs the setting on, with no agent, for 300 s, and compares with the setting off.
- **Manual:** the developer connects their own Claude Code and asks for a real task on public sites, for example a search on vnexpress.net. The record has no account details and no IP addresses. CAPTCHAs are handed to the developer, never solved.

### Implementation notes (2026-12-18)

The first build on Linux kept the decisions above, with these differences. Each is covered by the tests named in `fork-gates.md`.

- **D3, D10: the channel's lifetime.**
  - The backend's sequence uses `BLOCK_SHUTDOWN`, so a normal exit removes the socket, its directory and the link.
  - SIGTERM at logout takes `chrome::SessionEnding()`, which skips the teardown. The next channel, or a service that starts with the setting off, removes the left link and its directory. A directory is removed only when it is `<temporary directory>/vietbrowser-agent.*/socket`; a link to anything else loses the link alone.
  - The connector answers the client's first request, whatever it is, with the error, and exits when its standard input closes.
- **D4, D5: before Allow.** `tools/list` is answered too, not only `initialize` and `ping`, because Claude Code lists the tools while connecting; only `tools/call` waits for Allow. A connection refused during a session gets an error answer to its first request and is then closed. After Deny, the held calls get the refusal as a tool error, and the connection is closed.
- **D5: the service.** `AgentService` is the profile's user data, not a `KeyedService`. Each normal window of a regular profile makes it, with or without the panel's feature. The settings page does not make it: its toggle writes the pref, which the service follows. This keeps the settings code, which unit test binaries link, apart from the agent's code, which needs the browser's windows (`ai_agent:offered` holds the shared "offered for this profile" rule). The pref is registered with the AI panel's prefs.
- **D5: tabs.** A tab the agent opens comes to the front. A tab that asks a question (site, form, download) is activated first, so that its dialog is seen.
- **D6: fixed CDP commands.** Besides the list in D6, the service sends `Page.enable`, `Page.getLayoutMetrics`, `DOM.getDocument`, `DOM.describeNode`, `DOM.querySelector` (`:focus`, for the focused element), `DOM.querySelectorAll` (the private-field selector), `DOM.focus` and `Accessibility.getPartialAXTree` (the state of a checkbox or radio button). They are still fixed in the code, and the agent sends no CDP.
- **D6: tool details.**
  - `click` and `scroll` take `x`, `y` in the pixels of the last screenshot, which the service scales back.
  - `set_value` on a select moves to the option with keys (Home, then ArrowDown), so the page sees a user's change.
  - `read_page` does not include the content of cross-site frames (out-of-process frames).
- **D7 step 5: payment-card fields** are found by their `autocomplete` (`cc-*`) only. Autofill's card type is not used in this version; payment sites are blocked as a whole, and the help page warns.
- **D8: the throttle** asks the site question for any navigation of an agent tab to a site not yet allowed, including those that follow a click, not only those of `navigate`.
- **D8: downloads.** A very small download may finish before the user answers. A refusal then deletes the finished file, so nothing is left in the downloads directory either way.
- **D8: file choosers** are intercepted in agent tabs during the session, outside hand-overs.
- **D9: the "active badge"** is the AI button's icon in the accent color, with the tooltip "Claude đang điều khiển trình duyệt". Chromium's underline indicator on toolbar actions is used by the side panel itself.
- **D10: release builds.** A GN argument, `vietbrowser_ai_agent_in_release` (default false), is the only way to turn the feature on in a release build. `verify.py agent` fails a release configuration that sets it, until the owner answers Q1.
- **D11: patch 0044** also adds the connector to the Linux installer's dependencies (`installer_deps`), which GN needs for the package list.
- **D12: tests.** The keyboard test focuses the bar's Stop button and presses Enter; F6 moving the focus into the bar is Chromium's own behaviour and is not tested again.
- **D3 on Windows (2026-12-18).**
  - The pipe is closed by closing its handle, not by `DisconnectNamedPipe()`, which discards what the client has not read yet. Without this, the last answer before a close (a refusal, "stopped", "only one agent") was lost on Windows.
  - Open follow-up: the installer puts `vietbrowser-agent-mcp.exe` in the version folder (`Application\<version>\`), and the panel's command names that folder. After an update the old folder is removed, so Claude Code must be given the new command. A path that survives updates (next to `chrome.exe`, as `chrome_proxy.exe` is) needs the installer's handling of a running connector during an update, and is left for a later change.

## Risks / Trade-offs

- **[Prompt injection from pages]** A page can tell the model to do something else. → The browser's rules hold whatever the model decides: only allowed sites, no blocked sites, no private fields, and confirmation of form posts and downloads. Page text is marked. Claude Code also shows the user each tool call. A red-team suite is still left to roadmap row 27.
- **[Actions sent by script are not confirmed]** A click can send data through `fetch` without a `POST` navigation. → The site permission is the bound: the user allowed that site. The help page says so. Holding all script requests would break most sites, so it is not done.
- **[Payment-card fields without markup]** Fields with no `autocomplete` and no Autofill type are not recognised. → Payment sites are blocked as a whole, and the help page warns. Autofill's predictions catch most checkout forms.
- **[The blocked list is incomplete]** → It is built in, reviewed by the owner (task 0.2) and updated with browser releases. Nothing is downloaded.
- **[A local program connects]** Another program of the same user could open the channel. → Each connection needs the user's Allow in the browser, and the setting is off by default. Programs of the same user can already read the profile on disk, so the channel adds no new access without that Allow.
- **[`chrome://inspect` remote debugging stays]** Tools like `browser-harness` can still take the whole browser through Chromium's toggle. → Unchanged Chromium behaviour, behind its own toggle and Allow dialog. A later change may lock it down. The help page explains the difference.
- **[CDP behaviour can change with Chromium updates]** → Only the stable domains named in D6 are used, and the browser tests run on every Chromium update.
- **[Claude Code's MCP version moves on]** → Negotiation per the specification. The version Claude Code uses is recorded in each gate record.
- **[Names in tool results]** A page title or URL may contain personal data. → They go only to the local agent, after the user allowed the site. Nothing is logged by the browser beyond Chromium's normal logs, and the session log of the bar is not written to disk.

## Migration Plan

- **New feature, nothing to migrate.** Development builds get it behind `kVietBrowserAiAgent`, with the setting off.
- **Rollback:** turn the feature off (a GN-derived default, or `--disable-features=VietBrowserAiAgent`), or revert patch 0044 and the overlay directory.
- **Release builds:** they keep the feature off until the owner answers Q1 and reviews the blocked list. Turning it on there is a later, separate decision.

## Open Questions

- Whether the approval dialog should later offer "remember this agent". This needs an identity for the connecting program, which MCP over stdio does not give. It can be added without changing these decisions.
- Whether macOS needs extra steps for the socket inside the app bundle's sandboxed paths. This waits for a Mac (decision 0.4(a)).

# Requirements carry-over: paused Tauri foundation to the Chromium fork

Date: 2026-12-09. Change: `establish-chromium-fork`, task 6.1 (design D9). Claims checked on 2026-12-11 (task 6.2): see [Checks on the Linux branded build](#checks-on-the-linux-branded-build-task-62).

## Purpose

VietBrowser now forks Chromium and keeps Chromium's own browser UI. This review classifies each of the 82 requirements in the 13 specs of the paused Tauri foundation (`../wb_old/openspec/changes/establish-vietbrowser-foundation/specs/`) as **met by Chromium**, **customize** or **drop**. Each row gives a reason and a Chromium source reference. This document is the input to the roadmap re-plan in task 6.3. Task 6.2 checks every "met by Chromium" claim on the Linux branded build, by a recorded behavior check or a cited Chromium test. Any claim that fails moves to "customize".

## How to read the matrix

- **met by Chromium**: Chromium already meets the requirement's intent with no VietBrowser code, and its scenarios pass on Chromium. A test may need to set up a Chromium precondition; the reason says so. Smaller differences are given as "Note:".
- **customize**: the requirement needs VietBrowser work, such as a patch, a hook, overlay code, configuration, a service or a build task. Or Chromium behaves differently from a scenario. The reason says what the work is, and the Follow-up column names the change it belongs to.
  - **Decision only** marks a customize row where Chromium differs from the paused text but no code is expected. The owner either accepts Chromium's behavior, and the requirement is restated in `add-baseline-specs`, or asks for a patch.
- **drop**: the requirement no longer applies to a Chromium fork. The reason explains why.
- **Superseded by `capability/requirement-slug`** means that a spec of this change (`openspec/changes/establish-chromium-fork/specs/`) now covers the requirement.
- **Chromium references** are paths in `chromium/src` at tag `156.0.8078.149`, the version pinned by D3. Each path was confirmed to exist at that tag on chromium.googlesource.com on 2026-12-09. A symbol in parentheses was read in that version. "—" means no reference, which is allowed only for drop rows.
- Behavior described as "check" was not confirmed from the source and must be verified in task 6.2 or in the follow-up change.

## Summary

| Capability | Requirements | Met by Chromium | Customize | Drop |
|---|---|---|---|---|
| trust-boundaries | 9 | 5 | 1 | 3 |
| engine-host | 8 | 1 | 2 | 5 |
| browser-shell | 8 | 4 | 3 | 1 |
| tab-management | 8 | 3 | 5 | 0 |
| navigation | 7 | 5 | 2 | 0 |
| omnibox | 6 | 4 | 2 | 0 |
| browsing-history | 6 | 2 | 4 | 0 |
| browser-settings | 7 | 3 | 4 | 0 |
| connection-security | 4 | 2 | 2 | 0 |
| safe-browsing | 5 | 0 | 5 | 0 |
| site-permissions | 4 | 2 | 1 | 1 |
| localization | 6 | 1 | 5 | 0 |
| accessibility | 4 | 1 | 3 | 0 |
| Total | 82 | 33 | 39 | 10 |

Of the 39 customize rows, 9 are "decision only". One row, browsing-history "Delete history", moved from "met by Chromium" to customize after the task 6.2 check.

**Main findings:**

- **The D9 expected shape holds:**
  - trust-boundaries and engine-host are mostly met by Chromium, or dropped as Tauri architecture;
  - safe-browsing is entirely customize and waits for the provider decision (task 0.4(e));
  - Vietnamese diacritic-insensitive matching in the omnibox and history is customize, because Chromium only lowercases text.
- **Security defaults that differ from the paused specs**, found in the source:
  - typed `javascript:` input in the omnibox runs as script;
  - `mailto:` opens without a prompt;
  - HTTPS-First Mode is off for a fresh profile, so HTTP fallback is silent;
  - a certificate-error bypass is remembered for 7 days;
  - home-page and search-template validation is weaker than the paused rules.

  These are grouped in `add-security-hardening`.
- **Several roadmap changes are now largely met by Chromium**, which matters for task 6.3:
  - `add-download-manager`;
  - `add-permission-prompts`;
  - `add-session-restore`;
  - parts of `add-page-tools` and `add-tab-productivity`.
- **Task 6.2 checked the 34 "met by Chromium" claims on the Linux branded build.** 33 hold. One fails: Chromium's history page cannot delete all visits to a site, only the entries it has loaded, so "Delete history" is now customize.

## 1. trust-boundaries

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Trust zones | met by Chromium | Chromium's browser process authorizes privileged operations from the identity of the calling process and frame, which it takes from the IPC channel and never from message content. ChildProcessSecurityPolicy grants rights per process, the browser binds Mojo interfaces per frame, and it terminates a renderer that sends a forged or out-of-policy message. A web page cannot change a browser setting. The clause about recording rejections in a security diagnostics log is not carried over (see "Security event logging", drop). 6.2 check: cite the Chromium tests, and show that a page cannot reach `chrome://settings` or its handlers. | `content/browser/security/cpsp/child_process_security_policy_unittest.cc`; `content/browser/security_exploit_browsertest.cc`; `content/browser/bad_message.h` | — |
| Web content has no native bridge | met by Chromium | Ordinary pages get only web platform APIs. Only WebUI processes receive WebUI bindings (`chrome.send`) and Mojo JS bindings, and only extension contexts receive extension APIs. Chromium's `window.chrome` web-compatibility object (`loadTimes`, `csi`, `app`) is present on pages but gives no privileged access. VietBrowser adds no object visible to pages. 6.2 check: a page and a cross-origin iframe that probe for `chrome.send` and Mojo find neither. | `content/public/common/bindings_policy.h`; `content/browser/webui/web_ui_mojo_browsertest.cc`; `chrome/renderer/loadtimes_bindings.cc` | — |
| Browser chrome isolation | met by Chromium | The window frame, tab strip and toolbar are native Views code in the browser process, not a web view, so there is no chrome view that could navigate. Tab titles are drawn as plain text. WebUI surfaces in the top chrome load bundled `chrome://` resources under Chromium's default WebUI content security policy. 6.2 check: a page whose title contains markup shows it literally in the tab strip. | `chrome/browser/ui/views/tabs/tab.cc`; `content/browser/webui/web_ui_data_source_impl.cc` | — |
| Separate engine environments | met by Chromium | Chromium keeps one user-data directory but isolates storage by origin and locks WebUI pages to their own processes, so a web page cannot read the storage, cookies or service workers of `chrome://` pages. The paused design's separate data directories are not needed for this. 6.2 check: a value stored by a WebUI page is not visible to any web origin. | `content/browser/process_lock.h`; `content/browser/site_per_process_browsertest.cc` | — |
| Internal pages are scoped | met by Chromium | Only WebUI controllers serve `chrome://` pages. Chromium blocks navigations, popups and iframes that target `chrome://` URLs from web content. Each WebUI page receives only the message handlers its controller registers, and a message without a handler has no effect. Unlike the paused design, Chromium returns no authorization error in that case. `chrome://settings` typed in the omnibox opens in a WebUI process. | `content/browser/webui/web_ui_security_browsertest.cc`; `content/browser/webui/web_ui_impl.cc`; `chrome/browser/ui/webui/chrome_url_data_manager_browsertest.cc` | — |
| Validated command protocol | drop | The versioned command schema protected the IPC between the Svelte chrome and the Rust core, which do not exist in the fork. Chromium's IPC is Mojo, whose generated bindings validate every message and terminate a misbehaving renderer. Any VietBrowser interface uses Mojo in the same way. | `mojo/public/cpp/bindings/lib/validation_util.h` | — |
| Forbidden engine configuration | customize | By default Chromium opens no remote-debugging endpoint unless `--remote-debugging-port` is passed, and it keeps the sandbox and site isolation on. It shows a warning bar for dangerous switches such as `--no-sandbox`, `--disable-web-security` and `--ignore-certificate-errors`, but release builds still accept them. Needed: a forbidden-switch and forbidden-build-argument list that `fork/scripts/verify.py` checks on the release `args.gn`; a decision whether release builds ignore the listed switches (small patch) or keep Chromium's warning bar; and a check of which environment variables can change engine behavior in a release build. | `chrome/browser/ui/startup/bad_flags_prompt.cc`; `chrome/browser/devtools/remote_debugging_server.cc` | `add-security-hardening` |
| In-process protocol access is core-only | drop | In the paused design, only the Rust core used the DevTools protocol. In Chromium, three clients use it: DevTools; extensions with the `debugger` permission, which show a visible "debugging this browser" bar; and remote debugging when it is switched on. VietBrowser keeps DevTools and the extension system (D2), and web pages have no access. Remote debugging is covered by "Forbidden engine configuration". | `content/browser/devtools/`; `chrome/browser/extensions/api/debugger/` | — |
| Security event logging | drop | The log was evidence for the Tauri core's trust checks. Chromium handles these events itself: a renderer that sends a bad IPC message is terminated, certificate and reputation problems show interstitials, and network logs are available on request (`chrome://net-export`). An always-on local log would need patches across many components for little user value. Tests take over the evidence role (D7). If support diagnostics are wanted, revisit with `add-crash-reporting`. | `content/browser/bad_message.h`; `components/net_log/` | — |

## 2. engine-host

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Runtime availability check | drop | WebView2 is a separately installed runtime. A Chromium fork ships its engine inside the application, so the engine cannot be missing or older than the browser. An operating system that is too old is covered by `platform-support/release-platforms#operating-system-too-old` (task 7.4). | — | — |
| Engine environments | drop | Two engine environments with their own directories were a Tauri/WebView2 construct. Chromium uses one user-data directory per installation, set by D5 and superseded by `browser-identity/separate-application-identity` (task 2.2). It isolates WebUI from web content by process and origin (see trust-boundaries). When the user-data directory cannot be used, Chromium already reports the path instead of silently switching directories. | `chrome/app/chrome_main_delegate.cc` | — |
| Web view per tab | met by Chromium | Each tab owns one WebContents, which is created with the tab and destroyed when the tab closes. Only the active tab's contents are shown and receive input. Note: under memory pressure, Chromium may discard a background tab's page. The tab stays, and the page reloads when the tab is activated. | `chrome/browser/ui/tabs/tab_strip_model.cc`; `chrome/browser/ui/tabs/tab_strip_model_unittest.cc` | — |
| Engine events are normalized | drop | The engine-independent event layer existed so that the Svelte and Rust code could run on WebView2, WebKitGTK and a simulated engine. In Chromium, the browser UI observes WebContents directly. | `content/public/browser/web_contents_observer.h` | — |
| Renderer failure recovery | customize | Decision only. When a renderer dies, Chromium keeps the other tabs running (site isolation) and shows a "sad tab" page whose Reload button reloads the last committed URL. For an unresponsive page it offers "Wait" or "Exit page". The paused scenario asks for "wait or reload"; Chromium's "Exit page" leads to the sad tab, from which the user reloads. Accept Chromium's two-step flow (expected), or patch the hung-page dialog. | `chrome/browser/ui/sad_tab_helper_browsertest.cc`; `chrome/browser/ui/views/hung_renderer_view.cc`; `chrome/browser/ui/views/hung_renderer_view_browsertest.cc` | `add-baseline-specs` |
| Browser process failure recovery | drop | This was WebView2-specific: there, the engine's browser process is separate from the host application and can be recreated. In Chromium, the browser process is the application. Chromium restarts the network service and the GPU process itself after a crash, without restarting the browser. A crash of the whole browser is handled at the next start by Chromium's session restore (roadmap `add-session-restore`). | `content/browser/network_service_instance_impl.cc`; `content/browser/network_service_restart_browsertest.cc` | — |
| Engine abstraction for testing | drop | The simulated engine existed to test the Rust and Svelte behavior without a real engine. VietBrowser tests run against Chromium itself: unit tests, `browser_tests` and the ChromeDriver smoke test (D7). This change's evidence rule (tasks.md, "Evidence") keeps the rule that simulated evidence never counts as verification. | — | — |
| Platform engine adapters | customize | The adapters are gone, because one engine runs everywhere. The rule behind the requirement stays: a platform is accepted only after its own builds and tests pass, and a deferred platform is never reported as passed. Superseded by `platform-support/release-platforms` and `platform-support/linux-development-builds`. Gates F6 to F8 stay `DEFERRED` until they pass. | `chrome/test/chromedriver/` | this change: tasks 2.5, 2.6, 7.1-7.5, 8.2 |

## 3. browser-shell

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Single application instance | customize | Chromium's process singleton forwards a second launch to the running instance: it opens a new window, or the URL in a new tab of the last active window. Chromium filters launch URLs, but it accepts more than the paused list (`http`, `https`, local files). It also accepts any web-safe scheme, including `data:` and schemes registered by sites, plus `about:blank` and the settings-reset page. Other URLs are dropped silently. Needed: decide whether to restrict launch URLs to `http`, `https` and files (small patch to the launch-URL check). The diagnostics-log part is dropped (see trust-boundaries "Security event logging"). | `chrome/browser/process_singleton_posix_unittest.cc`; `chrome/browser/ui/startup/url_util.cc` | `add-security-hardening` |
| Browser windows | met by Chromium | Chromium supports multiple windows, each with its own tab strip. The new-window command opens a window with one new-tab page, and closing the last tab closes the window. | `chrome/browser/ui/browser.cc`; `chrome/browser/ui/browser_browsertest.cc` | — |
| Browser chrome layout | customize | Chromium's window has the tab strip, back, forward, reload/stop, the omnibox with the security indicator, and the menu. Web content never covers them, and omnibox suggestions and menus draw above the content. The Home button, however, is hidden by default (`kShowHomeButton` defaults to false). Needed: show the Home button by default in VietBrowser's default preferences (configuration), or remove Home from the requirement. | `chrome/browser/ui/browser_ui_prefs.cc`; `chrome/browser/ui/views/frame/browser_view_browsertest.cc` | `add-vietbrowser-defaults` |
| Fullscreen exit affordance | met by Chromium | When a page goes fullscreen, Chromium shows a browser-owned bubble for 3.8 seconds with the page's origin and "Press Esc to exit full screen". The origin appears because `kFullscreenBubbleShowOrigin` is enabled by default. Escape exits fullscreen. | `chrome/browser/ui/exclusive_access/exclusive_access_bubble_type.cc`; `components/fullscreen_control/fullscreen_features.cc`; `chrome/browser/ui/views/exclusive_access/exclusive_access_bubble_views_interactive_uitest.cc` | — |
| Keyboard shortcuts | met by Chromium | All listed shortcuts exist with the usual Windows and Linux keys: Ctrl+T, Ctrl+W, Ctrl+Shift+T, Ctrl+Tab, Ctrl+1 to Ctrl+8, Ctrl+9, Ctrl+N, Ctrl+L, F5, Ctrl+F5 or Shift+F5, Alt+Left and Alt+Right, and Esc. Ctrl+T, Ctrl+N and Ctrl+W are reserved, so a page that handles all key events cannot block them. Note (6.2): the other shortcuts, Ctrl+L among them, reach the page first, so a page that cancels every key keeps them. Browser shortcuts work only while the window is active. | `chrome/browser/ui/accelerator_table.cc`; `chrome/browser/ui/accelerator_table_unittest.cc` | — |
| Graceful shutdown | met by Chromium | On a normal exit, Chromium commits pending history and preference writes and ends its child processes. 6.2 check on Linux: a visit made just before exit is present after relaunch, and no browser process remains 10 seconds later. Note: on platforms with background mode, an extension that requests it can keep Chromium running after the last window closes (a user-visible setting). | `chrome/browser/lifetime/browser_shutdown.cc`; `components/history/core/browser/history_backend.cc` | — |
| Performance instrumentation | customize | Chromium already records start-up and navigation timing locally (start-up histograms, tracing) and has performance benchmarks. With usage statistics off (task 3.4), nothing is sent. It has no diagnostics log, and not every paused marker may exist under that name; for example, check for an "omnibox ready" marker. Needed: choose the Chromium metrics and benchmarks that form VietBrowser's performance baseline against Chrome. No new instrumentation is expected. | `components/startup_metric_utils/`; `tools/perf/` | `add-performance-baseline` |
| Diagnostics without personal data | drop | VietBrowser keeps no diagnostics log of its own. Chromium writes its logs only on request (`--enable-logging`, `chrome://net-export`). `background-connections/no-usage-statistics-or-crash-reports-without-consent` governs data that leaves the device. What a crash report may contain, such as URLs, belongs to `add-crash-reporting`. | `components/net_log/` | — |

## 4. tab-management

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Create tab | customize | Chromium's new-tab command (Ctrl+T or the + button) adds the tab at the end of the strip, not after the active tab. Only tabs opened from links go next to their opener, and the tab menu has "New tab to the right". The new tab is activated with focus in the omnibox. Needed: decide between a small patch to the insertion rule for the new-tab command and accepting Chromium's placement. The "creation fails" scenario has no Chromium equivalent. | `chrome/browser/ui/tabs/tab_strip_model.cc` (`DetermineInsertionIndex`); `chrome/browser/ui/browser_commands.cc` | `add-tab-productivity` |
| Tab identity and state | customize | Decision only. Tabs have session-unique IDs and show title, favicon, URL, loading state, back and forward availability, and security state. For a page without a title, Chromium shows the formatted URL (host and path, without the scheme), not the host alone. Accept Chromium's title (expected), or patch the fallback. | `content/browser/renderer_host/navigation_entry_impl.cc` (`GetTitleForDisplay`); `chrome/browser/ui/tab_ui_helper_browsertest.cc` | `add-baseline-specs` |
| Activate tab | met by Chromium | Selecting a tab shows its contents and updates the omnibox and buttons. Unsubmitted omnibox text is saved per tab and restored when the user returns to the tab. | `chrome/browser/ui/views/omnibox/omnibox_view_views.cc`; `chrome/browser/ui/omnibox/omnibox_view_interactive_uitest.cc` | — |
| Reorder tabs | customize | Decision only. Tabs can be reordered by drag and drop and with Ctrl+Shift+PageUp and Ctrl+Shift+PageDown. Pressing a background tab to drag it activates that tab (`Tab::OnMousePressed`), so the scenario's "active tab is unchanged" holds only when the dragged tab was already active. Accept (expected), or patch. | `chrome/browser/ui/views/tabs/tab.cc`; `chrome/browser/ui/views/tabs/dragging/tab_drag_controller_interactive_uitest.cc`; `chrome/browser/ui/accelerator_table.cc` | `add-baseline-specs` |
| Close tab | met by Chromium | Closing a tab releases it. For unrelated tabs, Chromium activates the tab to the right, or the tab to the left when the closed tab was rightmost, as in both scenarios. A `beforeunload` handler produces a browser-owned "Leave site?" dialog. Chromium shows that dialog only if the user has interacted with the page, so the 6.2 check must click the page first. Note: when the closed tab was opened from another tab, Chromium first prefers that tab's siblings or its opener. | `chrome/browser/ui/tabs/tab_strip_model.cc` (`DetermineNewSelectedIndex`); `chrome/browser/ui/tabs/tab_strip_model_unittest.cc`; `components/javascript_dialogs/` | — |
| New window requests from pages | met by Chromium | A link with a new-window target opens a foreground tab to the right of its opener. Script popups keep `window.opener`, so `postMessage` to the opener works. A `window.open` call without a user gesture is blocked, and a blocked-popup icon appears in the omnibox. Note: a scripted popup that requests a size opens as a popup window, not a tab, which is what sign-in popups expect. | `chrome/browser/ui/tabs/tab_strip_model.cc` (`DetermineInsertionIndex`); `components/blocked_content/`; `chrome/browser/ui/blocked_content/` | — |
| Reopen closed tab | customize | Decision only. Chromium keeps the 25 most recently closed tabs and windows. Ctrl+Shift+T reopens them at their previous position, and reopened `chrome://` pages load as WebUI. The list may also survive a restart (check), so "nothing to reopen" in a new session can reopen a tab from the previous session. That is the goal of the roadmap's `add-session-restore`. Accept (expected). | `components/sessions/core/tab_restore_service_helper.h` (`kMaxEntries = 25`); `chrome/browser/sessions/tab_restore_browsertest.cc` | `add-baseline-specs` |
| Responsiveness with many tabs | customize | Chromium is built for many tabs and discards background tabs under memory pressure, but the requirement needs a measured tab-switch budget. Needed: define the 50-tab test and its budget with Chromium's benchmarks and tab-switch metrics, measured against Chrome. | `tools/perf/` | `add-performance-baseline` |

## 5. navigation

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Navigate to URL | customize | Chromium blocks renderer-initiated top-level navigations to `data:` HTML, and web-initiated navigations to `chrome://` and `file://` URLs. But it classifies omnibox input such as `javascript:alert(1)` as a URL, which then runs in the page. Only `javascript:` text that does not look like code is treated as a query. Needed: a small omnibox patch that treats typed `javascript:` input as a search query, or an owner decision to keep bookmarklet behavior. | `components/omnibox/browser/autocomplete_input.cc`; `content/browser/renderer_host/blocked_scheme_navigation_browsertest.cc` | `add-security-hardening` |
| History navigation controls | met by Chromium | Back, forward, reload, hard reload, stop and home commands exist. Back and forward are enabled only when there is session history, and the reload button turns into stop while a page loads. Home works with Alt+Home and with the Home button, which is hidden by default (see browser-shell "Browser chrome layout"). | `chrome/browser/ui/browser_commands.cc`; `chrome/browser/ui/browser_commands_browsertest.cc`; `chrome/browser/ui/accelerator_table.cc` | — |
| Load state reporting | met by Chromium | A tab shows a loading animation until the load completes or fails. Same-document navigations update the URL and the back button without that animation. Note: desktop Chromium has no separate progress bar; the tab animation and the reload/stop button show the active tab's progress. | `chrome/browser/ui/views/tabs/tab.cc`; `chrome/browser/ui/views/tabs/tab/tab_icon.cc` | — |
| Navigation error pages | met by Chromium | Chromium shows localized network error pages with a Reload button: address not found, connection refused and timed out. Without a network it shows its offline page instead, which has no Reload button: the page reloads by itself when the network returns (auto-reload, on by default). The attempted URL stays in the omnibox, and an error page never gets the secure security level. The Vietnamese text comes from Chromium's catalogs; `localization/supported-ui-languages` checks its completeness (task 4.1). | `components/error_page/`; `chrome/browser/net/errorpage_browsertest.cc`; `components/security_state/core/security_state.cc` | — |
| External protocol handling | customize | Before launching an external application, Chromium asks the user and names the requesting origin. It always blocks schemes such as `file`, `javascript`, `vbscript` and `shell`. Differences: `mailto:` is allowed without a prompt; launches without a user gesture are limited by flood protection rather than always refused; and `ms-msdt` is not on the blocked list. Needed: VietBrowser's blocked-scheme list and gesture rule, and a decision on prompting for `mailto:` (small patch). | `chrome/browser/external_protocol/external_protocol_handler.cc`; `chrome/browser/external_protocol/external_protocol_handler_unittest.cc` | `add-security-hardening` |
| Downloads before download management | met by Chromium | Chromium's download manager saves to the Downloads folder by default, and it opens a file automatically only after the user chooses "always open files of this type". It already goes beyond this interim requirement (progress, pause, resume, cancel), which matters for re-planning `add-download-manager`. Download reputation checks are off until a provider exists (D4). | `chrome/browser/download/download_browsertest.cc` | — |
| Browser-owned script dialogs | met by Chromium | `alert`, `confirm` and `prompt` are tab-modal browser dialogs titled with the page's origin ("example.com says"). They do not block other tabs or the toolbar. An `alert` from a background tab is held and shown when the tab is activated; background `confirm` and `prompt` calls are suppressed. | `components/javascript_dialogs/tab_modal_dialog_manager.cc`; `chrome/browser/ui/javascript_dialogs/` | — |

## 6. omnibox

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Input classification | met by Chromium | Chromium's input classifier uses scheme detection, the public suffix list, IP addresses, `localhost` and ports. It treats text with spaces as a query unless the text has a scheme, which matches every scenario. The IDN spoof checker shows names such as `tênmiền.vn` in Unicode and mixed-script confusables in punycode. 6.2 check: run the nine scenarios. A single word can also show a "Did you mean http://weather/" bar if an intranet host of that name resolves. | `components/omnibox/browser/autocomplete_input_unittest.cc`; `components/url_formatter/spoof_checks/idn_spoof_checker_unittest.cc` | — |
| Default scheme is HTTPS | met by Chromium | The omnibox turns scheme-less input into an `http://` URL. HTTPS-Upgrades, enabled by default, then loads public hosts over `https://` and silently falls back to HTTP if HTTPS fails. It does not upgrade `localhost`, non-unique host names or private addresses. The omnibox's own HTTPS default (`OmniboxDefaultTypedNavigationsToHttps`) is enabled only on iOS. | `chrome/browser/ssl/https_upgrades_interceptor.cc`; `chrome/browser/ssl/https_upgrades_browsertest.cc`; `components/omnibox/browser/autocomplete_input.cc` | — |
| Search engine query construction | met by Chromium | Chromium builds search URLs from the default engine's template, with the query percent-encoded as UTF-8. When the user changes the default engine, the new template is used. Typed text sent for suggestions is covered by "History suggestions". | `components/search_engines/template_url.cc`; `components/search_engines/template_url_unittest.cc` | — |
| History suggestions | customize | Chromium suggests pages from local history, ranked by match quality, visit count and recency (the HistoryQuick and HistoryURL providers). It completes inline, and Backspace removes the completion. Two things are missing. Matching lowercases text but does not fold Vietnamese diacritics, so `da nang` does not match `Đà Nẵng`. And when "Autocomplete searches and URLs" is on, Chromium sends the typed text to the default search engine's suggestion service (check its default). Needed: matching in the history index that ignores diacritics and `đ`; local-only suggestions by default, with remote suggestions as an opt-in; and the latency budget. The Telex input fix is a separate item (task 4.5). | `components/omnibox/browser/url_index_private_data.cc`; `components/omnibox/browser/history_quick_provider.cc`; `components/omnibox/browser/search_provider.cc` | `add-vietnamese-text-matching`; `add-search-suggestions`; `add-performance-baseline` |
| Omnibox display | met by Chromium | When not editing, the omnibox shows the committed URL with the whole host emphasized and the rest of the URL de-emphasized. The host contains the registrable domain. Focusing the omnibox shows the full URL. A renderer-initiated navigation that has not committed does not change the displayed URL. | `chrome/browser/ui/omnibox/omnibox_view.cc` (`UpdateTextStyle`); `chrome/browser/ui/omnibox/omnibox_view_unittest.cc` | — |
| Keyboard interaction | customize | Decision only. Arrow keys, Enter, Alt+Enter (new tab), Escape, and Shift+Delete (which removes a history suggestion) all exist. With the suggestion list open, the first Escape closes the list and the second restores the URL. Only a third press returns focus to the page, so "Escape twice" leaves focus in the omnibox. Accept (expected), or patch. | `chrome/browser/ui/omnibox/omnibox_edit_model.cc` (`OnEscapeKeyPressed`); `chrome/browser/ui/omnibox/omnibox_edit_model_unittest.cc` | `add-baseline-specs` |

## 7. browsing-history

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Record visits | customize | Decision only. Chromium records committed top-level visits with URL, title, time and transition type, and updates the title when the page changes it. It records reloads with the reload transition, and it skips subframe loads that the user did not start. However, it also records subframe navigations that the user started, such as a click inside an iframe, which the paused scenario excludes. Accept (expected), or patch. 6.2 should also confirm that failed navigations and `data:` and `about:` URLs are not recorded. | `chrome/browser/history/history_tab_helper.cc`; `chrome/browser/history/history_tab_helper_unittest.cc` | `add-baseline-specs` |
| Durable local storage | customize | Decision only. History is a local SQLite database in the profile. It survives restarts and is not uploaded while sync is off (D4). Chromium commits history every 10 seconds, so a crash can lose up to 10 seconds of visits. The paused limit is 2 seconds, so the 5-second crash scenario may fail. Also check Chromium's handling of a corrupted history database against the backup-and-notify scenario. Accept Chromium's behavior (expected), or patch the commit interval. | `components/history/core/browser/history_backend.cc` (`kCommitIntervalSeconds = 10`); `components/history/core/browser/history_backend_unittest.cc` | `add-baseline-specs` |
| History page | met by Chromium | `chrome://history` lists visits by day, newest first, under localized day headings ("Today" and "Yesterday" with the date). Each entry shows title, site and time, and clicking an entry opens it. | `chrome/browser/resources/history/`; `chrome/test/data/webui/history/` | — |
| Search history | customize | History search ignores case, but it treats quotes as phrase syntax, does not fold Vietnamese diacritics or `đ`, and does not normalize Unicode. Needed: matching that ignores diacritics and `đ`, with NFC normalization; literal matching of quotes and operators; and the performance budget for 100,000 entries. | `components/query_parser/query_parser.cc`; `components/history/core/browser/url_database.cc` | `add-vietnamese-text-matching`; `add-performance-baseline` |
| Delete history | customize | Moved from "met by Chromium" by the task 6.2 check. The three scenarios pass: single entries can be removed on `chrome://history`; "Delete browsing data" offers last hour, last 24 hours, last 7 days, last 4 weeks and all time; and deleted visits disappear from the history page, from search and from omnibox suggestions. But Chromium has no action that deletes all visits to a site. The nearest steps, "More from this site", then select all and delete, delete only the entries the page has loaded, at most 150 at a time. With 200 visits to a site, 50 stayed, and the page gives no sign that some are left. Needed: a "delete all visits to this site" action that removes every visit to the host. Built on Linux 2026-12-12 by `add-history-site-deletion` (patch 0031): "Delete all from this site" in each entry's menu, after a confirmation, removes every visit to the site and its subdomains; with 200 visits, none stay (`HistorySiteDeletionTest`, X11). Windows 11: the same browser tests passed in the Windows 11 test virtual machine on 2026-12-13; the manual run on the installed package and macOS are not done yet. | `chrome/browser/resources/history/history_list.ts` (select all covers the loaded `historyData_`); `chrome/browser/resources/history/constants.ts` (`RESULTS_PER_PAGE = 150`); `components/history/core/browser/history_backend_unittest.cc` | `add-history-site-deletion` |
| Engine browsing data cleared with history | met by Chromium | The same "Delete browsing data" dialog offers cookies and cached files for the chosen time range. Clearing cookies signs the user out of sites. | `chrome/browser/resources/settings/clear_browsing_data_dialog/`; `components/browsing_data/` | — |

## 8. browser-settings

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Typed settings with defaults | met by Chromium | Every Chromium preference is registered with a name, a type and a default, and reading an unset preference returns its default. Each setting's UI handler does any validation beyond the type (see "Validation on write"). On a fresh profile, the default search engine comes from the country's built-in list. | `components/prefs/pref_registry_simple.h`; `components/prefs/pref_service_unittest.cc` | — |
| Validation on write | customize | Chromium's startup-page validation accepts any URL that is valid after fix-up, including `javascript:` URLs. Check whether the home-page field uses the same rule. Chromium also accepts a custom search engine template that uses `http`, or that has no `%s` placeholder (unless the engine is the default). Needed: validation of the home page (`http` and `https` only) and of custom search templates (placeholder and `https` required). | `chrome/browser/ui/webui/settings/settings_utils.cc` (`FixupAndValidateStartupPage`); `components/search_engines/util.cc` (`IsSearchEngineURLValidToUse`) | `add-security-hardening` |
| Persistence and change notification | met by Chromium | Preference changes reach all windows through preference observers and survive a restart. Settings that need a relaunch, such as the interface language, say so with a Relaunch button. The paused scenario "Language change applies live" is superseded by `localization/changing-the-interface-language`: a relaunch that restores windows (task 4.3). Note: preference files are written in batches, up to 10 seconds after a change, and on exit, not immediately. | `components/prefs/json_pref_store.cc`; `base/files/important_file_writer.cc` | — |
| Settings file resilience | met by Chromium | Chromium moves a corrupt Preferences file aside with a `.bad` extension, uses the defaults, and tells the user in a profile error dialog. It keeps preferences that this version does not know in the file. Note: a single value of the wrong type silently falls back to its default, with no backup or notice. | `components/prefs/json_pref_store.cc`; `components/prefs/json_pref_store_unittest.cc`; `chrome/browser/prefs/chrome_pref_service_factory.cc` | — |
| Foundation settings | customize | Chromium has settings for the default search engine (with custom engines), home page, new-tab page, startup behavior and language. The built-in search engine list depends on the country. For Vietnam it is Google, Cốc Cốc, Brave, Bing and Naver; a system set to another region gets a different list. The interface-language setting follows task 4.3. Safe Browsing replaces SmartScreen and shows as unavailable until a provider exists (task 3.2). Needed: offer the Vietnam list, or a VietBrowser list, whatever the system region, plus the `https` rule for custom templates. | `third_party/search_engines_data/resources/definitions/regional_settings.json` (repository pinned by `DEPS`); `chrome/browser/resources/settings/search_page/`; `chrome/browser/resources/settings/on_startup_page/` | `add-vietbrowser-defaults`; this change: tasks 3.2, 4.3 |
| Settings page | customize | Decision only. `chrome://settings` covers all settings and searches setting names in the current interface language. There is no reset per section, only "Reset settings" for the whole profile. Accept the global reset (expected), or build a reset per section. `localization/vietnamese-input-in-browser-fields#composition-in-settings-search` covers Vietnamese input in the settings search field (task 4.5). | `chrome/browser/resources/settings/search_settings.ts`; `chrome/browser/resources/settings/reset_page/` | `add-baseline-specs` |
| Security-sensitive settings require confirmation | customize | Chromium asks for confirmation before Safe Browsing is set to "No protection". However, Safe Browsing stays unavailable until a provider is chosen (D4). Extensions with the `privacy` permission can also change the setting through `chrome.privacy`, so the change is not limited to the settings page. Needed: the same confirmation for VietBrowser's protection setting once a provider exists, and a decision on whether extensions may change it. | `chrome/browser/resources/settings/privacy_page/security/security_page.ts`; `chrome/browser/extensions/api/preference/preference_api.cc` | `add-phishing-protection` |

## 9. connection-security

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Security state indicator | met by Chromium | The omnibox indicator reflects the committed document. Valid HTTPS shows as secure, and page info says the connection is secure. HTTP and broken HTTPS show "Not secure". `chrome://` pages show a product chip, and local files show a file indicator. Passive mixed content is upgraded to HTTPS automatically; if insecure content is displayed anyway, the level drops to a warning. 6.2 check: the four scenarios, using a mixed-content case that actually displays. | `components/security_state/core/security_state.cc`; `components/security_state/core/security_state_unittest.cc`; `chrome/browser/ssl/security_state_tab_helper_browsertest.cc` | — |
| Certificate details | met by Chromium | Page info shows the connection state and opens a certificate viewer with the subject, issuer, validity dates and SHA-256 fingerprint. | `chrome/browser/ui/views/page_info/`; `chrome/browser/ui/webui/certificate_viewer/` | — |
| Certificate error interstitial | customize | Chromium blocks the page with a browser-owned interstitial that names the host and the error, and proceeding needs "Advanced" and then "Proceed". It blocks subresources with bad certificates without an interstitial, and it offers no proceed option for HSTS hosts. Difference: Chromium remembers a proceed decision for up to 7 days (`kCertErrorBypassExpirationInSeconds = 604800`), not only for the session; check whether the decision survives a restart. Needed: limit the decision to the session (configuration or small patch), or accept Chromium's behavior. | `components/security_interstitials/content/stateful_ssl_host_state_delegate.cc`; `chrome/browser/ssl/ssl_browsertest.cc` | `add-security-hardening` |
| HTTPS-first upgrade | customize | HTTPS-Upgrades, on by default, tries HTTPS first for public hosts and exempts local hosts and private addresses, but it falls back to HTTP silently. The warning before HTTP comes from HTTPS-First Mode, which a fresh profile does not turn on: its balanced mode exists, but `kHttpsFirstBalancedModeAutoEnable` is off by default. A "continue" decision lasts 15 days, not the session. Needed: turn on HTTPS-First Mode by default (configuration). Choose between strict mode and balanced mode, which skips the warning where HTTPS cannot reasonably be expected. Also decide how long a bypass lasts. | `chrome/browser/ssl/https_upgrades_util.cc` (`IsBalancedModeEnabled`); `chrome/common/chrome_features.cc`; `components/security_interstitials/content/stateful_ssl_host_state_delegate.cc` | `add-security-hardening` |

## 10. safe-browsing

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Reputation checking enabled by default | customize | This was written for SmartScreen in WebView2. In the fork, Chromium's Safe Browsing code performs the checks, but Google's lookups are off (D4) and no provider has been chosen (task 0.4(e)). Needed: integrate the chosen provider (Web Risk, a Google agreement or another feed) and turn protection on by default. The scenario "Operating system disables the service" is SmartScreen-specific and is dropped. | `components/safe_browsing/`; `chrome/browser/safe_browsing/` | `add-phishing-protection` (blocked on 0.4(e)) |
| Warning page | customize | Chromium's Safe Browsing interstitial names the host and the threat, with "Back to safety" as its primary action, but it appears only when a provider supplies verdicts. Needed: provider integration, then reuse of Chromium's interstitial. Check its behavior for a flagged subframe against the scenario. | `components/security_interstitials/`; `components/safe_browsing/` | `add-phishing-protection` |
| Reputation setting change applies to all tabs | customize | Chromium's Safe Browsing preference applies to the next check in every tab, but there is no provider to check against yet. Needed: provider integration; then verify the scenario. | `components/safe_browsing/`; `chrome/browser/safe_browsing/` | `add-phishing-protection` |
| Privacy disclosure | customize | Chromium's security settings describe Google Safe Browsing. Needed: disclosure text and a link to the privacy statement of the chosen provider, in Vietnamese and English. | `chrome/browser/resources/settings/privacy_page/security/` | `add-phishing-protection` |
| Platforms without a reputation service | customize | This now applies to every platform until a provider exists. Superseded by `background-connections/unavailable-services-shown-as-unavailable#phishing-protection-without-a-provider`, together with D4: builds stay internal until a provider is chosen. Needed: an "unavailable" state in settings with no switch that looks enabled, and page info that implies no check. | `chrome/browser/resources/settings/privacy_page/security/security_page.ts`; `components/page_info/` | this change: tasks 3.1, 3.2 |

## 11. site-permissions

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Deny sensitive permissions by default | drop | This was an interim rule, "until per-site permission prompts are specified" (`add-permission-prompts`). Chromium already provides browser-owned prompts, per-origin decisions and a management page, all of which the fork keeps (D2). Denying every request would break video calls, maps and notifications for no remaining reason. Any VietBrowser permission defaults that differ from Chromium's belong to the re-planned `add-permission-prompts`. | `components/permissions/` | — |
| Denied permission indicator | met by Chromium | When a permission is blocked, the omnibox shows an icon for it, for example a crossed-out location icon, and the icon's bubble explains what was blocked. The icon is removed when the tab navigates to another site. Note: requests from iframes are attributed to the top-level site (see "Permission decisions are origin-scoped"). | `chrome/browser/ui/views/location_bar/content_setting_image_view.cc`; `components/content_settings/` | — |
| Permissions never granted by web content | met by Chromium | Permission prompts are browser-owned Views bubbles outside the page. Synthetic events from the page cannot click them, and no page action grants a permission. | `components/permissions/permission_request_manager.cc`; `components/permissions/permission_request_manager_unittest.cc`; `chrome/browser/ui/views/permissions/` | — |
| Permission decisions are origin-scoped | customize | Decision only. Chromium stores decisions per origin, but it follows the web platform's permission delegation. An iframe may use a permission only if the embedding page allows it (Permissions Policy), and the prompt and the decision belong to the top-level origin. The indicator therefore names `https://a.example`, not `https://b.example`. Users and policies can also create exceptions for patterns such as `[*.]example.com`. Accept Chromium's model (expected; it is the web standard). | `components/permissions/`; `components/content_settings/` | `add-baseline-specs` |

## 12. localization

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Supported UI languages | customize | Superseded by `localization/supported-ui-languages`. Chromium's catalogs include Vietnamese translations, including error and warning pages. VietBrowser limits the build to `vi` and `en-US`, adds its own strings to both catalogs, checks that both are complete, and runs the string audit. | `build/config/locales.gni`; `chrome/app/generated_resources.grd` | this change: tasks 4.1, 2.4 |
| Initial language selection | customize | Superseded by `localization/first-run-language-from-the-operating-system` and `localization/changing-the-interface-language`. Chromium takes the locale from the operating system and falls back to `en-US`. A small hook applies the rule "Vietnamese if listed before English" (D6). | `ui/base/l10n/l10n_util.cc`; `ui/base/l10n/l10n_util_unittest.cc` | this change: tasks 4.2, 4.3 |
| Content language preference | customize | Superseded by `localization/content-language-preference`. Chromium builds `Accept-Language` from the user's language list, whose default comes from the locale's resources. VietBrowser sets that default to Vietnamese and English, in the order of the interface language. | `components/language/core/browser/` | this change: task 4.4 |
| Vietnamese input in browser UI | customize | Superseded by `localization/vietnamese-input-in-browser-fields`. Chromium's text fields support input-method composition, but Telex tools such as Unikey and EVKey are reported to conflict with inline autocomplete in the address bar (design F-9). Needed: reproduce and fix the problem (D6), and record gate F9. | `ui/base/ime/`; `chrome/browser/ui/views/omnibox/omnibox_view_views.cc`; `ui/views/controls/textfield/textfield.cc` | this change: task 4.5 |
| Unicode normalization | customize | Chromium's history and omnibox matching code lowercases text but has no Unicode normalization step, so precomposed and decomposed Vietnamese do not match. Check that no earlier step normalizes stored titles. Needed: NFC normalization in the same places as diacritic folding. | `components/omnibox/browser/in_memory_url_index_types.cc`; `components/query_parser/query_parser.cc` | `add-vietnamese-text-matching` |
| Locale-aware formatting | met by Chromium | Chromium formats dates, times and numbers with ICU for the interface locale, including the dates on `chrome://history`. | `base/i18n/time_formatting.cc`; `base/i18n/time_formatting_unittest.cc` | — |

## 13. accessibility

| Requirement | Classification | Reason | Chromium reference | Follow-up |
|---|---|---|---|---|
| Keyboard operability | met by Chromium | Chromium's Views UI and WebUI pages can be operated by keyboard and show focus rings. F6 cycles through the toolbar, the tab strip and the web content (`GetAccessiblePanes`). In the tab strip, arrow keys move between tabs and Enter activates a tab. The arrow keys also stop on each tab's close button. A tab closes with Ctrl+W, from its context menu, or with its close button, which is focusable only during keyboard navigation (`ACCESSIBLE_ONLY`). VietBrowser's own UI must keep this (see "Automated accessibility checks"). 6.2 check: both scenarios. | `chrome/browser/ui/views/frame/browser_view.cc` (`GetAccessiblePanes`); `chrome/browser/ui/views/tabs/tab.cc`; `chrome/browser/ui/views/frame/browser_view_focus_interactive_uitest.cc` | — |
| Assistive technology exposure | customize | Chromium exposes each Views control's name, role and state, in the interface language, to UI Automation and IAccessible2 on Windows and to AT-SPI on Linux. Web content is exposed through Chromium's accessibility tree. Check whether a loading tab's state is announced: the scenario asks for title, selected state and loading. If it is not, add the state to the tab's accessible label. | `ui/accessibility/platform/`; `chrome/browser/ui/views/tabs/browser_tab_strip_controller.cc` (`GetAccessibleTabName`) | `add-accessibility-checks` |
| Visual accessibility | customize | Chromium has operating-system high-contrast support (`ui/native_theme/`). Windows contrast themes and 200% text scaling must still be checked on Windows, which is deferred because there is no Windows machine. VietBrowser's colors and icons must also keep WCAG 2.2 AA contrast. | `ui/native_theme/` | `add-accessibility-checks` |
| Automated accessibility checks | customize | Chromium has its own accessibility tests and checks, but none runs on VietBrowser's additions. Needed: automated checks for the views and pages VietBrowser adds, in `verify.py` or the test suite, that fail on missing names and roles. | `ui/views/accessibility/`; `chrome/browser/accessibility/` | `add-accessibility-checks` |

## Checks on the Linux branded build (task 6.2)

Date: 2026-12-11. Build: `linux-dev`, Chromium 156.0.8078.149 with VietBrowser's 28 patches. Every "met by Chromium" claim has a VietBrowser behavior check, a cited Chromium test, or both. **Result: 33 of the 34 claims hold.** "Delete history" fails and is now customize (see its row).

### How the checks ran

- **VietBrowser's checks** are in `fork/src/vietbrowser/test/carry_over_browsertest.cc` (target `vietbrowser_browser_tests`). Each test names the rows and scenarios it runs. Pages come from local test servers under made-up host names.
  - **Under X11** (Xvfb in the build container, no network), which is how Chromium runs its browser tests on Linux: 33 tests, counting the two `PRE_` parts. All passed in three runs in a row: 99 of 99, 29.5 s.
  - **Under the headless platform**: 28 passed in each of three runs (22.6 s). 5 are skipped there, never counted as passed, because a tab brought to the front stays hidden to its page under that platform: `TabOwnsItsWebContents`, `ScriptDialogs`, `PageCannotClickThePermissionPrompt`, `SiteDeletionFromHistoryPageLeavesVisits` and `CarryOverVietnameseTest.HistoryGroupedByDayInVietnamese`. They pass under X11.
  - **`fork/scripts/smoke_test.py`**, step 5 (quit): the browser's 13 processes, found before quitting, had all exited when the session ended. The log shows no crash, and the page opened just before quitting is in history. Whole test: 14 of 14 checks, 1.8 s.
- **Cited Chromium tests**, run on the same build:
  - `base_unittests`, `TimeFormattingTest.*`: 17 of 17.
  - `components_unittests`, the suites for preferences, the JSON preference store, address-bar input, the IDN spoof checker, search URL templates, the history backend, the permission request manager and the security state: 374 of 374.
  - `unit_tests`, `TabStripModelTest`, the accelerator table and the omnibox view, including `OmniboxViewViewsTest.Emphasis`: 321 of 321.
  - `browser_tests`, 23 suites (filter in the 6.2 record of `docs/architecture/fork-gates.md`): 823 tests, 818 reported as passed. 781 passed under the headless platform, and 37 of the 42 that failed there passed under X11. The launcher reports a skipped test as passed. The 5 that did not pass do not test a carry-over claim:
    - `DownloadTest.DownloadHistoryCheck` expects a "maybe dangerous" verdict from download reputation checks. These are off in VietBrowser until a provider exists (D4).
    - Four password-reuse tests crash in their own set-up, in the call that sets the password protection service's state, before they check anything: `PageInfoBubbleViewBrowserTest.VerifyEnterprisePasswordReusePageInfoBubble`, `PageInfoBubbleViewBrowserTest.VerifySavedPasswordReusePageInfoBubble`, `SecurityStateTabHelperTest.VerifyEnterprisePasswordReuseMaliciousContentAndSecurityLevel` and `SecurityStateTabHelperTest.VerifySignInPasswordReuseMaliciousContentAndSecurityLevel`. They test password-reuse warnings, which VietBrowser changes (task 3.1 and patch 0018). The cause was not investigated in this task.

### Row by row

"VB" names a test in `carry_over_browsertest.cc` (class `CarryOverTest` unless shown). "X11" marks a test skipped under the headless platform.

| Row | VietBrowser check | Cited Chromium tests | What the check saw |
|---|---|---|---|
| trust-boundaries / Trust zones | VB `WebPageCannotReachSettings` | `ChromeSecurityExploitBrowserTest*` | A page cannot open `chrome://settings` by navigating, by a popup or in a frame, and has no `chrome.send`. Typed in the address bar, the page opens in a process with WebUI rights |
| trust-boundaries / Web content has no native bridge | VB `NoBridgeInPageOrCrossSiteFrame` | — | A page and its cross-site frame, in another process, find no `chrome.send`, Mojo or other bridge; `window.chrome` has only `app`, `csi` and `loadTimes` |
| trust-boundaries / Browser chrome isolation | VB `TitleMarkupShownAsText` | — | A title made of markup shows as text in the tab strip, and its script does not run |
| trust-boundaries / Separate engine environments | VB `InternalPageStorageNotVisibleToPages` | — | A value stored by `chrome://settings` is not visible to web origins, whose processes may not read its data |
| trust-boundaries / Internal pages are scoped | VB `WebPageCannotReachSettings`, `HistoryPageHasNoSettingsApi` | `ChromeURLDataManager*` | `chrome://history` gets no settings API; `chrome://settings` gets `settingsPrivate` |
| engine-host / Web view per tab | VB `TabOwnsItsWebContents` (X11) | `TabStripModelTest.*` | Each tab has its own page; only the active one is visible; closing a tab destroys its page |
| browser-shell / Browser windows | VB `NewWindowAndClosingItsLastTab` | `BrowserTest.*` | A new window opens with the new-tab page; closing its last tab closes it |
| browser-shell / Fullscreen exit affordance | VB `FullscreenNoticeNamesOriginAndEscExits` | `ExclusiveAccessBubbleViewsTest.*` | Notice "http://fullscreen.test:… – To exit full screen, press Esc"; Esc exits and the toolbar returns |
| browser-shell / Keyboard shortcuts | VB `KeyboardShortcuts` | `AcceleratorTableTest.*`, `GetAcceleratorListTest.*`, `BrowserCommandControllerBrowserTest.*` | All 17 listed shortcuts are in the table. Ctrl+T opens a tab from a page that cancels every key, and the page sees none of it. Ctrl+L moves the focus to the address bar, text selected |
| browser-shell / Graceful shutdown | VB `VisitJustBeforeExitIsKept`; smoke test step 5 | — | The visit made just before exit is in history after relaunch; every browser process exits |
| tab-management / Activate tab | VB `UnsubmittedAddressKeptPerTab` | — | Unsubmitted address-bar text comes back with its tab |
| tab-management / Close tab | VB `ClosingTabsAndBeforeUnload` | `TabStripModelTest.*`, `UnloadTest.*` | Closing the middle tab activates the right one, closing the rightmost the left one. "Leave site?" appears; Cancel keeps the tab and Leave closes it |
| tab-management / New window requests from pages | VB `NewWindowRequestsFromPages` | `PopupBlockerBrowserTest.*` | A new-window link opens a foreground tab right of its opener; a sign-in popup reaches its opener with `postMessage`; `window.open` without a gesture is blocked and the blocked-popup icon shows |
| navigation / History navigation controls | VB `HistoryNavigationControls` | `BrowserCommandsTest.*` | Back and forward follow session history; the reload button shows stop while loading; Home goes to the home page |
| navigation / Load state reporting | VB `LoadStateReporting` | — | The tab shows loading until the load stops; a same-document navigation updates the address and back with no loading indicator |
| navigation / Navigation error pages | VB `ErrorPageKeepsAddressAndIsNotSecure` | `DNSErrorPageTest.*`, `ErrorPageOfflineTest*`, `ErrorPageAutoReloadTest.AutoReload` | The error page keeps the address and is not secure. Online: the name and a Reload button. Without a network: the offline page |
| navigation / Downloads before download management | VB `DownloadIsSavedAndNotOpened` | `DownloadTest.*` | The file is saved to the download folder and not opened |
| navigation / Browser-owned script dialogs | VB `ScriptDialogs` (X11) | `JavaScriptDialogTest.*` | Dialog titled "hop-thoai.test:… says"; a background tab's alert waits until the tab is shown |
| omnibox / Input classification | VB `AddressBarInputClassification` | `AutocompleteInputTest.*`, `IDNSpoofChecker*` | The nine inputs classify as the scenarios say; `tênmiền.vn` shows in Unicode, and a Latin and Cyrillic mix shows as punycode |
| omnibox / Default scheme is HTTPS | VB `AddressBarInputClassification` | — | `vnexpress.net/title1.html` typed and submitted loads over HTTPS |
| omnibox / Search engine query construction | VB `AddressBarInputClassification` | `TemplateURLTest.*` | "phở bò" is sent as UTF-8 (`ph%E1%BB%9F`, `b%C3%B2`); after the default engine changes, its template is used |
| omnibox / Omnibox display | VB `AddressBarDisplay` | `OmniboxViewViewsTest.Emphasis`, `OmniboxViewTest.*` | A navigation that has not committed does not change the address shown |
| browsing-history / History page | VB `CarryOverVietnameseTest.HistoryGroupedByDayInVietnamese` (X11) | `HistoryTest.*`, `HistoryListTest.*` | Newest first, under "Hôm nay - Thứ Sáu, 11 tháng 12, 2026" and "Hôm qua - Thứ Năm, 10 tháng 12, 2026" |
| browsing-history / Delete history | VB `DeletingHistory`; `SiteDeletionFromHistoryPageLeavesVisits` (X11) | `BrowsingDataRemoverBrowserTest.*`, `HistoryBackendTest.*` | **Fails, now customize.** The three scenarios pass. Deleting a site from the history page: 150 entries loaded, 150 selected and deleted, 50 of 200 visits left. VietBrowser's "Delete all from this site" (patch 0031, 2026-12-12): 0 of 200 left, `HistorySiteDeletionTest.*` (X11; Windows 11 test virtual machine, 2026-12-13) |
| browsing-history / Engine browsing data cleared with history | VB `DeletingHistory` | `BrowsingDataRemoverBrowserTest.*` | All-time deletion with cookies removes the site's cookie |
| browser-settings / Typed settings with defaults | VB `DefaultsOnFirstRun` | `PrefServiceTest.*` | Home-page preferences are at their defaults; the search engine comes from the built-in list |
| browser-settings / Persistence and change notification | VB `SettingsSurviveRestart` | `JsonPrefStore*` | A change shows the Home button in both windows and survives a restart |
| browser-settings / Settings file resilience | VB `CarryOverCorruptPreferencesTest.CorruptFileIsSetAsideAndDefaultsUsed`, `CarryOverUnknownPreferenceTest.UnknownKeyIsKept` | `JsonPrefStore*`, `ProfileErrorBrowserTest.*` | A corrupt file is moved to `Preferences.bad` and defaults are used; an unknown key stays in the file |
| connection-security / Security state indicator | VB `SecurityStateIndicator` | `SecurityStateTest.*`, `SecurityStateTabHelperTest.*` | HTTPS is secure; HTTP shows "Not secure". An HTTP image is loaded over HTTPS and the page stays secure; with insecure content allowed, it loads over HTTP and the level drops to a warning. The indicator changes only when the next page commits |
| connection-security / Certificate details | — | `CertificateViewerUITest.*`, `PageInfoBubbleViewBrowserTest.*` | Cited tests only |
| site-permissions / Denied permission indicator | VB `BlockedLocationIndicator` | `GeolocationBrowserTest.*` | A blocked location request shows the location icon, which goes away on another site |
| site-permissions / Permissions never granted by web content | VB `PageCannotClickThePermissionPrompt` (X11) | `PermissionRequestManager*`, `PermissionRequestManagerBrowserTest.*` | Clicks and Enter from the page leave the prompt open and the permission unanswered |
| localization / Locale-aware formatting | VB `CarryOverVietnameseTest.HistoryGroupedByDayInVietnamese` (X11) | `TimeFormattingTest.*` | History dates in Vietnamese, as above |
| accessibility / Keyboard operability | VB `KeyboardOperability` | — | F6: toolbar, tab strip, web content and back. In the tab strip the right arrow goes tab 0, its close button, tab 1; Enter activates tab 1 |

## Follow-up changes

Customize items grouped by follow-up change. A row that names more than one follow-up is listed under each, so the counts below add up to more than 39. "New" means the name is proposed here and is not yet on the roadmap; task 6.3 decides the final list.

- **This change, `establish-chromium-fork`**: 7 items (6 primary).
  - engine-host "Platform engine adapters" (tasks 2.5, 2.6, 7.1-7.5, 8.2)
  - browser-settings "Foundation settings" (tasks 3.2, 4.3; secondary)
  - safe-browsing "Platforms without a reputation service" (tasks 3.1, 3.2)
  - localization "Supported UI languages" (tasks 4.1, 2.4)
  - localization "Initial language selection" (tasks 4.2, 4.3)
  - localization "Content language preference" (task 4.4)
  - localization "Vietnamese input in browser UI" (task 4.5, gate F9)
- **`add-security-hardening`** (new): 7 items. Security defaults where Chromium is more permissive than the paused specs.
  - trust-boundaries "Forbidden engine configuration"
  - browser-shell "Single application instance"
  - navigation "Navigate to URL"
  - navigation "External protocol handling"
  - browser-settings "Validation on write"
  - connection-security "Certificate error interstitial"
  - connection-security "HTTPS-first upgrade"
- **`add-baseline-specs`** (new): 9 items, all decision only. It records which Chromium behaviors the owner accepts, and restates the carried-over requirements as main specs that match Chromium.
  - engine-host "Renderer failure recovery"
  - tab-management "Tab identity and state"
  - tab-management "Reorder tabs"
  - tab-management "Reopen closed tab"
  - omnibox "Keyboard interaction"
  - browsing-history "Record visits"
  - browsing-history "Durable local storage"
  - browser-settings "Settings page"
  - site-permissions "Permission decisions are origin-scoped"
- **`add-phishing-protection`** (new; blocked on owner decision 0.4(e)): 5 items.
  - safe-browsing "Reputation checking enabled by default"
  - safe-browsing "Warning page"
  - safe-browsing "Reputation setting change applies to all tabs"
  - safe-browsing "Privacy disclosure"
  - browser-settings "Security-sensitive settings require confirmation"
- **`add-performance-baseline`** (new): 4 items (2 primary). It measures VietBrowser against Chrome with Chromium's own metrics and benchmarks.
  - browser-shell "Performance instrumentation"
  - tab-management "Responsiveness with many tabs"
  - omnibox "History suggestions" (latency; secondary)
  - browsing-history "Search history" (performance; secondary)
- **`add-vietnamese-text-matching`** (new): 3 items. Folding of Vietnamese diacritics and `đ`, plus NFC normalization, in the omnibox history index and in history search.
  - omnibox "History suggestions"
  - browsing-history "Search history"
  - localization "Unicode normalization"
- **`add-accessibility-checks`** (new): 3 items.
  - accessibility "Assistive technology exposure"
  - accessibility "Visual accessibility"
  - accessibility "Automated accessibility checks"
- **`add-vietbrowser-defaults`** (new): 2 items. Default preferences and the search engine list.
  - browser-shell "Browser chrome layout"
  - browser-settings "Foundation settings"
- **`add-search-suggestions`** (capability map): 1 item, secondary. Suggestions local-only by default, with remote suggestions as an opt-in.
  - omnibox "History suggestions"
- **`add-tab-productivity`** (roadmap): 1 item.
  - tab-management "Create tab"
- **`add-history-site-deletion`** (new, from task 6.2): 1 item. A "delete all visits to this site" action on the history page.
  - browsing-history "Delete history"

## Note: the paused `add-vertical-tabs` change

The paused `add-vertical-tabs` change is not one of the 13 foundation specs, so it has no rows in the matrix. Chromium 156 already contains vertical-tabs code in `chrome/browser/ui/vertical_tabs/` and `chrome/browser/ui/views/tabs/vertical/`, and `BrowserView` includes a vertical tab strip region in its F6 pane cycle (`GetAccessiblePanes`). This review has not checked whether that code is enabled by default, or how much of the proposal it meets. The proposal relies on the Tauri chrome layout protocol and needs revision (task 0.2). Task 6.3 should re-plan it as a customization of Chromium's vertical tabs.

## Verification

`tools/check_carry_over.py` reads every `### Requirement:` header in the 13 paused spec files. It then checks four things in this document:

- each header appears exactly once, in the section of its own capability;
- every row has one of the three classifications, a reason and a Chromium reference ("—" only for drop rows), and every customize row names a follow-up;
- every row names a real paused requirement;
- the summary table matches the rows.

```
python3 tools/check_carry_over.py                      # paused specs in ../wb_old
python3 tools/check_carry_over.py --wb-old /path/to/wb_old
```

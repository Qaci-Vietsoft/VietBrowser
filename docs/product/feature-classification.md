# Feature classification: previous product requirements on the Chromium fork

Date: 2026-12-09. Change: `establish-chromium-fork` (input to task 6.3). Status: draft for owner review.

## Purpose

VietBrowser moved from a Tauri + WebView2 shell to a fork of Chromium on 2026-12-09 (design D1). This document gives every feature of the previous product requirements one class, so the capability map and the roadmap can be re-planned from it. It covers:

- every capability row of the old capability map's inventory (sections A-G);
- the old non-functional requirements;
- the requirements of the paused non-foundation changes (`add-vertical-tabs`, `spike-mobile-apps`).

The 82 requirements of the paused foundation are classified in [requirements-carry-over.md](requirements-carry-over.md) and are not repeated here (see [The 82 foundation requirements](#the-82-foundation-requirements)).

## Sources

| Code | File | Notes |
|---|---|---|
| OM | `../wb_old/docs/product/capability-map.md` | Identical to `git show HEAD:docs/product/capability-map.md` in this repository. §2.A-§2.G is the inventory, §3 the non-functional requirements |
| VT | `../wb_old/openspec/changes/add-vertical-tabs/specs/vertical-tabs/spec.md` | 14 requirements; the proposal is marked "needs revision" |
| MS | `../wb_old/openspec/changes/spike-mobile-apps/proposal.md` | A spike with no requirements (`skip_specs`); its two product features are listed |
| — | `../wb_old/openspec/changes/archive/` | Empty (only `.gitkeep`); nothing to classify |

Chromium references are paths in the M156 checkout (`156.0.8078.149`, the pinned version). Each path was confirmed to exist in that checkout on 2026-12-09.

## Classes

| Class | Meaning |
|---|---|
| **Inherited** | Chromium already provides it; we ship it as is, possibly with branding only |
| **Customize** | Chromium provides it, but we change defaults, UI, strings or behavior with a patch or overlay code |
| **New development** | No Chromium feature provides it; we write it |
| **External service** | It cannot work without a service someone must operate, buy or contract (a server, a provider, an agreement, a licence), even if code is also needed |
| **Deferred** | Not planned for MVP or V1, or waiting on a spike or owner decision with no planned delivery |

**Precedence rule.** When a feature fits more than one class, it takes the first that applies, in this order: **Deferred, External service, New development, Customize, Inherited.** For example, phishing protection needs code changes (Customize) and a provider (External service), so it is External service.

**Rules used in this document:**

- **Deferred depends on the release split.** MVP, V1 and Future are a proposal [P] in [capability-map.md](capability-map.md). A Deferred row names the class it would have if the owner moved it into MVP or V1 ("otherwise ...").
- **Decision-only differences do not change the class.** Where Chromium differs from the previous text but no code is expected (the carry-over's "decision only"), the row is classed by the expected outcome, accepting Chromium's behavior. If the owner asks for a patch, the row becomes Customize.
- **Waits on** names an owner decision from [fork-decisions.md](../architecture/fork-decisions.md) (0.4(a)-(i)), an open question of [capability-map.md](capability-map.md) (Q1-Q11), or a terms-review item ([fork-terms-review.md](../architecture/fork-terms-review.md)).

**Labels:**

- **[K]**: documented in Chromium's source or docs, not yet checked on our build. Task 6.2 checks every Inherited claim.
- **[L]**: checked on our Linux development build; [fork-gates.md](../architecture/fork-gates.md) records the check (the gate is named). Windows and macOS are not checked yet (gates F6, F7 `DEFERRED`).
- **[P]**: proposed, for the owner to confirm. **[A]**: assumption.

## Summary

Counts per class, per section. The added rows at the end of this document are not counted.

| Section | Rows | Inherited | Customize | New development | External service | Deferred |
|---|---|---|---|---|---|---|
| A. Core browsing | 19 | 13 | 5 | 1 | 0 | 0 |
| B. User data | 9 | 4 | 3 | 1 | 0 | 1 |
| C. Privacy and security | 10 | 4 | 3 | 0 | 3 | 0 |
| D. Extensions and utilities | 6 | 3 | 1 | 1 | 1 | 0 |
| E. AI assistant | 5 | 0 | 0 | 1 | 2 | 2 |
| F. Store ecosystem | 5 | 0 | 0 | 0 | 0 | 5 |
| G. Cross-cutting and platform | 10 | 1 | 7 | 0 | 2 | 0 |
| **Old map inventory (A-G)** | **64** | **25** | **19** | **4** | **8** | **8** |
| Non-functional requirements | 12 | 5 | 4 | 1 | 2 | 0 |
| `add-vertical-tabs` | 14 | 9 | 5 | 0 | 0 | 0 |
| `spike-mobile-apps` | 2 | 0 | 0 | 0 | 0 | 2 |
| **Total** | **92** | **39** | **28** | **5** | **10** | **10** |

Of the 39 Inherited rows, 2 are [L] (checked on Linux) and 37 are [K].

## The 82 foundation requirements

[requirements-carry-over.md](requirements-carry-over.md) (task 6.1) classifies the 82 requirements of the 13 paused foundation specs as met by Chromium (34), customize (38) or drop (10). Its classes map onto the five classes as follows:

| Carry-over class | Class here | Rows | How |
|---|---|---|---|
| met by Chromium | Inherited [K] | 34 | Each claim is checked in task 6.2; a failed claim moves to Customize |
| customize | Customize | 23 | A patch, a default, overlay code or a measurement setup |
| customize | New development | 1 | accessibility "Automated accessibility checks": our own checks for our own UI |
| customize | External service | 5 | The four safe-browsing rows of `add-phishing-protection` and browser-settings "Security-sensitive settings require confirmation": they wait for a phishing-protection provider (0.4(e)) |
| customize ("decision only") | Inherited, once accepted | 9 | The owner accepts Chromium's behavior in `add-baseline-specs` (expected), or asks for a patch (then Customize) |
| drop | Not a product feature | 10 | Tauri or WebView2 architecture that no longer exists |

## A. Core browsing (OM §2.A)

| Feature | Source | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|---|
| Chromium rendering | OM §2.A | Inherited [L] | The engine is Chromium itself; the vanilla and branded Linux builds opened test pages (gates F1, F2). | `content/`; `third_party/blink/` | 0.4(a) for Windows and macOS |
| Tabs and windows; webview lifecycle | OM §2.A | Inherited [L] | Chromium's tab strip and windows, one WebContents per tab; the F2 smoke test opened a second tab and a second window on Linux. The new-tab position is an open decision (carry-over "Create tab"). | `chrome/browser/ui/tabs/tab_strip_model.cc`; `chrome/browser/ui/browser.cc` | — |
| Unified address/search bar; URL vs query | OM §2.A | Customize | Chromium classifies input, but typed `javascript:` runs as script (`add-security-hardening`) and Telex input with inline autocomplete needs a fix (task 4.5, gate F9). | `components/omnibox/browser/autocomplete_input.cc`; `chrome/browser/ui/views/omnibox/omnibox_view_views.cc` | — |
| History-based suggestions | OM §2.A | Customize | Chromium suggests from local history, but matching does not fold Vietnamese diacritics or `đ` (`add-vietnamese-text-matching`). | `components/omnibox/browser/history_quick_provider.cc`; `components/omnibox/browser/url_index_private_data.cc` | — |
| Remote search suggestions | OM §2.A | Customize | Chromium sends typed text to the search engine's suggestion service by default (`search.suggest_enabled` is registered `true`); the previous requirement asks for an opt-in. Task 3.8 turns off the new-tab page's suggestion prefetch and the search-engine preconnect. | `chrome/browser/profiles/profile.cc`; `components/omnibox/browser/search_provider.cc` | — |
| Back/forward/reload/stop/home; load state | OM §2.A | Customize | All controls exist, but the Home button is hidden by default (`kShowHomeButton`); the default changes, or the owner drops Home from the requirement. | `chrome/browser/ui/browser_ui_prefs.cc`; `chrome/browser/ui/browser_commands.cc` | — |
| Find in page | OM §2.A | Inherited [K] | Chromium's find bar. 6.2 should check how it matches Vietnamese diacritics. | `chrome/browser/ui/find_bar/`; `components/find_in_page/` | — |
| Page zoom with per-site preference | OM §2.A | Inherited [K] | Chromium stores the zoom level per host by default. | `components/zoom/` | — |
| Reader mode | OM §2.A | Inherited [K] | Chromium's reading mode shows the article in a side panel. 6.2 should check it on Vietnamese news sites, and that it works without Google services. | `chrome/browser/ui/read_anything/` | — |
| PDF viewing | OM §2.A | Inherited [K] | Chromium's built-in PDF viewer. | `pdf/`; `chrome/browser/pdf/` | — |
| Session restore and crash recovery | OM §2.A | Inherited [K] | Chromium restores the last session on request and offers to restore after a crash. Making "continue where you left off" the default is a decision for `add-vietbrowser-defaults`. | `chrome/browser/sessions/session_restore.cc` | — |
| Recently closed tabs (session) | OM §2.A | Inherited [K] | Ctrl+Shift+T and the recent-tabs menu keep 25 entries; the list can survive a restart (carry-over "Reopen closed tab", decision only). | `components/sessions/core/tab_restore_service_helper.h` | — |
| Pinned tabs, tab search | OM §2.A | Inherited [K] | Chromium has both. Tab search's AI tab organization depends on Google services; 6.2 should check that it is not offered. | `chrome/browser/ui/tabs/tab_strip_model.cc`; `chrome/browser/ui/webui/tab_search/` | — |
| Tab groups | OM §2.A | Inherited [K] | Chromium's tab groups; saving groups across devices needs sync, which is off. | `components/tab_groups/` | — |
| Command palette | OM §2.A | New development | Chromium has no command palette: its experimental "Commander" is no longer in the source. Tab search is the nearest feature. | — (nearest: `chrome/browser/ui/webui/tab_search/`) | — |
| Keyboard shortcuts | OM §2.A | Inherited [K] | Chromium's accelerator table has every listed shortcut (carry-over browser-shell "Keyboard shortcuts"). | `chrome/browser/ui/accelerator_table.cc` | — |
| New tab page customization | OM §2.A | Customize | Chromium's new-tab page exists and its Google content is already off (task 3.1, recorded). A VietBrowser page with its own shortcuts and backgrounds is overlay work; Chromium's background collections come from a Google service [K]. | `chrome/browser/ui/webui/new_tab_page/`; `chrome/browser/new_tab_page/` | — |
| Tab suspension / memory policy | OM §2.A | Inherited [K] | Chromium's Memory Saver discards inactive tabs, and background tabs are throttled. | `chrome/browser/performance_manager/policies/memory_saver_mode_policy.cc` | — |
| Error pages, offline behavior | OM §2.A | Inherited [K] | Chromium's localized network error pages (carry-over navigation "Navigation error pages"). | `components/error_page/` | — |

## B. User data (OM §2.B)

| Feature | Source | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|---|
| Browsing history + FTS search | OM §2.B | Customize | `chrome://history` and its search exist, but search does not fold diacritics or `đ`, and does not normalize Unicode (`add-vietnamese-text-matching`). | `components/query_parser/query_parser.cc`; `components/history/core/browser/` | — |
| Bookmarks with folders | OM §2.B | Inherited [K] | Chromium's bookmarks, bookmark manager and omnibox bookmark suggestions. | `components/bookmarks/`; `components/omnibox/browser/bookmark_provider.cc` | — |
| Downloads: progress, pause, resume, cancel | OM §2.B | Inherited [K] | Chromium's download manager covers all of this. Download reputation checks wait for the phishing-protection provider. | `chrome/browser/download/` | 0.4(e), download checks only |
| Password saving | OM §2.B | Customize | Chromium's password manager stores passwords on the device. Its Google leak check is turned off without a key and shown as unavailable (task 3.7, recorded on Linux). | `components/password_manager/`; `components/password_manager/core/browser/leak_detection/` | — |
| Form autofill | OM §2.B | Customize | Chromium's address and form autofill works on the device, but it sends form queries to Google's Autofill server even without a key (recorded in fork-gates.md, task 3.7 record); task 3.8 turns them off. | `components/autofill/` | — |
| Multiple isolated profiles | OM §2.B | Inherited [K] | Chromium's profiles and profile picker. Profiles cannot link to a Google account, because browser sign-in is off (task 3.1). | `chrome/browser/profiles/` | — |
| Sync bookmarks/history/tabs, E2E protected | OM §2.B | Deferred | Future [P], and waits on who runs the backend (Q4). Otherwise External service: Chrome Sync is reserved for Google Chrome, so Chromium's sync engine would need our own server [K]. | `components/sync/` | Q4 |
| Import from Chrome/Edge | OM §2.B | New development | Chromium imports only from Firefox, Safari, legacy Edge, Internet Explorer and bookmark files, so importing Chrome, Edge or Cốc Cốc profiles is new code. | `components/user_data_importer/common/importer_type.h`; `chrome/utility/importer/` | — |
| Export bookmarks | OM §2.B | Inherited [K] | The bookmark manager exports an HTML bookmarks file. | `chrome/browser/bookmarks/bookmark_html_writer.cc` | — |

## C. Privacy and security (OM §2.C)

| Feature | Source | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|---|
| Trust boundaries UI / content / native | OM §2.C | Inherited [K] | Chromium's process model and WebUI isolation meet the trust-boundary requirements (carry-over: 5 met, 3 dropped as Tauri-only). The forbidden-switch item is under "Sandboxing" below. | `content/browser/security/cpsp/`; `content/browser/webui/` | — |
| Private browsing | OM §2.C | Inherited [K] | Chromium's Incognito windows use an off-the-record profile. Any VietBrowser data store added later must respect it. | `chrome/browser/profiles/off_the_record_profile_impl.cc` | — |
| Ad and tracker blocking | OM §2.C | External service | Chromium has no general ad blocker. Blocking needs third-party filter lists under their licences and an update source, plus our engine or a recommended extension. | `components/subresource_filter/` | Q10 |
| Phishing/malware warnings | OM §2.C | External service | Chromium's Safe Browsing code and warning page exist, but Google's lookups are off and a provider is needed (D4). Until then the setting shows as unavailable (task 3.2, recorded). | `components/safe_browsing/`; `components/security_interstitials/` | 0.4(e) |
| Site permissions management | OM §2.C | Inherited [K] | Chromium's prompts, omnibox indicators and site settings; the deny-everything interim rule is dropped (carry-over). Network geolocation without a Google key is open (terms review, owner question 6). | `components/permissions/`; `components/content_settings/` | — |
| Cookies and site data management | OM §2.C | Inherited [K] | Chromium's site settings and "Delete browsing data". | `chrome/browser/resources/settings/site_settings/`; `components/browsing_data/` | — |
| HTTPS / certificate info | OM §2.C | Customize | The security indicator and certificate viewer are Chromium's, but a certificate-error bypass lasts 7 days instead of the session (`add-security-hardening`). | `components/security_interstitials/content/stateful_ssl_host_state_delegate.cc`; `chrome/browser/ui/views/page_info/` | — |
| HTTPS-first | OM §2.C | Customize | HTTPS-Upgrades falls back to HTTP silently; HTTPS-First Mode must be on by default (`add-security-hardening`). | `chrome/browser/ssl/https_upgrades_util.cc` | — |
| Sandboxing and site isolation preserved | OM §2.C | Customize | Both are on by default, but release builds accept dangerous switches. Needs a forbidden-switch and build-argument check in `verify.py` (`add-security-hardening`). | `chrome/browser/ui/startup/bad_flags_prompt.cc` | — |
| Secure app updates; runtime updates | OM §2.C | External service | The engine now ships inside VietBrowser, so every engine fix is our update. It needs an update server we run and signed packages; Chromium has updater code but no update service for forks. | `chrome/updater/`; `chrome/installer/` | 0.4(b) |

## D. Extensions and utilities (OM §2.D)

| Feature | Source | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|---|
| Browser extensions | OM §2.D | Inherited [K] | Chromium's extension system and Chrome Web Store installs are kept (D2). Extensions that call `chrome.identity.getAuthToken` fail. | `chrome/browser/extensions/`; `extensions/` | Legal advice on the store's terms (terms review §2) |
| Developer tools | OM §2.D | Customize | Chromium's DevTools, with one patch that removes a Google API key, so field data in the Performance panel is unavailable (patch 0007, task 3.1, recorded). | `chrome/browser/devtools/`; `third_party/devtools-frontend/` | — |
| Webpage translation | OM §2.D | External service | Chromium's translate UI exists, but Google's translate service is reserved for Chrome, so a provider is needed. Until then translation shows as unavailable (task 3.2, recorded). | `components/translate/` | Q9 |
| Screenshots (viewport, full page) | OM §2.D | New development | Chromium has a region screenshot flow behind `kDesktopScreenshots`, off by default, and no user-facing full-page capture. | `chrome/browser/image_editor/screenshot_flow.cc`; `chrome/browser/sharing_hub/sharing_hub_features.cc` | — |
| PWA install and app windows | OM §2.D | Inherited [K] | Chromium installs web apps into their own windows. | `chrome/browser/web_applications/` | — |
| App shortcuts and lifecycle | OM §2.D | Inherited [K] | Chromium's web-app OS integration creates shortcuts and handles launch and uninstall. | `chrome/browser/web_applications/os_integration/` | — |

## E. AI assistant (OM §2.E)

Chromium contains Google's own AI features (`chrome/browser/glic/`). They depend on Google's services and are not a base for VietBrowser's assistant [K]. Task 3.8 turns off Google's AI Mode entry points in the address bar and new-tab page.

| Feature | Source | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|---|
| Model gateway (provider-independent) | OM §2.E | External service | Needs an AI model provider, and someone must pay for inference. | — | Q3 |
| Page understanding: extract, summarize, Q&A with citations | OM §2.E | External service | Our assistant code plus a model provider through the gateway; page text can come from Chromium's accessibility tree. | `ui/accessibility/` | Q3 |
| AI safety policy (action classes, approvals, origin scope) | OM §2.E | New development | Our own policy engine, outside the model; no Chromium equivalent. | — | — |
| Agentic interaction: plan, act, verify, recover, cancel, approve | OM §2.E | Deferred | Future [P] because of its risk. Otherwise External service (a model) plus new code; Chromium's actor framework, built for Google's agent, may be reusable [K]. | `chrome/browser/actor/` | Q3 |
| Agent evaluation suite | OM §2.E | Deferred | Goes with the agent (Future [P]). Otherwise New development. | — | — |

## F. Store ecosystem (OM §2.F)

Every Store row is Future [P] and waits on the Store's role and contracts (Q1, Q5). Otherwise each is External service, except the origin allowlist (New development).

| Feature | Source | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|---|
| Google sign-in via OAuth 2.0 + PKCE (system browser) | OM §2.F | Deferred | Waits on the Store contracts. The "system browser" constraint no longer applies: VietBrowser is a full browser, so sign-in can run in an ordinary tab. | — | Q1, Q5 |
| Store app-mode windows, isolated sessions | OM §2.F | Deferred | Waits on the Store contracts. Chromium's web-app windows and profiles are a likely base [K]. | `chrome/browser/web_applications/` | Q1, Q5 |
| SSO between Store and apps; token exchange | OM §2.F | Deferred | Waits on the token-exchange contract. | — | Q5 |
| F-Coin payments via restricted interface + native confirmation | OM §2.F | Deferred | Waits on the payment contract. | — | Q5 |
| Origin allowlist for privileged Store APIs | OM §2.F | Deferred | Only useful with Store APIs; otherwise New development. | — | Q5 |

## G. Cross-cutting and platform (OM §2.G)

| Feature | Source | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|---|
| Settings framework | OM §2.G | Inherited [K] | Chromium's typed preferences and `chrome://settings`; validation of specific settings is in `add-security-hardening`. | `components/prefs/`; `chrome/browser/resources/settings/` | — |
| Default search engine | OM §2.G | Customize | Chromium's list depends on the system region (Vietnam: Google, Cốc Cốc, Brave, Bing, Naver). VietBrowser offers the Vietnam list everywhere and requires `https` in custom templates. | `third_party/search_engines_data/resources/definitions/regional_settings.json`; `components/search_engines/` | — |
| Localization (vi/en), Vietnamese IME | OM §2.G | Customize | Two locales, the first-run language hook, `Accept-Language` and the Telex fix (tasks 4.1-4.5, design D6). | `build/config/locales.gni`; `ui/base/l10n/l10n_util.cc` | — |
| Accessibility (chrome UI) | OM §2.G | Customize | Chromium's UI is accessible, but our additions need automated checks, and Windows contrast and text scaling need checks (`add-accessibility-checks`). | `ui/accessibility/`; `ui/views/accessibility/` | 0.4(a), Windows and macOS checks |
| Diagnostics and performance instrumentation | OM §2.G | Customize | Chromium records start-up and navigation timing locally; we choose the metrics and benchmarks for a baseline against Chrome (`add-performance-baseline`). | `components/startup_metric_utils/`; `tools/perf/` | — |
| Opt-in crash reporting / telemetry | OM §2.G | External service | Chromium's Crashpad client exists, but uploads need a crash server we run or buy. Both consents are off today (task 3.1, recorded). | `components/crash/`; `third_party/crashpad/` | Q8 |
| Installer, code signing | OM §2.G | External service | Chromium has installer code, but signing needs an Authenticode certificate and an Apple Developer ID with notarization. | `chrome/installer/` | 0.4(b) |
| Automated browser testing | OM §2.G | Customize | Chromium's test frameworks (`browser_tests`, ChromeDriver) plus VietBrowser's own tests, running on Linux today. | `chrome/test/chromedriver/` | 0.4(a), Windows and macOS runs |
| Enterprise policies | OM §2.G | Customize | Chromium's policy engine works, but a build that is not Chrome-branded reads Chromium's policy locations: `SOFTWARE\Policies\Chromium` on Windows and `/etc/chromium/policies` on Linux. VietBrowser needs its own. | `components/policy/tools/generate_policy_source.py` (`CHROMIUM_POLICY_KEY`); `components/policy/core/common/policy_paths.cc` | 0.4(b), publisher key |
| macOS / Linux support | OM §2.G | Customize | macOS is now a mandatory release platform and Linux a development platform (platform-support spec). One Chromium code base builds on all three; our overlay needs macOS identity and the language hook (tasks 7.2, 7.3). Signing is in "Installer, code signing". | `build/config/`; `chrome/app/` | 0.4(a), 0.4(b) |

## Non-functional requirements (OM §3)

The previous targets were relative to Edge. With the same engine, the baselines become Chrome of the same version (`add-performance-baseline`).

| Feature | Source | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|---|
| Cold start to omnibox ready | OM §3 | Inherited [K] | Same engine and start-up path as Chrome; measured against Chrome. | `components/startup_metric_utils/` | — |
| New tab to first paint | OM §3 | Inherited [K] | Chromium's new-tab page; our page changes must keep the target. | `chrome/browser/ui/webui/new_tab_page/` | — |
| Memory, 10 reference pages | OM §3 | Inherited [K] | Chromium's process model; measured against Chrome. | `tools/perf/` | — |
| Idle CPU, 10 tabs | OM §3 | Inherited [K] | Chromium throttles background tabs. | `chrome/browser/performance_manager/` | — |
| Omnibox suggestions | OM §3 | Customize | Our diacritic folding changes Chromium's history index, so the latency budget applies to our change. | `components/omnibox/browser/url_index_private_data.cc` | — |
| History search | OM §3 | Customize | The same, for history search. | `components/query_parser/query_parser.cc` | — |
| Content process recovery | OM §3 | Inherited [K] | A crashed tab shows Chromium's sad-tab page and reloads on request; other tabs keep running. | `chrome/browser/ui/views/sad_tab_view.cc` | — |
| Crash-free sessions | OM §3 | External service | Measurable only with opt-in crash reports sent to a crash server. | `components/crash/` | Q8 |
| Accessibility | OM §3 | Customize | Applies to VietBrowser's additions and colors; checked by `add-accessibility-checks`. | `ui/accessibility/` | — |
| AI summary latency / cost | OM §3 | External service | Depends on the model provider. | — | Q3 |
| Maintainability | OM §3 | New development | The Rust rule (no `unsafe`, clippy) no longer applies. Its intent becomes design D2's patch budget, reported by our `apply.py --check` and measured at rebases (gate F3). | — | — |
| Portability | OM §3 | Customize | Chromium builds on all three systems; our overlay must build and pass its tests on Windows and macOS (tasks 7.1, 7.2). | `build/config/` | 0.4(a) |

## Paused change `add-vertical-tabs` (VT)

Chromium 156 has vertical tabs of its own: a `vertical_tabs.enabled` preference (default off, so horizontal stays the default), a collapsed state and a remembered width. The paused change is re-planned as a customization of Chromium's vertical tabs. All Inherited rows are [K].

| Requirement | Source | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|---|
| Tab layout setting | VT | Inherited [K] | Chromium's preference, default horizontal; 6.2 checks which entry points exist (menu, tab strip, settings). | `chrome/browser/ui/tabs/tab_strip_prefs.cc` | — |
| Vertical tab panel | VT | Inherited [K] | Chromium's vertical tab strip region beside the content. | `chrome/browser/ui/views/frame/vertical_tab_strip_region_view.cc` | — |
| Content beside the panel | VT | Inherited [K] | The region is part of the browser view's layout. | `chrome/browser/ui/views/frame/vertical_tab_strip_region_view.cc` | — |
| Expanded and collapsed panel | VT | Customize | Chromium expands a collapsed panel on hover by default (`kVerticalTabsExpandOnHover`, `expand_on_hover_default_enabled` true). The paused proposal excluded this; the owner keeps it or the default changes. | `chrome/browser/ui/tabs/features.cc` | — |
| Panel width | VT | Inherited [K] | Chromium remembers the width (default 240 px). Its limits may differ from 180-480 px; accepting Chromium's limits is expected (decision only). | `chrome/browser/ui/tabs/vertical_tab_strip_state.h` | — |
| Narrow windows | VT | Inherited [K] | 6.2 checks Chromium's behavior in narrow windows. | `chrome/browser/ui/views/frame/vertical_tab_strip_region_view.cc` | — |
| Fullscreen in the vertical layout | VT | Inherited [K] | The panel is part of the browser chrome, which fullscreen hides. | `chrome/browser/ui/views/frame/vertical_tab_strip_region_view_browsertest.cc` | — |
| Many tabs in the panel | VT | Inherited [K] | The vertical strip has its own scroll bar. | `chrome/browser/ui/views/tabs/vertical/vertical_tab_strip_scroll_bar.cc` | — |
| Layout switch keeps state | VT | Inherited [K] | Switching modes keeps the same tab model (`VerticalTabStripRegionViewTest.SwitchModes`). | `chrome/browser/ui/views/frame/vertical_tab_strip_region_view_browsertest.cc` | — |
| Reorder in the panel | VT | Customize | Chromium moves tabs with Ctrl+Shift+PageUp and PageDown; no Ctrl+Shift+Up/Down handling was found in the vertical tab code. Accept Chromium's keys, or add them. | `chrome/browser/ui/accelerator_table.cc` | — |
| Panel keyboard operation and assistive technology exposure | VT | Customize | Up, Down, Home, End and Delete in the panel, and its accessible role, need checking and possibly fixes (`add-accessibility-checks`). | `chrome/browser/ui/views/tabs/vertical/` | — |
| Panel visual accessibility | VT | Customize | Contrast and 200% text scaling need checking on Windows (`add-accessibility-checks`). | `ui/native_theme/` | 0.4(a) |
| Panel text in the user's language | VT | Inherited [K] | Chromium's strings have Vietnamese translations, checked by the catalog check (task 4.1). "Without a restart" is superseded by `localization/changing-the-interface-language` (relaunch). | `chrome/app/generated_resources.grd` | — |
| Panel responsiveness with many tabs | VT | Customize | The 50-tab budget comes from `add-performance-baseline`. | `tools/perf/` | — |

## Paused spike `spike-mobile-apps` (MS)

| Feature | Source | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|---|
| VietBrowser for Android | MS, "Why" and "What Changes" | Deferred | The spike relied on a Tauri mobile shell and needs revision; Chromium for Android is a separate product target with its own UI [K]. | `chrome/android/` | Owner decision on a mobile track |
| VietBrowser for iOS | MS, "Why" and "What Changes" | Deferred | Browsers on iOS in Vietnam must use Apple's WebKit (MS); Chromium's iOS code is built on WebKit [K]. | `ios/chrome/` | Owner decision on a mobile track; a Mac (0.4(a)) |

## Added by the Chromium architecture

These items were not in the previous requirements. The fork makes them product features, so they are listed for the capability map. They are not counted in the summary.

| Feature | Class | Reason | Chromium reference | Waits on |
|---|---|---|---|---|
| Video and audio with open codecs | Inherited [K] | VP8, VP9, AV1 and Opus play in every Chromium build. | `media/` | — |
| Proprietary codecs (H.264, AAC) | External service | Chromium enables them only in Chrome-branded builds; shipping them needs licences. | `build/config/features.gni` (`proprietary_codecs`) | 0.4(g) |
| DRM video (Widevine) | External service | Needs a licence from Google, and the CDM comes from Google's servers. | `third_party/widevine/cdm/widevine.gni` | 0.4(f) |
| Security data updates (CRLSet, PKI metadata) | External service | Comes from Chromium's component-update service or our own server (terms review §1). | `components/component_updater/` | 0.4(d) |
| Network time | External service | Certificate error pages use Google's time service (`clients2.google.com/time`) to detect a wrong clock; keep it, run our own, or turn it off. | `components/network_time/` | 0.4(i) |
| Engine security currency | New development | Our release process and `verify.py` checks (engine-security-currency spec, tasks 5.1-5.4). | — | 0.4(c), 0.4(h) |
| Browser identity | Customize | Name, icons, about page, user-data directory, client-hints brand; done on Linux (gate F2). | patches 0001-0005 | 0.4(b) for Windows and macOS identifiers |
| Google services boundary | Customize | No keys; services off and shown as unavailable; done on Linux (tasks 3.1, 3.2, 3.7, recorded). Task 3.8 turns off the remaining requests the traffic test found (Autofill queries, accounts check, AI Mode, new-tab prefetch, search preconnect). | patches 0006-0012 | — |
| Listed background connections only | Customize | Chromium's own background fetches must match a published list; checked by the traffic test (task 3.5, gate F5, pending). | `components/component_updater/` | — |
| Google sign-in on websites | Inherited [K] | An ordinary web page; task 3.3 checks that the browser stays signed out. | — | — |
| Spell check (local dictionaries) | Inherited [K] | Hunspell with a Vietnamese dictionary. Chromium downloads dictionaries from a Google host (`redirector.gvt1.com`); keep it, proxy it, or bundle the dictionaries. | `chrome/browser/spellchecker/spellcheck_hunspell_dictionary.cc` | 0.4(i) |

## Points for the owner

Uncertainties, and places where the previous requirements conflict with the Chromium architecture:

1. **Deferred and the release split.** Ten rows are Deferred only because the proposed split puts them in Future. Moving any into MVP or V1 changes its class to the one given in its reason.
2. **Remote search suggestions.** Chromium sends typed text to the search engine by default; the previous requirement asks for an opt-in. Changing the default affects suggestion quality.
3. **Enterprise policies.** As it stands, VietBrowser would read policies meant for Chromium (Windows registry key and Linux path). Proposed: fix it before MVP. It may belong in the `browser-identity` spec.
4. **Vertical tabs.** Chromium's version has hover expansion on by default, uses different reorder keys, and needs a relaunch for a language change. The paused spec excluded or forbade all three.
5. **Import.** Chromium cannot import from Chrome, Edge or Cốc Cốc. Bookmark files still work. Import is proposed for V1; switching users may need it in MVP.
6. **Crash-free sessions** cannot be measured until crash reporting exists (proposed V1).
7. **Spell check and network time** use Google hosts without published terms for other browsers (decision 0.4(i), added on 2026-12-09).
8. **Store sign-in.** The "system browser" OAuth constraint is obsolete. Q2 (Google sign-in) is answered for websites [K], pending task 3.3.
9. **Inherited claims are unchecked.** This document was written before task 6.2. Only 2 rows have a recorded check, and only on Linux.

## Coverage check

On 2026-12-09, a throwaway script (outside the repository) compared the first column of every row in OM §2.A-§2.G and §3, at git `HEAD`, with the first column of the matching section above. Each of the 64 inventory rows and 12 non-functional rows appears exactly once, in the matching section, and every row has one of the five classes. The summary counts were recomputed from the rows and match.

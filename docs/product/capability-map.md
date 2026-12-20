# VietBrowser capability map

Status: draft for owner review. Written on 2026-12-09 for the Chromium fork (change `establish-chromium-fork`, task 6.3). Updated on 2026-12-11 with task 6.2, which checked the 34 "met by Chromium" claims of the [requirements carry-over](requirements-carry-over.md) on the Linux build: 33 hold, and "Delete history" moved to customize. Rows those checks cover are now [L]; the other Inherited rows are still [K].
The previous version, for the paused Tauri + WebView2 architecture, is in `../wb_old/docs/product/capability-map.md`.

**Legend**
- **Class**, which says what delivers the capability: Chromium (Inherited), our own code (Customize, New development), a service (External service), or later (Deferred). Definitions, the precedence rule and the reason for each class are in [feature-classification.md](feature-classification.md).
- **Release**: MVP, V1 or Future. This column is a proposal [P] for owner review (section 3).
- **Delivered by**: the OpenSpec change that owns the capability. `establish-chromium-fork` is in progress. Other names are proposed follow-up changes (see [roadmap.md](roadmap.md)).
- **Labels:**
  - **[K]**: documented in Chromium, not yet checked on our build. Proposed [P]: `add-baseline-specs` adds a check for each;
  - **[L]**: checked on the Linux development build, with a record in [fork-gates.md](../architecture/fork-gates.md), or, for carry-over claims, in [requirements-carry-over.md](requirements-carry-over.md#checks-on-the-linux-branded-build-task-62);
  - **[P]**: proposed, for the owner to confirm;
  - **[A]**: assumption.
- **0.4(x)**: an owner decision in [fork-decisions.md](../architecture/fork-decisions.md). All are open today.

## 1. Product vision [A]

A Chromium-based browser for Vietnamese users on Windows and macOS. It combines familiar browsing with Chrome's features and extensions, a complete Vietnamese interface and Vietnamese-aware search, privacy by default, an AI assistant that understands pages, and later a trusted gateway to the Store / F-Coin ecosystem.

| Segment [A] | Primary needs |
|---|---|
| General Vietnamese users | A fast, familiar browser; Vietnamese UI and input; diacritic-aware search |
| Store / F-Coin users | Single sign-on into Store apps; safe payments |
| Productivity / AI users | Summaries, Q&A, task automation |
| Organizations (later) | Policies, managed deployment |

## 2. Platforms

| Platform | Processors | Role | Status |
|---|---|---|---|
| Windows 10 and 11 | x64, ARM64 | Release platform, **mandatory for MVP** | Builds wait on 0.4(a) (gate F6); signing on 0.4(b) (gate F8) |
| macOS | Apple Silicon, Intel | Release platform, **mandatory for MVP** | Builds wait on 0.4(a) (gate F7); signing and notarization on 0.4(b) (gate F8) |
| Linux | x64 | Development and automated testing only; never released | Branded development builds since 2026-12-09 (gates F1, F2 `PASSED`) |

- The oldest supported version of each operating system is the oldest one the tracked Chromium version supports (platform-support spec).
- Every release build is signed. An unsigned build is a development build and says so on its about page.
- **Early unsigned packages:** the planned change `add-windows-macos-dev-packages` gives testers unsigned development packages for Windows and macOS after the builds exist, before signing and the installer. Its proposal is being written separately.

## 3. Releases: proposed [P], for owner review

- **MVP: the first public release.** A safe, Vietnamese-first daily browser on Windows and macOS. It contains:
  - **Chromium's features that we keep** (Inherited rows), once each has a check on our build and the Windows and macOS checks pass. Task 6.2 checked those that the carry-over covers ([L]). They cost checking, not building, so they are in MVP whatever their old priority. This includes extensions, PWAs and tab groups.
  - **Safety:**
    - security hardening;
    - phishing protection (0.4(e)) and a security-data source (0.4(d));
    - signed builds (0.4(b)), an installer and auto-update;
    - security fixes within the target time (0.4(c));
    - staffing for fork maintenance (0.4(h)).
  - **Vietnamese first:** a complete Vietnamese interface, Telex input in the address bar, diacritic-insensitive history search, and Vietnam defaults.
  - **Preconditions:**
    - the codec decision (0.4(g));
    - a Widevine decision (0.4(f));
    - a decision on Google's other key-free services, network time and spell-check dictionaries (0.4(i));
    - legal advice on the terms-review items marked "before public release".
- **V1: differentiators.** Features that set VietBrowser apart, or that replace a Google service with ours: the AI page assistant, content blocking, translation, import from other browsers, a VietBrowser new-tab page, productivity tools, a Health panel, crash reporting, and DRM video once licensed.
- **Future: ecosystem and spikes.** Store / F-Coin, sync, the AI agent and mobile apps. Every Deferred row is Future.

## 4. Feature map by area: proposed releases [P], for owner review

### A. Core browsing

| Capability | Class | Release | Delivered by | Notes |
|---|---|---|---|---|
| Chromium rendering | Inherited [L] | MVP | `establish-chromium-fork` | Linux checked (F1, F2); Windows and macOS in F6, F7 |
| Tabs and windows | Inherited [L] | MVP | `establish-chromium-fork` | F2 smoke test on Linux. New-tab position is a decision in `add-tab-productivity` |
| Address/search bar; URL vs query | Customize | MVP | `establish-chromium-fork` (task 4.5); `add-security-hardening` | Telex fix (gate F9): done on Linux (2026-12-11, patch 0030). Vietnamese typed with Unikey- and EVKey-style tools no longer doubles a letter when a suggestion is shown; Windows and macOS procedures are in `docs/quality/manual-tests.md` (task 7.4). Typed `javascript:` treated as a search [P] |
| History-based suggestions | Customize | MVP | `add-vietnamese-text-matching` | `da nang` matches `Đà Nẵng` |
| Remote search suggestions | Customize | MVP | `add-vietbrowser-defaults`; `establish-chromium-fork` (task 3.8) | Opt-in; Chromium sends typed text by default. Task 3.8 stops the new-tab prefetch and search preconnect |
| Back/forward/reload/stop/home; load state | Customize | MVP | `add-vietbrowser-defaults` | Home button shown by default [P]. Chromium's controls and load state checked on Linux (task 6.2) [L] |
| Find in page | Inherited [K] | MVP | `establish-chromium-fork` | |
| Page zoom with per-site preference | Inherited [K] | MVP | `establish-chromium-fork` | |
| Reader mode | Inherited [K] | MVP | `establish-chromium-fork` | Chromium's reading mode (side panel) |
| PDF viewing | Inherited [K] | MVP | `establish-chromium-fork` | |
| Session restore and crash recovery | Inherited [K] | MVP | `establish-chromium-fork` | Default start-up choice in `add-vietbrowser-defaults` |
| Recently closed tabs | Inherited [K] | MVP | `establish-chromium-fork` | |
| Pinned tabs, tab search | Inherited [K] | MVP | `establish-chromium-fork` | |
| Tab groups | Inherited [K] | MVP | `establish-chromium-fork` | No cross-device groups while sync is off |
| Vertical tabs | Customize | V1 | `add-vertical-tabs` (revised) | Chromium's vertical tabs are in the build [K]; V1 applies our differences |
| Command palette | New development | V1 | `add-tab-productivity` | |
| Keyboard shortcuts | Inherited [L] | MVP | `establish-chromium-fork` | Task 6.2. Ctrl+T, Ctrl+N and Ctrl+W cannot be blocked by a page; other shortcuts such as Ctrl+L reach the page first |
| New tab page customization | Customize | V1 | `add-new-tab-page` | VietBrowser's own page replaces Chromium's in the Linux build (2026-12-10): search, fixed VietSoft app tiles, an incognito card and a device-only data card. Customization is not addressed: the page has no settings, and Chromium's Customize Chrome panel changes only Chromium's page. Windows and macOS: deferred (add-new-tab-page task 5.2) |
| Tab suspension / memory policy | Inherited [K] | MVP | `establish-chromium-fork` | Memory Saver |
| Error pages, offline behavior | Inherited [L] | MVP | `establish-chromium-fork` | Task 6.2 |
| Video and audio with open codecs | Inherited [K] | MVP | `establish-chromium-fork` | VP8, VP9, AV1, Opus |
| Proprietary codecs (H.264, AAC) | External service | MVP | `add-proprietary-codecs` [P] | 0.4(g). Many sites need H.264 video [A] |
| DRM video (Widevine) | External service | V1 [P] | `add-widevine` [P] | 0.4(f) decided before MVP; ships when a licence exists |

### B. User data

| Capability | Class | Release | Delivered by | Notes |
|---|---|---|---|---|
| Browsing history and search | Customize | MVP | `add-vietnamese-text-matching`; `add-history-site-deletion` | Folds diacritics and `đ`; NFC normalization. Task 6.2: the history page deletes at most the 150 entries it has loaded, not all visits to a site. `add-history-site-deletion`, built on Linux 2026-12-12 (patch 0031): "Delete all from this site" deletes every visit to a site and its subdomains. Its browser tests also passed on Windows 11 (test virtual machine, 2026-12-13); macOS not checked |
| Bookmarks with folders | Inherited [K] | MVP | `establish-chromium-fork` | |
| Bookmark import and export (HTML file) | Inherited [K] | MVP | `establish-chromium-fork` | |
| Downloads | Inherited [L] | MVP | `establish-chromium-fork`; `add-phishing-protection` | Saved, not opened (task 6.2). Download reputation checks need 0.4(e) |
| Password manager | Customize | MVP | `establish-chromium-fork` (task 3.7) | Breach warnings unavailable without a provider; done on Linux |
| Form autofill | Customize | MVP | `establish-chromium-fork` (task 3.8) | Works on the device; form queries to Google's Autofill server turned off without a key |
| Multiple profiles | Inherited [K] | MVP | `establish-chromium-fork` | Not linked to Google accounts |
| Google sign-in on websites | Inherited [K] | MVP | `establish-chromium-fork` (task 3.3) | Browser sign-in and Chrome Sync stay off (D4) |
| Import from Chrome, Edge, Cốc Cốc | New development | V1 | `add-data-import` | Chromium imports only from Firefox, Safari and bookmark files |
| Sync, end-to-end protected | Deferred | Future | `add-sync` | Needs our own sync server; Q4 |

### C. Privacy and security

| Capability | Class | Release | Delivered by | Notes |
|---|---|---|---|---|
| Trust boundaries (UI, web content, native) | Inherited [L] | MVP | `establish-chromium-fork` | Chromium's process model and WebUI isolation (task 6.2) |
| Sandboxing and site isolation preserved | Customize | MVP | `add-security-hardening` | `verify.py` rejects forbidden switches and build arguments |
| Google services boundary | Customize | MVP | `establish-chromium-fork` (tasks 3.1-3.3, 3.7, 3.8) | No keys; services off and shown as unavailable. Done on Linux: 3.1, 3.2, 3.7 |
| Listed background connections only | Customize | MVP | `establish-chromium-fork` (task 3.5) | Traffic test, gate F5 |
| Security data updates (certificate revocation and similar) | External service | MVP | `establish-chromium-fork` (task 3.6) | 0.4(d); legal advice before public release |
| Network time (clock check on certificate errors) | External service | MVP | `establish-chromium-fork` (task 3.8) | 0.4(i): Google's time service, our own, or none |
| Private browsing | Inherited [K] | MVP | `establish-chromium-fork` | Incognito |
| Phishing and malware warnings | External service | MVP | `add-phishing-protection` | 0.4(e). Public release waits for it (D4) |
| Ad and tracker blocking | External service | V1 | `add-content-blocking` | Filter lists and an update source; Q10 |
| Site permissions | Inherited [L] | MVP | `establish-chromium-fork`; `add-baseline-specs` | Task 6.2: the blocked-permission icon, and pages cannot answer a prompt. Still to check: network geolocation without a Google key (terms review) |
| Cookies and site data | Inherited [K] | MVP | `establish-chromium-fork` | |
| HTTPS and certificate information | Customize | MVP | `add-security-hardening` | Certificate-error bypass for the session only [P] |
| HTTPS-first | Customize | MVP | `add-security-hardening` | HTTPS-First Mode on by default [P] |
| Secure app updates | External service | MVP | `add-installer-and-updates` | Our update server, signed packages; 0.4(b) |

### D. Extensions and utilities

| Capability | Class | Release | Delivered by | Notes |
|---|---|---|---|---|
| Extensions and Chrome Web Store installs | Inherited [K] | MVP | `establish-chromium-fork`; `add-extension-policy` [P] | Legal advice on the store's terms before public release; Q11 |
| Developer tools | Customize | MVP | `establish-chromium-fork` (task 3.1) | Field data in the Performance panel unavailable (no Google key) |
| Webpage translation | External service | V1 [P] | `add-translation` | Q9. Shown as unavailable until then |
| Screenshots (region, full page) | New development | V1 | `add-page-tools` | Chromium's region flow is behind a flag that is off |
| PWA install and app windows | Inherited [K] | MVP | `establish-chromium-fork` | |
| App shortcuts and lifecycle | Inherited [K] | MVP | `establish-chromium-fork` | |
| Browser health: resource use of the computer, the browser, tabs and extensions; sleeping tabs, closing duplicate tabs, clearing the cache | New development | V1 [P] | [`add-health-center`](../../openspec/changes/add-health-center/proposal.md) | Built on Linux (2026-12-16): a toolbar button and panel, a full page, an alert dot that replaces Chromium's performance alert, and a [user page](../help/health.en.md) ([Vietnamese](../help/health.vi.md)). Measures only while open; keeps and sends nothing. Tested on Windows 11 (2026-12-17, tasks 6.2 and 6.3): every test passed, no new connection, and the cost budgets met except the panel's memory at opening (54.8 MB for 50 MB). Simplified after the owner's review of 2026-12-21 (task 4.3): one card per resource with its action, each value once, one table on the page. The owner's answers, the approval of the new captures (tasks 0.1, 6.4) and macOS (task 6.5) are pending. GPU use and network speed of the whole computer are Future |

### E. AI assistant

| Capability | Class | Release | Delivered by | Notes |
|---|---|---|---|---|
| Model gateway (provider-independent) | External service | V1 | `add-model-gateway` | Q3. A development version with one provider (Claude) came with [`add-ai-page-summary`](../../openspec/changes/add-ai-page-summary/proposal.md) (2026-12-15). A second provider, users, billing and production hosting stay in `add-model-gateway` |
| Page understanding: summarize, Q&A with citations | External service | V1 | `add-ai-page-assistant`; `add-ai-page-summary` | Consent per site; Q3. The summary is built [L] on Linux and Windows 11 (2026-12-15), in development builds only: at most 5 points in Vietnamese, each with sources that jump to the passage. Release builds keep the gateway address empty until Q3. Since `add-ai-side-panel` (2026-12-18), development builds reach the summary from the AI extension's panel, as "VietBrowser AI (thử nghiệm)". Q&A and chat stay in `add-ai-page-assistant` |
| AI extension ("Tiện ích AI"): a provider's own website in a side panel, and questions about selected text | New development | V1 | [`add-ai-side-panel`](../../openspec/changes/add-ai-side-panel/proposal.md) | Built [L] on Linux (2026-12-18): a toolbar button opens the website of Claude, ChatGPT, Gemini or Perplexity in a side panel, where users sign in with their own accounts. "Hỏi Tiện ích AI" sends the selection only after consent per provider; the panel has no page button since the owner's review of 2026-12-21 (task 3.6). Nothing is loaded before the user opens the panel and chooses. Costs VietSoft nothing. The owner's answers (task 0.1), Windows 11 (task 6.2) and the sign-in run with real accounts (task 6.3) are pending |
| AI safety policy | New development | V1 | `add-ai-safety-policy` | Prerequisite for the agent |
| Agentic interaction | New development | Future | [`add-ai-agent`](../../openspec/changes/add-ai-agent/proposal.md) | High risk; behind a feature flag. Started early: built [L] on Linux and tested on Windows 11 (2026-12-18), in development builds only. Claude Code on the user's computer, under the user's own plan, controls the tabs of a "Claude" tab group through the connector `vietbrowser-agent-mcp` and a local channel. The setting "Claude điều khiển trình duyệt" is off by default; the browser asks for each connection, site, form and download, blocks banks, e-wallets, payment services and crypto exchanges, and keeps password and payment-card fields and CAPTCHAs from the agent. With Claude chosen, the AI panel first offers Claude in Chrome, Anthropic's extension, to install from the Chrome Web Store or open, with no command to type (2026-12-19; a paid Claude plan; Anthropic's rules apply to it, not VietBrowser's). [User page](../help/ai-agent.en.md) ([Vietnamese](../help/ai-agent.vi.md)). Release builds stay off until Q1, and Claude in Chrome also until Q11. Planning by VietBrowser itself and macOS are pending |
| Agent evaluation suite | Deferred | Future | `add-ai-agent` | Public benchmarks plus Vietnamese tasks |

Chromium's own AI features (`chrome/browser/glic/`) depend on Google's services and are not used [K]. Google's AI Mode entry points are turned off (task 3.8).

### F. Store ecosystem

| Capability | Class | Release | Delivered by | Notes |
|---|---|---|---|---|
| Store sign-in (OAuth 2.0 + PKCE) | Deferred | Future | `add-store-auth` | Q1, Q5. Can run in a normal tab now |
| Store app windows, isolated sessions | Deferred | Future | `add-store-app-windows` | Q1, Q5. Chromium's web-app windows are a likely base [K] |
| SSO between Store and apps | Deferred | Future | `add-store-auth` | Q5 |
| F-Coin payments with native confirmation | Deferred | Future | `add-store-payments` | Q5 |
| Origin allowlist for privileged Store APIs | Deferred | Future | `add-store-auth` | Q5 |

### G. Cross-cutting and platform

| Capability | Class | Release | Delivered by | Notes |
|---|---|---|---|---|
| Browser identity (name, icons, about page, profile folder, browser frame) | Customize | MVP | `establish-chromium-fork`, `add-vietsoft-visual-identity`, `add-vietbrowser-frame` | Done on Linux (F2). The real VietBrowser icon from the VietSoft design source replaces the placeholder in the Linux build (2026-12-10). VietBrowser's own browser frame (VietSoft line icons, a grey tab strip with a rounded active tab, a pill address bar with a Vietnamese hint, bookmarks and download buttons) is built and tested on Linux (2026-12-10); the owner reviewed the captures on 2026-12-11: no letter avatar, and VietSoft window controls and a bookmark-this-page button are not required. On Windows 11 the installed development package shows the VietBrowser icon on `chrome.exe`, the desktop shortcut and the taskbar since patch 0038 (2026-12-15). Icon checks on macOS: deferred (add-vietsoft-visual-identity task 2.2). Frame checks on Windows and macOS: deferred (add-vietbrowser-frame task 7.4, 0.4(a)). Windows and macOS identifiers: 0.4(b) |
| Settings framework | Inherited [L] | MVP | `establish-chromium-fork` | Task 6.2: defaults, persistence, a corrupt file set aside |
| Default search engine | Customize | MVP | `add-vietbrowser-defaults` | Vietnam list in every region [P] |
| Localization (vi, en) and Vietnamese input | Customize | MVP | `establish-chromium-fork` (tasks 4.1-4.5) | Done on Linux (2026-12-11): `vi` and `en-US` only; first-run language from the system; content languages; the interface language changes in settings with a relaunch that restores windows and tabs (patch 0029: Chromium offers this only on Windows); Vietnamese input in the address bar and settings search (gate F9 passed on Linux). Windows and macOS: tasks 7.1, 7.2 and 7.4 |
| Spell check (Vietnamese, English) | Inherited [K] | MVP | `establish-chromium-fork` (task 3.8) | Dictionary downloads come from a Google host: 0.4(i) |
| Accessibility | Customize | MVP | `add-accessibility-checks` | Windows checks need 0.4(a) |
| Performance baseline | Customize | MVP | `add-performance-baseline` | Against Chrome of the same version |
| Engine security currency | New development | MVP | `establish-chromium-fork` (tasks 5.1-5.4) | 0.4(c); staffing 0.4(h) |
| Installer, code signing | External service | MVP | `establish-chromium-fork` (task 7.3); `add-installer-and-updates` | 0.4(b) |
| Automated browser testing | Customize | MVP | `establish-chromium-fork` | Windows and macOS runs need 0.4(a) |
| Enterprise policies | Customize | MVP | `add-enterprise-policies` | Own policy locations [P]; today the build reads Chromium's |
| Opt-in crash reporting | External service | V1 | `add-crash-reporting` | Crash server; Q8 |
| Windows and macOS release; Linux development | Customize | MVP | `establish-chromium-fork` (tasks 7.1-7.5, 8.2); `add-windows-macos-dev-packages` | 0.4(a), 0.4(b) |
| Android and iOS apps | Deferred | Future | `spike-mobile-apps` (needs revision) | iOS requires WebKit |

**Count per release [P]:** 79 rows: MVP 56, V1 14, Future 9.

**Count per class:** Inherited 28, Customize 23, New development 8, External service 12, Deferred 8. These differ from [feature-classification.md](feature-classification.md) because some rows here are new, merged or split.

## 5. Non-functional requirements (proposed; none verified)

The engine is the same as Chrome's, so performance baselines are Chrome of the same Chromium version, not Edge.

| NFR | Proposed target [P] | Measurement | Delivered by |
|---|---|---|---|
| Cold start to address bar ready | ≤ 1.2x Chrome (median of 20) | Chromium start-up metrics, reference machines | `add-performance-baseline` |
| New tab to first paint | ≤ 1.2x Chrome | Timing markers | `add-performance-baseline` |
| Memory, 10 reference pages | ≤ 1.2x Chrome | Process-tree sampling | `add-performance-baseline` |
| Idle CPU, 10 tabs | < 1% | Performance counters | `add-performance-baseline` |
| Address bar suggestions | p95 ≤ 50 ms at 100,000 history entries | Benchmark, with Vietnamese folding on | `add-vietnamese-text-matching` |
| History search | p95 ≤ 200 ms at 100,000 entries | Benchmark | `add-vietnamese-text-matching` |
| Crashed tab recovery | ≤ 5 s to reload | Fault-injection test | `add-baseline-specs` |
| Crash-free sessions | ≥ 99.5% (from V1) | Opt-in crash reports | `add-crash-reporting` |
| Accessibility | WCAG 2.2 AA for VietBrowser's UI; no critical or serious findings | Automated checks and manual tests | `add-accessibility-checks` |
| Security fixes | Critical and High in a release within 7 days; Medium and Low within 14 days | Security release log; `verify.py` version check | `establish-chromium-fork` (0.4(c)) |
| Security update effort | Patch-level update to a verified build within 3 working days | Gate F4 | `establish-chromium-fork` |
| Rebase effort | One major rebase per tracked major; patch footprint reported | Gate F3; `apply.py --check` | `establish-chromium-fork` |
| Background connections | Only hosts on the published list | Traffic test, gate F5 | `establish-chromium-fork` |
| AI summary latency and cost | p50 ≤ 4 s; cost per summary tracked | Gateway metrics | `add-ai-page-assistant` |

## 6. Owner decisions that gate features

| Decision | Gates | Release affected |
|---|---|---|
| 0.4(a) Build machines | Windows and macOS builds (F6, F7), dev packages, Windows and macOS checks | MVP |
| 0.4(b) Publisher, identifiers, signing | Signing (F8), installer and updates, macOS bundle ID, policy locations | MVP |
| 0.4(c) Tracked channel, security-fix target | Engine security currency | MVP |
| 0.4(d) Security-data source | Security data updates (task 3.6) | MVP |
| 0.4(e) Phishing-protection provider | Phishing warnings, download checks | MVP |
| 0.4(f) Widevine licence | DRM video | Decision before MVP; delivery V1 [P] |
| 0.4(g) Proprietary codecs | H.264 and AAC playback | MVP |
| 0.4(h) Staffing for fork maintenance | Public release, after gates F3 and F4 | MVP |
| 0.4(i) Google's other key-free services | Network time, spell-check dictionary downloads; gate F5 | MVP |

## 7. Product-level open questions

| # | Question | Affects | State |
|---|---|---|---|
| Q1 | Is VietBrowser mainly a general browser or the Store ecosystem client? | Store release (Future [P]); AI agent risk appetite | Open |
| Q2 | Can Google accounts sign in inside VietBrowser? | Product viability | Answered for websites: ordinary web use [K], checked by task 3.3. Browser sign-in and Sync are off (D4) |
| Q3 | Who pays for AI inference (own key, VietBrowser backend, local models)? | `add-model-gateway` | Open |
| Q4 | Who builds and runs the sync backend; is end-to-end encryption mandatory? | `add-sync` | Open |
| Q5 | Store authentication, token exchange, origin registration and F-Coin payment contracts | All Store changes | Open |
| Q6 | Is a Windows-only release acceptable? | Platforms | Closed: Windows and macOS are both mandatory for MVP; Linux is development only |
| Q7 | Team size and target dates | Roadmap timing; 0.4(h) | Open |
| Q8 | Telemetry policy and hosting | `add-crash-reporting` | Open |
| Q9 | Which translation provider, at what cost? | `add-translation` | Open (new) |
| Q10 | Content blocking: built in (filter-list licences, update host) or a recommended extension? | `add-content-blocking` | Open (new) |
| Q11 | How do we describe Chrome Web Store support, and do we offer a setting that turns the store connection off? | `add-extension-policy` | Open (new; terms review §2) |

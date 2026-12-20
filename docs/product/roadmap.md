# VietBrowser roadmap and change decomposition

Status: draft for owner review. Written on 2026-12-09 for the Chromium fork (change `establish-chromium-fork`, task 6.3). Updated on 2026-12-11 with the results of task 6.2, on 2026-12-18 with row 34, `add-ai-side-panel`, and the early start of row 27, `add-ai-agent`, and on 2026-12-19 with Claude in Chrome in row 27.
The previous roadmap, for the paused Tauri + WebView2 architecture, is in `../wb_old/docs/product/roadmap.md`.

- **No dates or durations.** Team size and dates are unknown (capability-map Q7, decision 0.4(h)).
- Each backlog row is an OpenSpec change with its own proposal, specs and tasks. Rows that link to a proposal exist as changes; the others are proposed names.
- Row numbers are identifiers: a change added later takes the next number, whatever its milestone.
- MVP, V1 and Future are defined in [capability-map.md](capability-map.md) section 3. They are a proposal [P] for owner review. Classes are explained in [feature-classification.md](feature-classification.md).

## Milestones

```mermaid
flowchart LR
  M1L["M1-F Linux<br/>task 8.1"] --> M1R["M1-F release platforms<br/>tasks 7.1-7.5, 8.2"]
  M1L -.-> DEV["Unsigned Windows and macOS<br/>dev packages"]
  DEV -.-> M1R
  M1R --> MVP["MVP<br/>first public release"]
  MVP --> V1["V1<br/>differentiators"]
  V1 --> FUT["Future<br/>ecosystem and spikes"]
```

| Milestone | Exit criteria (each independently testable) | Waits on |
|---|---|---|
| **M1-F Linux** (task 8.1) | `verify.py` passes on the Linux development build, every check except signing. The smoke test and all VietBrowser browser tests pass. Gates F1-F5 and F9 (Linux) are `PASSED` in [fork-gates.md](../architecture/fork-gates.md). Every "met by Chromium" claim of the [carry-over](requirements-carry-over.md) has a recorded check, and failed claims have moved to customize (task 6.2: done on 2026-12-11, 33 of 34 hold) | 0.4(d) (task 3.6) and 0.4(i): gate F5 fails while their hosts are `pending` |
| **M1-F release platforms** (tasks 7.1-7.5, 8.2) | `win-x64`, `win-arm64`, `mac-arm64` and `mac-x64` build and pass the smoke test (F6, F7). The Windows installer is signed, and the macOS app is signed and notarized (F8). The traffic test, string and catalog checks, and Vietnamese input procedures pass on Windows and macOS (task 7.4). Full `verify.py` passes, and the owner has reviewed the result | 0.4(a), 0.4(b) |
| **MVP** | 1. M1-F is met: gates F1-F9 are `PASSED`.<br/>2. Every MVP change below is archived, with its acceptance met on Windows and macOS.<br/>3. Release verification passes on a release candidate for all four platform and processor combinations.<br/>4. An installed build updates itself to the next build, verified by signature, on all four combinations.<br/>5. Phishing protection is on by default; the provider's test URLs show the warning page.<br/>6. Decisions 0.4(a)-(i) are recorded as decided. Legal advice is recorded for every terms-review item marked "before public release".<br/>7. Internal testers use VietBrowser as their daily browser on Windows and macOS through at least one security release shipped within the target time, with no open P0 bug | 0.4(a)-(i); legal advice |
| **V1** | 1. Every V1 change below is archived.<br/>2. The AI page assistant answers with citations and sends nothing without per-site consent.<br/>3. Content blocking meets its page-load budget.<br/>4. Crash-free sessions, measured from opt-in reports, are ≥ 99.5% [P].<br/>5. If the Widevine licence exists, DRM test streams play on all four combinations | Q3, Q8, Q9, Q10; 0.4(f) licence |
| **Future** | Each change starts only after its question is answered and has its own exit criteria. The Store needs Q1 and Q5, sync needs Q4, the AI agent must pass its evaluation and red-team suite, and the mobile spike needs an owner-reviewed decision record | Q1, Q4, Q5; owner decision on a mobile track |

**M1-F progress, updated 2026-12-13:**
- **Gates:** F1, F2 and F9 `PASSED` on Linux (F9 on 2026-12-11; its Windows and macOS runs are task 7.4). F3 and F4 `PENDING`. F5 `PENDING`, waiting for decisions 0.4(d) and 0.4(i). F6 `PENDING`: `win-x64` passed on Windows 11 on 2026-12-13; `win-arm64` and Windows 10 are not run. F7 and F8 `DEFERRED` to 0.4(a) (Mac) and 0.4(b).
- **Done on Linux:** tasks 0.1-0.3, 0.5, 1.1-1.3, 2.1-2.6, 3.1-3.4, 3.7, 3.8, 4.1-4.5, 5.1, 5.2, and 6.1-6.3. Task 6.2 checked the 34 "met by Chromium" carry-over claims. 33 hold. "Delete history" failed and moved to customize, delivered by the new `add-history-site-deletion` (row 32).
- **Still open on Linux:** task 0.4 (owner decisions), 3.5 and 3.6 (waiting on 0.4(d) and 0.4(i)), 5.3, 5.4, 6.4 (the comparison sheet, which is not in this repository), and 8.1.
- **Deferred:** group 7 and task 8.2, waiting on Windows 10 and ARM64 machines, a Mac (0.4(a)) and 0.4(b). Task 7.1 is partly done on Windows 11 (below).
- **Windows, 2026-12-13:** decision 0.4(a) for Windows is recorded: a Windows 11 test virtual machine on the build server. The `win-x64` development build, cross-compiled on Linux, passes the smoke test (14 of 14 checks), `vietbrowser_unittests` (42 of 42) and `vietbrowser_browser_tests` (182 of 182) there. Task 7.1 and gate F6 stay open: `win-arm64`, Windows 10 and the identity scenarios (0.4(b)) are not done. The publisher in 0.4(b) is FPT; the rest of 0.4(b) and the Mac are open.
- **Other changes built on Linux, with their Linux checks complete:** `add-vietsoft-visual-identity` and `add-vietbrowser-frame` wait only on their Windows and macOS checks; `add-new-tab-page` also waits on the owner's review of its captures (its task 4.3). `add-scam-and-login-protection` is in progress.

## Change backlog

| # | Change | Milestone | Scope | Depends on | Key acceptance | Risk |
|---|---|---|---|---|---|---|
| 0 | `establish-chromium-fork` | M1-F | Fork overlay, identity, Google services boundary, localization, security currency, platform support, carry-over | 0.4(a), 0.4(b) for group 7; 0.4(d), 0.4(i) for task 3.6 and gate F5 | Tasks 8.1 and 8.2; gates F1-F9 `PASSED` | High (maintenance load; no Windows or Mac yet) |
| 1 | [`add-windows-macos-dev-packages`](../../openspec/changes/add-windows-macos-dev-packages/proposal.md) (proposed 2026-12-10) | M1-F | Unsigned development packages for Windows and macOS testers, before signing and the installer: packaging, a development identity, manifest and checksums, tester instructions in Vietnamese and English, restricted distribution; and a costed build-machine comparison for 0.4(a) | Tasks 7.1, 7.2 (0.4(a)); the packaging tool and the development identity can start now on Linux | A first round of packages for each available target reaches the named testers, with every required check passed or recorded as not run (its task 5.1) | Medium (unsigned packages trigger operating-system warnings) |
| 2 | `add-baseline-specs` | MVP | Main specs that restate the carried-over requirements against Chromium; the owner accepts or rejects the 9 decision-only behaviors. Proposed [P]: a check on our build for each Inherited capability-map row still marked [K] | 0 (task 6.2, done) | `openspec validate` passes; every requirement has our test or a cited Chromium test; no Inherited row is left at [K] | Low |
| 3 | `add-security-hardening` | MVP | Typed `javascript:`, external protocols, launch URLs, setting validation, certificate-error bypass, HTTPS-First by default, forbidden switches | 0 (F2) | Each of the 7 carry-over items has a passing test; `verify.py` fails a build with a planted forbidden switch | Medium (site compatibility; patch footprint) |
| 4 | `add-vietbrowser-defaults` | MVP | Vietnam search engine list in every region, Home button, remote suggestions as opt-in, start-up choice | 0 (F2) | A fresh profile in a non-Vietnamese region offers the Vietnam list; the traffic test shows no suggestion request while typing until the user opts in | Low |
| 5 | `add-vietnamese-text-matching` | MVP | Folding of diacritics and `đ`, plus NFC, in address-bar history matching and history search | 0 (F2); 7 | `da nang` finds `Đà Nẵng` in both; p95 budgets met at 100,000 entries | Medium (patches in hot code paths) |
| 6 | `add-accessibility-checks` | MVP | Automated checks for VietBrowser's UI; tab loading state announced; Windows contrast themes and 200% text | 0 (F2); 0.4(a) for Windows | The checks fail on a planted unnamed control; the Windows contrast procedure passes | Medium |
| 7 | `add-performance-baseline` | MVP | Baseline against Chrome of the same version: start-up, new tab, memory, idle CPU, 50-tab switching, address-bar and history latency | 0 (F2); 0.4(a) for release numbers | Numbers recorded on reference Windows and macOS machines; each NFR has a budget | Low |
| 8 | `add-phishing-protection` | MVP | Provider integration, protection on by default, warning page, disclosure, download checks, confirmation before turning it off | 0; 0.4(e) | Provider test URLs show the warning page in Vietnamese and English; the provider's host is on the connection list | High (external; cost) |
| 9 | `add-installer-and-updates` | MVP | Windows installer, macOS disk image, our update server, signed updates, rollback, "operating system too old" check | 0 (task 7.3, 0.4(b)); an update server | Update from one build to the next on all four combinations; a tampered update is rejected | High |
| 10 | `add-enterprise-policies` | MVP [P] | VietBrowser's own policy locations (today the build reads Chromium's); policy templates | 0; 0.4(b) | A policy set for Chromium does not apply to VietBrowser; one set for VietBrowser does | Low |
| 11 | `add-proprietary-codecs` [P] | MVP | H.264 and AAC in release builds | 0.4(g) | Test media plays on all four combinations; licence recorded | Medium (licence cost) |
| 12 | Decisions 0.4(d) and 0.4(i), Google's key-free services | MVP | Configure the security-data source (task 3.6 of change 0); keep, replace or turn off network time and dictionary downloads (`pending` hosts of task 3.8) | 0.4(d), 0.4(i); legal advice | `verify.py` fails without a security-data source and passes with one; the traffic test shows no `pending` host | Medium (terms) |
| 13 | `add-widevine` [P] | V1 [P] | DRM video with the Widevine CDM | 0.4(f) and a granted licence | A Widevine test stream plays on all four combinations | High (licence may be refused or delayed) |
| 14 | `add-model-gateway` | V1 | Provider-independent model access; cost metering. [`add-ai-page-summary`](../../openspec/changes/add-ai-page-summary/proposal.md) (2026-12-15) built a development gateway with one provider, Claude: it holds the key, limits requests and logs no page text. A second provider, users, billing and production hosting stay here | 0; Q3 | Two providers behind one interface | Medium |
| 15 | `add-ai-safety-policy` | V1 | Policy engine outside the model; approvals; denylist. [`add-ai-agent`](../../openspec/changes/add-ai-agent/proposal.md) (2026-12-18) built the part its agent needs, for agent tabs only: the browser's own rules, outside the model; approval of each connection, site, form and download; a denylist of banks, e-wallets, payment services and crypto exchanges; password and payment-card fields and CAPTCHA frames kept from the agent. A policy for the other AI features stays here | 0 | Sensitive actions need approval; policy tests pass | High |
| 16 | `add-ai-page-assistant` | V1 | Summaries and Q&A with citations. [`add-ai-page-summary`](../../openspec/changes/add-ai-page-summary/proposal.md) built the summary of the current page on Linux and Windows 11 (2026-12-15): at most 5 points in Vietnamese, each with sources that jump to the passage, and consent per site. Release builds have no gateway address until Q3 is answered. Q&A and chat stay here | 14, 15 | Answers cite the page; nothing is sent without per-site consent | Medium |
| 17 | `add-content-blocking` | V1 | Ad and tracker blocking | 0; Q10 | EasyList benchmark; page-load overhead within budget; list host on the connection list | High (performance; licences) |
| 18 | `add-translation` | V1 [P] | A translation provider behind Chromium's translate UI | 0; Q9 | A Vietnamese page translates to English and back; disclosure in both languages | Medium (cost) |
| 19 | `add-crash-reporting` | V1 | Opt-in crash uploads to our crash server | 0; Q8 | Off by default; reports contain no URLs or page content | Medium |
| 20 | `add-data-import` | V1 | Bookmarks and history from Chrome, Edge and Cốc Cốc | 0 | Import from each browser on Windows and macOS | Medium (passwords protected by app-bound encryption [K]) |
| 21 | [`add-new-tab-page`](../../openspec/changes/add-new-tab-page/proposal.md) (built on Linux 2026-12-10) | V1 | VietBrowser's new-tab page. First round built on Linux: search with the default engine, the six VietSoft app tiles (fixed, "coming soon"), an incognito card and a device-only data card. Customization is not addressed: no settings for tiles, background or shortcuts | 4 | No unlisted connections (met on Linux: the page makes no request; see fork-gates.md); customization persists (not addressed yet); owner review of the captures (task 4.3); Windows and macOS (task 5.2, deferred) | Low |
| 22 | `add-tab-productivity` | V1 | Command palette; new-tab position | 2 | The palette runs browser commands from the keyboard | Low |
| 23 | `add-page-tools` | V1 | Region and full-page screenshots | 0 | Full-page capture of a long page | Low |
| 24 | `add-vertical-tabs` (revised) | V1 | Spec restated against Chromium's vertical tabs; hover expansion and reorder keys | 2, 6 | The restated scenarios pass on our build | Low |
| 25 | `add-extension-policy` [P] | V1 | Store wording, optional store-connection setting, extension hosts on the connection list | Legal advice; Q11 | With the setting off, the traffic test shows no store traffic | Low |
| 26 | `add-sync` | Future | End-to-end protected sync on our own server | Q4 | Bookmarks, history and tabs sync; the server cannot read them | High |
| 27 | [`add-ai-agent`](../../openspec/changes/add-ai-agent/proposal.md) (started early at the developer's request; built on Linux and tested on Windows 11, 2026-12-18) | Future | Plan, act, verify, recover, approve. First step, in development builds only: Claude Code on the user's computer, under the user's own plan, controls tabs of a "Claude" tab group through the connector `vietbrowser-agent-mcp` (MCP over a local channel, no network port). The setting "Claude điều khiển trình duyệt" is off by default; the user allows each connection and site and can stop at any time; the browser enforces the rules of row 15's part. Built on Linux as patch 0044 and `//vietbrowser/browser/ai_agent`, with its section in row 34's panel, which since 2026-12-19 first offers Claude in Chrome, Anthropic's extension, to install from the Chrome Web Store or open (no command to type; a paid Claude plan; Anthropic's own rules; supported by Anthropic only in Google Chrome, Q11); user page in [docs/help](../help/ai-agent.vi.md). Release builds stay off until Q1 (task 0.1). Its tests pass on Linux and Windows 11, including the installed connector and the pipe's refusal of another user account (task 6.5); on Windows the connector's folder changes with each update, a follow-up. The owner's list review (task 0.2), the developer's run with Claude Code (task 6.4) and macOS are pending; planning, evaluation and the red-team suite stay here | 15, 16; the first step: 34 and part of 15 | Evaluation pass rate; red-team prompt-injection suite 100% blocked for sensitive actions. First step: every rule of its spec tested with a scripted MCP agent; no new connection with the setting on and no session | Very high |
| 28 | `add-store-auth` | Future | Store sign-in, SSO, origin allowlist | Q1, Q5 | Tokens never reach page scripts | High (external) |
| 29 | `add-store-app-windows` | Future | Store app windows with isolated sessions | 28 | One isolated session per app | Medium |
| 30 | `add-store-payments` | Future | F-Coin payments with native confirmation | 28, 29; Q5 | Native confirmation; idempotent payment intents | High (financial) |
| 31 | `spike-mobile-apps` (revised) | Future | Android and iOS feasibility for the Chromium product | Owner decision on a mobile track | Decision record per platform | High |
| 32 | [`add-history-site-deletion`](../../openspec/changes/add-history-site-deletion/proposal.md) (from task 6.2; built on Linux 2026-12-12) | MVP [P] | A "Delete all from this site" action on the history page. Chromium's page deletes only the entries it has loaded, at most 150 at a time. Built on Linux as patch 0031 and `//vietbrowser/browser/history`. Its browser tests passed on Windows 11 on 2026-12-13; the manual Windows check on the installed package and macOS wait (task 4.2) | 0 | With 200 visits to a site, the action leaves none, and the site's pages are no longer suggested or found | Low |
| 33 | [`add-health-center`](../../openspec/changes/add-health-center/proposal.md) (built on Linux 2026-12-16) | V1 [P] | A Health button, panel and page: resource use of the computer, the browser, tabs and extensions, in plain Vietnamese; put tabs to sleep, close duplicate tabs with undo, clear cached files, the Memory Saver and Energy Saver switches. Measures only while open, keeps and sends nothing. Built on Linux as patches 0039-0042 and `//vietbrowser/browser/health`; user page in [docs/help](../help/health.vi.md). Tested on Windows 11 on 2026-12-17 (tasks 6.2 and 6.3): every test passed, no new connection, and the cost budgets met except the panel's memory at opening (54.8 MB for 50 MB). Simplified after the owner's review of 2026-12-21 (task 4.3): one card per resource with its action, each value once, actions shown only when they can be done, one table on the page. The owner's answers on the icon, pinning, disk thresholds and budgets (task 0.1), the owner's approval of the new captures (task 6.4) and macOS (task 6.5) are pending | 0 | Every value of the spec shown on Windows and macOS, or hidden where the system cannot give it; no network request from the panel or page; the cost budgets of design D4 met | Low |
| 34 | [`add-ai-side-panel`](../../openspec/changes/add-ai-side-panel/proposal.md) (built on Linux 2026-12-18) | V1 [P] | The AI extension ("Tiện ích AI"): a toolbar button and side panel that show the website of the AI provider the user chooses (Claude, ChatGPT, Gemini, Perplexity), signed in with the user's own account. "Hỏi Tiện ích AI" in the selection's context menu sends the selected text only after consent per provider, which settings can clear; the panel's "Tóm tắt trang này" button was removed after the owner's review of 2026-12-21 (task 3.6), as Claude in Chrome reads pages itself. No request before the user opens the panel and chooses; no cost to VietSoft. Built on Linux as patch 0043 and `//vietbrowser/browser/ai_panel`; user page in [docs/help](../help/ai-panel.vi.md). The owner's answers on providers, name and icon (task 0.1), the run on Windows 11 (tasks 1.1, 6.2), the sign-in run with real accounts (task 6.3) and macOS are pending | 0 | Each listed provider works in the panel on Windows and macOS, signed in with the user's account; no provider contacted before the user asks; nothing sent without consent | Medium |

## Dependency graph

Hexagons are owner decisions (0.4 items); 0.4(c) and 0.4(h) gate the MVP release itself rather than one change. Every change depends on change 0 at least up to gate F2.

```mermaid
flowchart TD
  Da{{"0.4(a) machines"}} --> F
  Db{{"0.4(b) signing"}} --> F
  Dd{{"0.4(d) security data"}} --> F
  Di{{"0.4(i) network time, dictionaries"}} --> F
  F["0 establish-chromium-fork (M1-F)"] --> DEV["1 dev packages"]
  subgraph MVP
    BS[2 baseline specs]
    SH[3 security hardening]
    DEF[4 defaults]
    TXT[5 text matching]
    A11Y[6 accessibility checks]
    PERF[7 performance baseline]
    PH[8 phishing protection]
    INST[9 installer and updates]
    POL[10 enterprise policies]
    COD[11 proprietary codecs]
    HSD[32 history site deletion]
  end
  F --> BS & SH & DEF & TXT & A11Y & PERF & PH & INST & POL & HSD
  PERF --> TXT
  De{{"0.4(e) provider"}} --> PH
  Db --> INST & POL
  Dg{{"0.4(g) codecs"}} --> COD
  subgraph V1
    WV[13 Widevine]
    MG[14 model gateway]
    ASP[15 AI safety policy]
    APA[16 AI page assistant]
    CB[17 content blocking]
    TR[18 translation]
    CR[19 crash reporting]
    IMP[20 data import]
    NTP[21 new tab page]
    TP[22 tab productivity]
    PT[23 page tools]
    VT[24 vertical tabs]
    EXT[25 extension policy]
    HC[33 health center]
    AIP[34 AI side panel]
  end
  Df{{"0.4(f) Widevine"}} --> WV
  F --> MG & ASP & CB & TR & CR & IMP & PT & EXT & HC & AIP
  MG --> APA
  ASP --> APA
  DEF --> NTP
  BS --> TP & VT
  A11Y --> VT
  subgraph Future
    SY[26 sync]
    AG[27 AI agent]
    SA[28 Store auth]
    SAW[29 Store app windows]
    PAY[30 F-Coin payments]
    MOB[31 mobile spike]
  end
  F --> SY & SA
  APA --> AG
  ASP --> AG
  AIP -. first step .-> AG
  SA --> SAW --> PAY
  SA --> PAY
```

## High-risk items

| Item | How it is tested or contained |
|---|---|
| Fork maintenance with one developer | Gates F3 and F4 measure the work; the owner decides staffing (0.4(h)) before MVP |
| Google terms (component updates, Chrome Web Store) | Legal advice before MVP (terms review §1, §2) |
| Widevine licence delayed or refused | Apply early (0.4(f)); DRM video is V1 [P], so MVP does not wait for it |
| Vietnamese input in the address bar | Gate F9 on each platform (Unikey, EVKey, macOS Telex) |
| Patches in hot code paths (text matching, hardening) | Patch budget reported on every rebase; rebase dry run (F3) |
| Content blocking performance | Benchmark inside `add-content-blocking` |
| Prompt injection | Red-team suite in changes 15 and 27 |
| Store and F-Coin contracts | Contract review with the Store team before change 28 |

## Changes from the previous roadmap

- **Replaced:**
  - `establish-vietbrowser-foundation` (paused in `../wb_old`) is replaced by `establish-chromium-fork`;
  - the validation gates L1-L14 and W1-W12 are replaced by the fork gates F1-F9;
  - milestones M0-M6 become M1-F, MVP, V1 and Future;
  - priorities P0-P3 become the proposed Release column.
- **Removed because Chromium provides them** (Inherited; task 6.2 checked the parts the carry-over covers, such as downloads and permission prompts, and `add-baseline-specs` is proposed to check the rest):
  - `add-session-restore`, `add-bookmarks`, `add-download-manager`, `add-permission-prompts`;
  - `add-private-browsing`, `add-reader-mode`, `add-tab-lifecycle-policy`, `add-profiles`;
  - `add-password-manager`, `add-pwa`, `spike-extensions` / `add-extensions`, and `add-tab-groups` (capability map only).

  What is left of them moved elsewhere:
  - behavior decisions go to `add-baseline-specs`;
  - the start-up default goes to `add-vietbrowser-defaults`;
  - download checks go to `add-phishing-protection`;
  - the password leak check is task 3.7 of change 0;
  - memory measurement goes to `add-performance-baseline`.
- **Removed as obsolete:** `spike-cross-platform-engine`. One engine now runs on both platforms (design D1).
- **Narrowed:**
  - `add-page-tools`: screenshots only. Find, zoom, DevTools and printing are Chromium's.
  - `add-tab-productivity`: command palette and new-tab position. Pinned tabs and tab search are Chromium's.
  - `add-data-import`: Chrome, Edge and Cốc Cốc. Chromium already imports from Firefox, Safari and bookmark files.
  - `add-enterprise-policies`: our own policy locations. Moved from P3 to MVP [P].
- **Folded:** `add-search-suggestions` into `add-vietbrowser-defaults` (remote suggestions as opt-in).
- **Revised:** `add-vertical-tabs`, now a customization of Chromium's vertical tabs; `spike-mobile-apps`, which needs revision for the Chromium product.
- **New:**
  - from the carry-over: `add-security-hardening`, `add-baseline-specs`, `add-phishing-protection`, `add-performance-baseline`, `add-vietnamese-text-matching`, `add-accessibility-checks`, `add-vietbrowser-defaults`;
  - from the task 6.2 checks: `add-history-site-deletion`;
  - from the Health Center exploration: `add-health-center`;
  - from the AI extension exploration: `add-ai-side-panel`, which also moves the development summary of `add-ai-page-summary` into its panel;
  - started early at the developer's request: `add-ai-agent`, whose first step lets Claude Code on the user's computer control a tab group, with part of `add-ai-safety-policy`;
  - `add-windows-macos-dev-packages` (planned);
  - for owner decisions 0.4(f) and 0.4(g), and Q11: `add-widevine` [P], `add-proprietary-codecs` [P], `add-extension-policy` [P].
- **Same intent, updated for the fork:**
  - `add-installer-and-updates` now also delivers engine security fixes to users;
  - unchanged otherwise: the AI changes, `add-content-blocking`, `add-translation`, `add-crash-reporting`, `add-new-tab-page`, `add-sync` and the Store changes.

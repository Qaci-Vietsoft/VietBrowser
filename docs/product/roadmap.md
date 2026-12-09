# VietBrowser Roadmap and Change Decomposition

Status: draft for review. Timing is intentionally omitted until team size and dates are known (capability-map Q7). Each row is a future OpenSpec change with its own proposal, specs, design (if needed), and tasks.

## Milestones

```mermaid
flowchart LR
  M0["M0 Validation gates<br/>Linux L1-L14 now, Windows W1-W12 deferred"] --> M1["M1 It browses<br/>M1-L Linux, M1-W Windows"]
  M1 --> M2["M2 Daily driver<br/>internal alpha"]
  M2 --> M3["M3 Private and smart<br/>public beta / MVP"]
  M3 --> M4["M4 Store ecosystem"]
  M3 --> M5["M5 Sync and agent"]
  M4 --> M6["M6 Extensions, PWA, cross-platform"]
  M5 --> M6
```

| Milestone | Exit criteria (independently testable) |
|---|---|
| M0 | Linux gates L1-L14 recorded with the Linux adapter decision; Windows gates W1-W12 recorded with a WebView2 go decision once Windows infrastructure exists (foundation design D15) |
| M1 | `establish-vietbrowser-foundation` acceptance criteria met: M1-L (Linux foundation) and M1-W (Windows, release-binding) per foundation design D16 |
| M2 | Signed installer, auto-update, bookmarks, downloads, session restore, permission prompts; dogfooded by the team for 2 weeks with no P0 bugs open |
| M3 | Private browsing, content blocking, AI page assistant, page tools, reader mode; public beta |
| M4 | Store sign-in, app windows, F-Coin payments, after contracts are verified |
| M5 | Sync with E2E protection; AI agent behind a feature flag passing the evaluation and red-team suite |
| M6 | Extensions (if spike positive), PWA, cross-platform engine decision |

## Change backlog

| # | Change | Milestone | P | Scope (capabilities) | Depends on | Key acceptance | Risk |
|---|---|---|---|---|---|---|---|
| 0 | `establish-vietbrowser-foundation` | M0-M1 | P0 | trust-boundaries, engine-host, browser-shell, tab-management, navigation, omnibox, browsing-history, browser-settings, connection-security, safe-browsing, site-permissions, localization, accessibility | - | AC1-AC9 (M1-L, M1-W) | High (architecture) |
| 1 | `add-installer-and-updates` | M2 | P0 | app-updates, installation | 0 | Signed installer; update verified by signature; rollback | Medium |
| 2 | `add-session-restore` | M2 | P0 | session-restore (extends tab-management) | 0 | Kill test restores all windows/tabs | Low |
| 3 | `add-bookmarks` | M2 | P0 | bookmarks (folders, import/export HTML) | 0 | Omnibox suggests bookmarks | Low |
| 4 | `add-download-manager` | M2 | P0 | downloads | 0 | Pause/resume/cancel; survives restart; SmartScreen on downloads | Medium |
| 5 | `add-permission-prompts` | M2 | P1 | site-permissions (modified) | 0 | Browser-owned prompts; per-origin persistence; management UI | Medium |
| 6 | `add-page-tools` | M2 | P1 | page-tools (find, zoom, screenshots, devtools, print) | 0 | Per-site zoom persists | Low |
| 7 | `add-private-browsing` | M3 | P0 | private-browsing | 0, 2 | Zero disk writes by our stores during InPrivate (verified) | Medium |
| 8 | `add-content-blocking` | M3 | P1 | content-blocking | 0 (spike on request interception cost) | EasyList benchmark; page-load overhead within budget | High (perf) |
| 9 | `add-reader-mode` | M3 | P1 | reader-mode | 0 | Article extraction on reference corpus | Low |
| 10 | `add-model-gateway` | M3 | P1 | model-gateway | 0, Q3 | Two providers behind one interface; cost metering | Medium |
| 11 | `add-ai-safety-policy` | M3 | P1 | ai-safety-policy | 0 | Policy engine outside model; approval UI; denylist | High |
| 12 | `add-ai-page-assistant` | M3 | P1 | ai-page-assistant | 10, 11 | Grounded answers with clickable citations; consent per site | Medium |
| 13 | `add-tab-productivity` | M3 | P1 | tab-management (modified): pinned tabs, tab search, command palette | 0 | | Low |
| 14 | `add-tab-lifecycle-policy` | M3 | P1 | tab-lifecycle | 0 | Background tab memory reduction measured | Medium |
| 15 | `add-data-import` | M3 | P1 | data-import | 3 | Chrome/Edge bookmarks + history import | Low |
| 16 | `add-profiles` | M3 | P1 | profiles | 0, 2 | Isolated cookies/storage/history per profile | Medium |
| 17 | `add-password-manager` | M4 | P1 | password-manager | 16 | Encrypted vault (DPAPI-protected key); autofill only on matching origin; no access by AI | High |
| 18 | `add-store-auth` | M4 | P2 | store-auth | 0, Q5 | System-browser OAuth 2.0 + PKCE; tokens never in DOM | High (external) |
| 19 | `add-store-app-windows` | M4 | P2 | store-app-windows | 16, 18 | Isolated session per app; origin allowlist | Medium |
| 20 | `add-store-payments` | M4 | P2 | store-payments | 18, 19, Q5 | Native confirmation window; idempotent intents | High (financial) |
| 21 | `add-sync` | M5 | P2 | sync | 3, 2, Q4 | E2E-encrypted bookmarks/history/tabs; conflict rules | High |
| 22 | `add-ai-agent` | M5 | P2 | ai-agent | 11, 12 | Evaluation suite pass rate; red-team prompt-injection suite 100% blocked for sensitive actions | Very high |
| 23 | `add-translation` | M5 | P2 | translation | 10 | | Medium |
| 24 | `add-pwa` | M6 | P2 | pwa | 19 | Install, standalone window, shortcuts | Medium |
| 25 | `spike-extensions` -> `add-extensions` | M6 | P3 | extensions | 0, 16 | Compatibility matrix of top extensions | High |
| 26 | `add-crash-reporting` | M2 | P1 | diagnostics (modified) | 0, Q8 | Opt-in; no URLs/content | Medium |
| 27 | `add-enterprise-policies` | later | P3 | policies | 1 | | Medium |
| 28 | `spike-cross-platform-engine` | later | P3 | (research) | 0 | CEF vs native decision record; triggered when the Tauri 3 CEF runtime is stable (foundation design D1) | High |

## Dependency graph

```mermaid
flowchart TD
  F[0 foundation] --> UPD[1 installer/updates]
  F --> SR[2 session restore]
  F --> BM[3 bookmarks]
  F --> DL[4 downloads]
  F --> PP[5 permission prompts]
  F --> PT[6 page tools]
  F --> CB[8 content blocking]
  F --> RM[9 reader mode]
  F --> MG[10 model gateway]
  F --> ASP[11 AI safety policy]
  SR --> PB[7 private browsing]
  SR --> PR[16 profiles]
  F --> PR
  MG --> APA[12 AI page assistant]
  ASP --> APA
  APA --> AG[22 AI agent]
  ASP --> AG
  BM --> IMP[15 data import]
  PR --> PW[17 password manager]
  F --> SA[18 Store auth]
  SA --> SAW[19 Store app windows]
  PR --> SAW
  SAW --> PAY[20 F-Coin payments]
  SA --> PAY
  BM --> SY[21 sync]
  SR --> SY
  MG --> TR[23 translation]
  SAW --> PWA[24 PWA]
  PR --> EXT[25 extensions]
```

## Prioritization rationale

- **P0** items are either required for a browser to be usable (navigation, tabs, history, downloads, bookmarks, session restore) or required for it to be safe (trust boundaries, certificate handling, SmartScreen, permission baseline, updates). WebView2 provides much of this cheaply, so the cost is mostly integration.
- **P1** items differentiate VietBrowser (AI page assistant, content blocking, Vietnamese-first UX) at manageable risk.
- **P2** items depend on external parties (Store contracts, sync backend) or carry high security risk (agentic AI, payments). If capability-map Q1 says the Store is the business driver, changes 18-19 move to M3 and P1.
- **P3** items have uncertain feasibility (extensions [V] limits) or unclear payoff (enterprise, cross-platform).

## High-risk items needing feasibility prototypes

| Item | Prototype |
|---|---|
| Content hosting and overlays | Foundation gates L2/L3 (Linux) and W1/W2 (Windows) |
| Google sign-in viability | Foundation gates L13 (Linux, informational) and W6 (Windows) |
| Request interception cost for content blocking | Spike inside change 8 |
| Prompt-injection resistance | Red-team suite inside changes 11/22 |
| Extension compatibility | Change 25 spike |
| Store/F-Coin contracts | Contract review with Store team before change 18 |

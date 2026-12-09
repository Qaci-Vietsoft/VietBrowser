# VietBrowser Capability Map

Status: draft for review, produced with OpenSpec change `establish-vietbrowser-foundation` (revised 2026-12-08 for Linux-first development).

Legend
- **Origin**: `orig` = initial product requirement; `new` = proposed during discovery.
- **Priority**: P0 essential foundation and mandatory safety; P1 MVP differentiators; P2 advanced / ecosystem; P3 optional / future.
- **Delivery**: `F` = specified in the foundation change; otherwise the future change that owns it (see `roadmap.md`).
- **Engine support**: `WV2` native WebView2 API; `CDP` needs DevTools Protocol; `Custom` our implementation; `Ext` external service. `[V]` verified during discovery, `[K]` documented but to be confirmed, `[A]` assumption.

## 1. Product vision (draft, [A])

A Windows-first, Chromium-based browser for Vietnamese users that combines familiar browsing, privacy by default, an AI assistant that understands and acts on pages, and a trusted gateway to the Store / F-Coin ecosystem.

| Segment | Primary needs |
|---|---|
| General Vietnamese users | Fast, familiar browser; Vietnamese UI; diacritic-aware search |
| Store / F-Coin users | Single sign-on into Store apps; safe payments |
| Productivity / AI users | Summaries, Q&A, task automation |
| Organizations (later) | Policies, managed deployment |

## 2. Capability inventory

### A. Core browsing
| Capability | Origin | P | Delivery | Engine support | Notes |
|---|---|---|---|---|---|
| Chromium rendering | orig | P0 | F (`engine-host`) | WV2 [K] | Evergreen runtime on Windows; the Linux development adapter uses WebKitGTK (not Chromium) for integration testing |
| Tabs and windows; webview lifecycle | orig | P0 | F (`tab-management`, `browser-shell`, `engine-host`) | WV2 + Custom | Child-window hosting on Windows, GTK widget tree on Linux (design D2) |
| Unified address/search bar; URL vs query | orig | P0 | F (`omnibox`) | Custom | |
| History-based suggestions | orig | P0 | F (`omnibox`) | Custom | Local only |
| Remote search suggestions | new | P1 | `add-search-suggestions` | Ext | Privacy opt-in |
| Back/forward/reload/stop/home; load state | orig | P0 | F (`navigation`) | WV2 [K] | No true progress %, estimated |
| Find in page | orig | P1 | `add-page-tools` | WV2 Find API present in reference [V]; min version TBD | |
| Page zoom with per-site preference | orig | P1 | `add-page-tools` | WV2 `ZoomFactor` [K] + Custom | |
| Reader mode | orig | P1 | `add-reader-mode` | Custom (article extraction) | Render in sandboxed view |
| PDF viewing | orig | P0* | F (engine default) | WV2 built-in viewer [K] | *Works by default; no spec until customization needed |
| Session restore and crash recovery | new | P0 | `add-session-restore` | Custom | |
| Recently closed tabs (session) | new | P0 | F (`tab-management`) | Custom | Cross-restart in `add-session-restore` |
| Pinned tabs, tab search | new | P1 | `add-tab-productivity` | Custom | |
| Tab groups | new | P2 | `add-tab-groups` | Custom | |
| Command palette | new | P1 | `add-tab-productivity` | Custom | |
| Keyboard shortcuts | new | P0 | F (`browser-shell`) | WV2 accelerator events [K] | |
| New tab page customization | new | P1 | `add-new-tab-page` | Custom | |
| Tab suspension / memory policy | new | P1 | `add-tab-lifecycle-policy` | WV2 `TrySuspend` / memory target [K] | |
| Error pages, offline behavior | new | P0 | F (`navigation`) | Custom | |

### B. User data
| Capability | Origin | P | Delivery | Engine support | Notes |
|---|---|---|---|---|---|
| Browsing history + FTS search | orig | P0 | F (`browsing-history`) | Custom (SQLite FTS5) | Vietnamese folding incl. `đ` |
| Bookmarks with folders | orig | P0 | `add-bookmarks` | Custom | |
| Downloads: progress, pause, resume, cancel | orig | P0 | `add-download-manager` | WV2 `DownloadStarting`/`DownloadOperation` [K] | Engine default until then |
| Password saving | orig | P1 | `add-password-manager` | WV2 autosave opaque [K]; Custom vault | Off in foundation (design C10) |
| Form autofill | orig | P2 | `add-password-manager` follow-up | WV2 opaque [K] / Custom | |
| Multiple isolated profiles | orig | P1 | `add-profiles` | WV2 `ProfileName` [K] | |
| Sync bookmarks/history/tabs, E2E protected | orig | P2 | `add-sync` | Ext (backend required) | Blocked on backend ownership |
| Import from Chrome/Edge | new | P1 | `add-data-import` | Custom | Passwords/cookies blocked by app-bound encryption [K] |
| Export bookmarks | new | P1 | `add-bookmarks` | Custom | |

### C. Privacy and security
| Capability | Origin | P | Delivery | Engine support | Notes |
|---|---|---|---|---|---|
| Trust boundaries UI / content / native | orig | P0 | F (`trust-boundaries`) | Custom | Highest priority |
| Private browsing | orig | P0 | `add-private-browsing` | WV2 `IsInPrivateModeEnabled` [K] + Custom | Our own stores must not write |
| Ad and tracker blocking | orig | P1 | `add-content-blocking` | WV2 tracking prevention [K] + Custom engine + `WebResourceRequested` | Perf spike needed |
| Phishing/malware warnings | orig | P0 | F (`safe-browsing`) | WV2 SmartScreen [V] | Windows only; shown as unavailable on Linux (design D18) |
| Site permissions management | orig | P0 base / P1 full | F (`site-permissions` baseline) + `add-permission-prompts` | WV2 `PermissionRequested` [K] | |
| Cookies and site data management | orig | P1 | `add-site-data-management` | WV2 `CookieManager`, `ClearBrowsingData` [K] | Basic clearing in F |
| HTTPS / certificate info | orig | P0 | F (`connection-security`) | WV2 errors [K] + CDP for details [K] | |
| HTTPS-first | orig | P0 | F (`connection-security`) | Custom | |
| Sandboxing and site isolation preserved | orig | P0 | F (`trust-boundaries`) | Inherited [K] | Forbidden-switch check |
| Secure app updates; runtime updates | orig | P0 | `add-installer-and-updates` | Ext (update server) + Evergreen [K] | Code signing |

### D. Extensions and utilities
| Capability | Origin | P | Delivery | Engine support | Notes |
|---|---|---|---|---|---|
| Browser extensions | orig | P3 | `spike-extensions` then `add-extensions` | WV2 unpacked only, env-level flag [V] | No store install; API coverage unknown |
| Developer tools | orig | P1 | `add-page-tools` | WV2 `OpenDevToolsWindow` [K] | |
| Webpage translation | orig | P2 | `add-translation` | Ext / LLM | Cost |
| Screenshots (viewport, full page) | orig | P1 | `add-page-tools` | WV2 `CapturePreview` + CDP [K] | |
| PWA install and app windows | orig | P2 | `add-pwa` | Custom (manifest) [A] | Shares app-window infra with Store |
| App shortcuts and lifecycle | orig | P2 | `add-pwa` | Custom | |

### E. AI assistant
| Capability | Origin | P | Delivery | Engine support | Notes |
|---|---|---|---|---|---|
| Model gateway (provider-independent) | new | P1 | `add-model-gateway` | Ext | Cost model open |
| Page understanding: extract, summarize, Q&A with citations | orig | P1 | `add-ai-page-assistant` | Custom + CDP accessibility tree [K] | Consent per site |
| AI safety policy (action classes, approvals, origin scope) | new | P1 | `add-ai-safety-policy` | Custom | Prerequisite for agent |
| Agentic interaction: plan, act, verify, recover, cancel, approve | orig | P2 | `add-ai-agent` | CDP Input/DOM [K] | High risk; feature flag |
| Agent evaluation suite | new | P2 | `add-ai-agent` | Custom | Public benchmarks + Vietnamese tasks |

### F. Store ecosystem
| Capability | Origin | P | Delivery | Engine support | Notes |
|---|---|---|---|---|---|
| Google sign-in via OAuth 2.0 + PKCE (system browser) | orig | P2 | `add-store-auth` | Ext | Embedded webview OAuth blocked [V] |
| Store app-mode windows, isolated sessions | orig | P2 | `add-store-app-windows` | WV2 profiles [K] | |
| SSO between Store and apps; token exchange | orig | P2 | `add-store-auth` | Ext | Contract unknown |
| F-Coin payments via restricted interface + native confirmation | orig | P2 | `add-store-payments` | Ext + Custom | Contract unknown |
| Origin allowlist for privileged Store APIs | orig | P2 | `add-store-auth` | Custom | Extends `trust-boundaries` grants |

### G. Cross-cutting and platform
| Capability | Origin | P | Delivery | Notes |
|---|---|---|---|---|
| Settings framework | new | P0 | F (`browser-settings`) | |
| Default search engine | new | P0 | F (`browser-settings`) | Google, Bing, Cốc Cốc, custom |
| Localization (vi/en), Vietnamese IME | new | P0 | F (`localization`) | |
| Accessibility (chrome UI) | new | P0 | F (`accessibility`) | |
| Diagnostics and performance instrumentation | new | P0 | F (`browser-shell`) | Local only |
| Opt-in crash reporting / telemetry | new | P1 | `add-crash-reporting` | Privacy review |
| Installer, code signing | new | P0 | `add-installer-and-updates` | |
| Automated browser testing | new | P0 | F (design D12) | Per-platform evidence: Linux L3/L4 now, Windows deferred |
| Enterprise policies | new | P3 | `add-enterprise-policies` | |
| macOS / Linux support | new | P3 | `spike-cross-platform-engine` | Linux is a development and integration platform in the foundation (WebKitGTK adapter), not a release platform. Tauri 3 alpha adds a CEF runtime [V 2026-12]; re-evaluate when stable (design D1) |

## 3. Non-functional requirements (proposed; none verified)

| NFR | Proposed target | Measurement | Owner |
|---|---|---|---|
| Cold start to omnibox ready | ≤ 1.2x Edge (median of 20) | Timing markers, reference machine | Foundation (baseline) |
| New tab to first paint | ≤ 1.2x Edge | Timing markers | Foundation |
| Memory, 10 reference pages | ≤ 1.2x Edge private working set | Process-tree sampling | Foundation |
| Idle CPU, 10 tabs | < 1% | Performance counters | `add-tab-lifecycle-policy` |
| Omnibox suggestions | p95 ≤ 50 ms at 100k history | L2/L3 benchmark | Foundation |
| History search | p95 ≤ 200 ms at 100k history | Benchmark | Foundation |
| Content process recovery | ≤ 5 s | Fault-injection test | Foundation |
| Crash-free sessions | ≥ 99.5% | Opt-in crash reporting | `add-crash-reporting` |
| Accessibility | WCAG 2.2 AA for chrome; zero critical/serious axe findings | CI + manual | Foundation |
| AI summary latency / cost | p50 ≤ 4 s; cost per summary tracked | Gateway metrics | `add-ai-page-assistant` |
| Maintainability | No `unsafe` outside platform crates; clippy clean | CI | Foundation |
| Portability | Core crates build and test on Linux (now), Windows and macOS (deferred) | Local check; CI when available | Foundation |

## 4. Product-level open questions

| # | Question | Affects |
|---|---|---|
| Q1 | Is VietBrowser primarily a general browser or the Store ecosystem client? | Priority of Store (P2 vs P1), AI agent risk appetite |
| Q2 | Can Google accounts sign in inside VietBrowser (gates W6, L13)? | Product viability |
| Q3 | Who pays for AI inference (BYO key, VietBrowser backend, local models)? | `add-model-gateway` |
| Q4 | Who builds and operates the sync backend; is E2E encryption mandatory? | `add-sync` |
| Q5 | Store authentication, token exchange, origin registration, and F-Coin payment contracts | All Store changes |
| Q6 | Is a Windows-only release acceptable for ≥ 12 months, or should Linux become a release platform? | Engine strategy; Linux reputation provider |
| Q7 | Team size and target dates | Roadmap timing |
| Q8 | Telemetry policy and hosting | `add-crash-reporting` |

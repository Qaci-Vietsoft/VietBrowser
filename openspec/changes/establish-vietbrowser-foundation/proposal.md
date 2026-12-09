# Proposal: Establish the VietBrowser Foundation

## Why

VietBrowser is a greenfield repository with no code, specs, or conventions. The product (a Windows-first, Chromium-based browser with privacy features, an AI assistant, and Store / F-Coin integration) cannot be built safely as one change. Its riskiest decisions - rendering engine hosting, the boundary between trusted browser UI and untrusted web content, and the event/command contracts every later feature depends on - must be settled and proven first. This change establishes those contracts plus the minimum browser that exercises them, so every later capability can be specified and built as an independent, testable change.

The available development environment is a single Ubuntu 22.04 Linux host with no Windows or macOS machines. The plan therefore develops and validates as much as possible on Linux, with a real engine there. Validation that needs other platforms is deferred to explicit milestones, and it no longer blocks unrelated work.

## What Changes

- **Incremental validation gates** replace the single all-or-nothing feasibility spike. Each gate covers one architectural or security assumption, names the components it unblocks, and has a recorded status (pending, passed, failed, deferred). Linux gates run now. Windows and macOS gates are deferred until infrastructure exists. A failed security- or architecture-critical gate blocks the affected components only. Deferred gates are never reported as passed.
- **Linux-first development**: Ubuntu 22.04 becomes a first-class development and integration platform, with reproducible setup scripts, local Git, and a single local build/lint/test command as the initial development gate. GitHub, GitHub CLI and hosted CI are not required to start.
- **Platform engine adapters**: the engine-independent core is kept. Linux gets a real engine adapter for integration and end-to-end testing. Windows keeps WebView2 as its release engine, pending the deferred Windows gates. Simulated-engine and mock results are labelled and never count as evidence of real browser behavior.
- **Architectural contracts** (unchanged in intent): trust zones, the versioned UI-to-core command/event protocol, the engine abstraction, data ownership, and the local data store conventions.
- **Minimum browser** (unchanged in scope): windows, tabs, navigation, a unified address/search bar, local browsing history with Vietnamese-aware search, settings, connection-security indicators, phishing/malware protection where the platform provides it, a deny-by-default site permission baseline, Vietnamese and English UI, and an accessible browser chrome.
- **Development conventions**: workspace layout, platform gating for Linux and Windows code, requirement-to-test traceability with per-platform evidence, and performance instrumentation that sets a baseline rather than assuming targets.
- **Product planning documents**: the capability map and phased roadmap, updated for the revised milestones.

Explicitly **not** in this change (scheduled as future changes, see `docs/product/roadmap.md`): downloads UI, bookmarks, session restore, private browsing, multiple profiles, ad/tracker blocking, reader mode, page tools (find, zoom, screenshots), password/autofill management, sync, AI assistant and agent, Store authentication, Store app windows, F-Coin payments, extensions, PWA, translation, installer/auto-update, Linux or macOS as release platforms, and a change of release engine (for example CEF).

## Capabilities

### New Capabilities

- `trust-boundaries`: Isolation between trusted browser UI, privileged internal pages, the native core, and untrusted web content; IPC exposure rules; forbidden engine configurations.
- `engine-host`: Lifecycle of rendering engine environments and per-tab web views, platform engine adapters and their conformance, and renderer/engine process failure handling.
- `browser-shell`: Application start-up and shutdown, browser windows, browser chrome layout, keyboard shortcuts, and performance instrumentation.
- `tab-management`: Creating, activating, ordering, and closing tabs, popup/new-window handling, and recently closed tabs within a session.
- `navigation`: Navigating, back/forward/reload/stop/home, load state reporting, error pages, and external protocol handling.
- `omnibox`: Unified address and search bar, URL-versus-query classification, search engine queries, and history-based suggestions.
- `browsing-history`: Recording, listing, searching (including Vietnamese diacritic-insensitive search), and deleting browsing history.
- `browser-settings`: Typed, validated, persisted user preferences, including default search engine, home page, and UI language.
- `connection-security`: HTTPS/certificate state indicators, certificate error interstitials, and HTTPS-first upgrade behavior.
- `safe-browsing`: Phishing and malware reputation protection, its warning experience, and honest behavior on platforms without a reputation service.
- `site-permissions`: Default policy for website permission requests (camera, microphone, location, notifications, and similar) before full permission management exists.
- `localization`: Vietnamese and English user interface, locale selection, and Vietnamese text input in browser UI.
- `accessibility`: Keyboard operability and assistive-technology exposure of the browser chrome.

### Modified Capabilities

None (no existing specs).

## Impact

- **Repository**: introduces a Rust workspace, a browser chrome frontend, local developer tooling (setup scripts, one local check command), and project documentation. The repository root becomes a local Git repository; unrelated local directories are excluded. No existing code is affected.
- **Dependencies (proposed, each confirmed by its validation gate)**: Tauri 2, WebKitGTK (the Linux distribution package, GTK 3 API) for the Linux adapter, the WebView2 Evergreen runtime and SDK bindings for Windows, SQLite with FTS5, a TypeScript frontend toolchain, and Xvfb plus WebKitWebDriver for headless Linux testing.
- **Platforms**: Windows 10 (22H2) and Windows 11, x64 and ARM64, remain the only **release** targets; their validation is deferred until Windows infrastructure is available. Ubuntu 22.04 x86_64 is the development and integration platform. macOS is an optional development host for platform-independent code; its validation is deferred.
- **Requirements that Linux cannot satisfy**: listed in `design.md` (D18), mainly SmartScreen reputation checking, Windows assistive-technology and display-setting behavior, and comparisons against Edge. They stay as Windows release criteria and are not marked as passed on Linux.
- **External systems**: Microsoft SmartScreen (Windows, via WebView2) and a configurable web search provider. No VietBrowser backend is required by this change.
- **Teams**: the Store/F-Coin team is a future dependency; their contracts are listed as open questions and are not assumed.

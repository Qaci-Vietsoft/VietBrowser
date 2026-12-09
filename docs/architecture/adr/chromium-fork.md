# ADR: Build VietBrowser as a fork of Chromium

- **Status:** accepted
- **Date:** 2026-12-09
- **Decided by:** the product owner
- **Recorded from:** design decision D1 of the change [`establish-chromium-fork`](../../../openspec/changes/establish-chromium-fork/design.md)
- **Relation to ADR-0008:** ADR-0008 is a team document that proposes forking Chromium; it is not in this repository. *Placeholder: add the cross-reference (title, link, and whether this ADR amends or confirms it) once the owner provides ADR-0008's text.*

## Context

VietBrowser aims to compete with Chrome, Edge and Safari on Windows and macOS. Until 2026-12-09 it was planned on Tauri 2: WebView2 on Windows and WKWebView on macOS, with the browser features built by the VietBrowser team. That plan is paused and kept as reference in a separate repository next to this one (`../wb_old`, change `establish-vietbrowser-foundation`, 73 of 112 tasks done).

A review of the plan found that most of the features the product needs come from WebView2 APIs that WKWebView does not have, and that neither engine installs extensions from the Chrome Web Store. Building for both platforms on Tauri meant two different engines and a large amount of feature work, some of it impossible.

The team is one developer working with AI coding agents, on a single Ubuntu 22.04 host, with no Windows or macOS machine yet.

## Decision

Build VietBrowser as a **fork of Chromium**, kept as a thin overlay on a pinned Chromium checkout (design D2), and keep Chromium's own browser UI so that the extension system and Chrome Web Store installs keep working.

## Options compared

| Option | Feature parity with Chrome/Edge | Same engine on Windows and macOS | Engine security fixes | Cost to build features | Cost to run | Verdict |
|---|---|---|---|---|---|---|
| **Chromium fork** | Inherited: extensions and Chrome Web Store, profiles, password manager, DevTools, PDF, policies | Yes | Ours: we rebase and ship them | Low | High, permanently | **Chosen** |
| Tauri 2 + WebView2 / WKWebView (the paused plan) | We build every feature. No Chrome Web Store; on macOS, extensions only through `WKWebExtension` (macOS 15.4 and later) | No (Blink on Windows, WebKit on macOS) | Microsoft and Apple | High | Low | Paused; kept as reference |
| Tauri 3 CEF runtime | Partial: extensions only in Chrome-style windows | Yes | Ours, through CEF releases | Medium | High | Rejected: still alpha (alpha.7, November 2026) |
| Electron | Partial extension support | Yes | Ours, through Electron releases | Medium | High | Rejected: we would own Chromium's patching anyway, with fewer browser features than a fork |

## Why

The owner's goal is feature parity with Chrome and Safari on both platforms. Only a fork gives the full extension system, the Chrome Web Store and Chromium's built-in browser features on Windows and macOS with one engine. Its cost is permanent: Chrome ships a new major version every two weeks since Chrome 153 (September 2026), with security fixes in between, and a fork must ship those fixes itself. The design keeps that cost manageable:

- **Thin overlay (D2):** VietBrowser's code lives in new files; patches carry only hooks and small edits, and the patch footprint is reported on every rebase.
- **Tracked channel (D3):** Chrome Extended Stable is proposed, with a new major every eight weeks (about 6-7 rebases a year instead of about 26), and security fixes within 7 days for Critical and High issues, 14 days for Medium and Low. The owner confirms both (task 0.4).
- **Release verification (D10):** a release candidate fails if its Chromium version is missing a security release, if it contains Google API keys, or if it makes background connections that are not on the published list.

## Consequences

**What we gain:**
- Chromium's features without building them: tabs, profiles, bookmarks, history, downloads, password manager, PDF viewer, DevTools, enterprise policies, extensions and Chrome Web Store installs.
- One engine and one code base on Windows and macOS.

**What it costs and what we must do:**
- **Security currency is our job.** Rebases and security releases become a permanent duty, measured by the rebase and security-update dry runs (gates F3, F4) before the owner decides on staffing.
- **No Google services.** Google restricts its private Chrome APIs to Google Chrome, and its API keys are not for redistribution. Release builds have no Google keys; sync, translation, Safe Browsing lookups, the Google spelling service and crash or usage uploads are turned off and shown as unavailable until we have our own or licensed services (D4).
- **Decisions with lead time.** Phishing protection needs a provider; DRM video needs a Widevine licence, which Google has delayed or refused for other Chromium browsers; proprietary codecs need licensing. Until these are decided, builds stay internal (task 0.4).
- **Build infrastructure.** A Chromium checkout and build need well over 100 GB of disk and hours of build time. Windows builds need a Windows toolchain package or machine; macOS builds need a Mac. Those builds are deferred until the machines exist, and are never reported as passed before then.
- **Work already done.** The paused Tauri foundation is not reused as code. Its specs are classified for carry-over (D9) into "met by Chromium", "customize" or "drop", and the roadmap is re-planned from that.

**Rollback:** the paused foundation remains intact in `../wb_old` (branch `m1-linux`). Returning to it needs an owner decision and an update to that change.

## Sources

Accessed during the discovery for this change, 2026-12-09.

- [Chrome's two-week release cycle (Chrome for Developers)](https://developer.chrome.com/blog/chrome-two-week-release)
- [Limiting private API availability in Chromium (Chromium Blog, 2021)](https://blog.chromium.org/2021/01/limiting-private-api-availability-in.html)
- [API keys (The Chromium Projects)](https://www.chromium.org/developers/how-tos/api-keys/)
- [Safe Browsing API terms (Google for Developers)](https://developers.google.com/safe-browsing/terms)
- [Widevine overview (Google for Developers)](https://developers.google.com/widevine/drm/overview)
- [Metastream's account of its Widevine licence refusal (repost)](https://downes.ca/post/69338/rd)
- [CEF announcement on Chrome-style windows and extensions](https://groups.google.com/g/cef-announce/c/s1WaovAopFo)
- [Tauri CEF runtime documentation (v3)](https://v3.tauri.app/develop/cef/)
- [Tauri CEF runtime release 3.0.0-alpha.7](https://github.com/tauri-apps/tauri/releases/tag/tauri-runtime-cef-v3.0.0-alpha.7)
- [WKWebExtensionController (Apple Developer)](https://developer.apple.com/documentation/webkit/wkwebextensioncontroller)
- [CoreWebView2Profile.AddBrowserExtensionAsync (Microsoft Learn)](https://learn.microsoft.com/en-us/dotnet/api/microsoft.web.webview2.core.corewebview2profile.addbrowserextensionasync)
- [Chromium Linux build instructions](https://chromium.googlesource.com/chromium/src/+/main/docs/linux/build_instructions.md)
- [Cross-compiling Chromium for Windows](https://chromium.googlesource.com/chromium/src/+/main/docs/win_cross.md)
- [Maintaining downstreams of Chromium (Igalia)](https://blogs.igalia.com/dape/2024/03/05/maintaining-downstreams-of-chromium-why-downstream/)

## Related

- Change [`establish-chromium-fork`](../../../openspec/changes/establish-chromium-fork/proposal.md): proposal, [design](../../../openspec/changes/establish-chromium-fork/design.md) (D1-D10) and [tasks](../../../openspec/changes/establish-chromium-fork/tasks.md).
- Gates and their evidence: `docs/architecture/fork-gates.md` (created with gate F1, task 1.3).
- Owner decisions: `docs/architecture/fork-decisions.md` (task 0.4).

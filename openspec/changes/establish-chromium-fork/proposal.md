# Proposal: Establish VietBrowser as a Chromium fork

## Why

On 2026-12-09 the owner decided to build VietBrowser as a fork of Chromium, replacing the Tauri 2 + WebView2 plan. The goal is a full-featured browser that competes with Chrome, Edge and Safari on Windows and macOS: Chrome extensions and the Chrome Web Store, profiles, a password manager, DevTools, a PDF viewer, enterprise policies, Google sign-in, and one engine on both platforms. On the Tauri route we would have had to build each of these ourselves, and some were not possible at all, such as Chrome Web Store installs, or full extensions on macOS. The comparison is in design.md, decision D1.

A fork moves the cost from building features to keeping the engine current. Since September 2026, Chrome ships a new major version every two weeks, with security fixes in between, and a fork must ship those fixes itself. So this change sets up that machinery before any product feature: every later change then builds on a browser that can stay secure.

## What Changes

- **Fork structure:** a thin overlay. Our own code lives in our repository beside a pinned Chromium checkout, with a minimal patch series and scripts to sync, patch, build and rebase. Chromium's source is not stored in our repository.
- **First branded build** (milestone M1-F, "it builds and browses"): VietBrowser built from a pinned Chromium release. It has its own name, icons, about page, version information and profile directory, and uses Vietnamese as the first-run language on Vietnamese systems.
  - **Linux** is the development and test platform, not a release platform. It is built and tested on the existing host now.
  - **Windows** (x64, ARM64) and **macOS** (Apple Silicon, Intel) are the release platforms. Their build, signing and smoke-test tasks are `DEFERRED` until a Windows machine (or a Windows toolchain package) and a Mac are available. A deferred task is never reported as passed.
- **Google services boundary:**
  - The build has no Google private API keys.
  - Features that need them are off or replaced: Chrome Sync, Google Translate, Safe Browsing lookups, the Google spelling service, usage statistics and crash upload. Settings say which are unavailable.
  - A traffic test proves the browser makes only the background connections on a published list.
- **Security currency:**
  - a target time for shipping Chromium security fixes;
  - a release check that blocks a build missing them;
  - a measured dry run of one major-version rebase and one security update.
- **Carry-over review:** each requirement of the paused Tauri foundation is mapped to Chromium's behavior: met by Chromium, needs our customization, or dropped. This becomes the plan for follow-up changes.
- **Product documents:** the capability map, roadmap and README are updated to the Chromium plan, and the paused foundation change is marked paused in the old repository.
- **Owner decisions,** recorded as gated tasks:
  - build machines;
  - signing identities, bundle IDs and publisher name;
  - which Chrome release channel to track, and the security-fix target;
  - the phishing-protection provider;
  - the Widevine licence application;
  - proprietary codec licensing;
  - the source of security component updates.

Not in this change:
- installers with auto-update (`add-installer-and-updates`);
- a sync service;
- integrating a phishing-protection provider, and Widevine;
- extension policy, AI, Store / F-Coin, a UI redesign, and Android.

## Capabilities

### New Capabilities

- `browser-identity`: the product name, icons, version information, profile location, and how the browser identifies itself to websites.
- `background-connections`: the network connections the browser makes on its own: none to Google private APIs, no telemetry without consent, and services that are off shown as unavailable.
- `engine-security-currency`: how fast Chromium security fixes reach a release, and the release check that blocks out-of-date builds.
- `platform-support`: the supported Windows and macOS versions and processors, signed release builds, and Linux as a development platform only.
- `localization`: the Vietnamese and English interface, the first-run language from the operating system, the content-language preference, and Vietnamese text input in the browser's own fields.

The paused foundation change also defines a `localization` capability. It is not archived, and no main spec exists yet. For the Chromium product, this change's spec replaces it, and the carry-over review records which of its requirements continue.

### Modified Capabilities

None. No main specs exist yet.

## Impact

- **Repository:** a new `fork/` directory holds the overlay code, patches, scripts and the pinned Chromium version. On 2026-12-09 the Tauri version moved, with its OpenSpec changes, git history and agent worktrees, to a separate repository next to this one (`../wb_old`). This repository was started fresh for the fork.
- **Development host:**
  - a Chromium checkout plus build output needs well over 100 GB of disk (215 GB free today), and a full build takes hours;
  - Chromium's build dependencies install with sudo, which this session does not have, so builds run in a container.
- **Changes in flight:**
  - `establish-vietbrowser-foundation` is paused at 73/112 tasks and kept as reference in `../wb_old`. Three agents' unmerged work stays in their worktrees there.
  - `add-vertical-tabs` and `spike-mobile-apps` assume Tauri and need revision. They moved to `../wb_old` and are not edited here.
  - The earlier draft `decide-desktop-engine-strategy` is folded into design D1 and removed.
- **People:**
  - the owner decisions listed above;
  - a permanent maintenance duty: rebasing onto each Chrome release, with today's team of one developer plus AI agents (see Risks in design.md).

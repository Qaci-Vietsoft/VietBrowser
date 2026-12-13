# Design: Establish VietBrowser as a Chromium fork

Labels: **[V]** verified against current documentation during discovery (2026-12-09); **[K]** documented or widely reported, not yet re-verified, and confirmed by a gate (D8) before anything depends on it; **[A]** assumption; **[P]** proposed target for the owner to confirm.

## Context

See proposal.md (Why) for the motivation.

**Current state:**
- The paused Tauri 2 foundation (`establish-vietbrowser-foundation`, 73/112 tasks on branch `m1-linux`) lives in a separate repository next to this one, `../wb_old`. It moved there on 2026-12-09 with its git history, branches and agent worktrees, and this repository was started fresh for the fork. The paused work contains:
  - a Rust core, a Svelte 5 chrome UI and a WebKitGTK adapter;
  - 13 capability specs with Linux test evidence.
- The development environment is one Ubuntu 22.04 host:
  - 24 cores, 62 GB RAM, 215 GB of free disk;
  - Docker; no sudo for the agent;
  - no Windows or macOS machine.
- The team is one developer working with AI coding agents.
- ADR-0008, which proposes the fork, is a team document that is not in this repository.

**Platform facts that shape the design:**

| # | Fact | Status | Consequence |
|---|---|---|---|
| F-1 | Chrome moved to a two-week major release cycle with Chrome 153 (stable on 2026-09-08). Extended Stable keeps an eight-week cycle. | [V] | Tracking Stable means about 26 rebases a year; Extended Stable means about 6-7 (D3) |
| F-2 | Since 2021, Google restricts its private Chrome APIs (Chrome Sync and about 20 others, including Translate and Safe Browsing calls) to Google Chrome. Other Chromium browsers run their own services. | [V] | Sync, translation and phishing protection need our own or licensed services (D4) |
| F-3 | Chromium's API-key documentation: keys are not for redistribution, and forks need their own Google API access, subject to Google's terms. | [V] | Release builds ship without Google keys (D4) |
| F-4 | Widevine is licensed by Google. Applications by other Chromium-based browsers have been delayed for months or refused. | [V] (reports) | Start the application early; DRM video is unavailable until a licence exists (owner decision) |
| F-5 | The Google Safe Browsing API is for non-commercial use; commercial use needs Web Risk (paid) or an agreement. | [V] (foundation design C15) | Phishing protection shows as unavailable until a provider is chosen; public release waits for one (D4) |
| F-6 | Chromium's Linux build needs an x86-64 machine with 16 GB of RAM or more and at least 100 GB of free disk. Its build dependencies install with root. | [K] | The build runs in a container image built as root; disk is watched (D7) |
| F-7 | Windows builds can be cross-compiled from Linux, given a Visual Studio and Windows SDK toolchain package made once on a Windows machine. macOS builds need a Mac with Xcode. | [K] | Windows can share the Linux host after one-time Windows access; macOS waits for a Mac (D7) |
| F-8 | In CEF and Chromium, Chrome extensions are supported only in "Chrome style" browser windows (the full browser UI). | [V] | Keep Chromium's own browser UI, so the extension system and Chrome Web Store installs keep working (D2) |
| F-9 | Unikey and EVKey ship an option to work around Chrome's address bar inline autocomplete corrupting Telex input. | [K] | Vietnamese input in the address bar is a VietBrowser requirement, not something to assume (D6) |

## Goals / Non-Goals

**Goals:**
- Keep the fork cheap to rebase: VietBrowser's changes are new files, plus a small and documented patch series.
- Make "still secure next month" testable from the first build: version currency, background connections and the absence of Google keys are all checked by release verification.
- Do everything that can be done on the Linux host now, and mark the work that needs Windows, a Mac or signing identities as deferred, with a named prerequisite.

**Non-Goals:**
- Visual redesign of Chromium's UI, AI features, Store / F-Coin, and other product features. These are follow-up changes, planned by the carry-over review.
- Integrating auto-update, sync, a phishing-protection provider, translation or DRM. This change only records the decisions they need, and keeps their absence honest in the UI.
- Mobile platforms.
- Retiring the Tauri code. It stays paused in `../wb_old`.

## Decisions

### D1. Engine strategy: fork Chromium (owner decision, 2026-12-09)

| Option | Feature parity with Chrome/Edge | Same engine on Windows and macOS | Engine security fixes | Cost to build features | Cost to run | Verdict |
|---|---|---|---|---|---|---|
| **Chromium fork** | Inherited: extensions and Chrome Web Store, profiles, password manager, DevTools, PDF, policies, Google sign-in | Yes | Ours: we rebase and ship them | Low | High, permanently (F-1) | **Chosen** |
| Tauri 2 + WebView2 / WKWebView (paused foundation) | We build every feature. No Chrome Web Store; extensions on macOS through `WKWebExtension` (macOS 15.4+) only [V] | No (Blink / WebKit) | Microsoft, and Apple | High | Low | Paused; kept as reference |
| Tauri 3 CEF runtime | Partial: Chrome-style windows only for extensions (F-8) | Yes | Ours, through CEF releases | Medium | High | Rejected: still alpha (alpha.7, November 2026) [V] |
| Electron | Partial extension support | Yes | Ours, through Electron releases | Medium | High | Rejected: we would own Chromium's patching anyway, but get fewer browser features than a fork |

**Why:** the owner's goal is feature parity with Chrome and Safari on both platforms. Only a fork gives the full extension system, the Chrome Web Store, Google sign-in and Chromium's built-in features on Windows and macOS. Its cost is permanent, and is managed by D2 (a thin overlay), D3 (the channel) and D10 (release verification).

**ADR:** the decision is recorded as a new ADR, amending ADR-0008 once its text is available (task 0.3).

### D2. Fork structure: thin overlay on a pinned Chromium checkout

```
VietBrowser repo                          Chromium checkout ($VB_CHROMIUM_ROOT, not in git)
fork/
  chromium.version   ---- pins ---->      src/  (tag of the tracked release)
  patches/*.patch    ---- applied ->      src/chrome, src/components, ...  (small edits, hooks)
  src/vietbrowser/   ---- linked -->      src/vietbrowser  (our code: branding, strings, features)
  branding/          ---- copied ->       src/chrome/app/theme/...
  config/*.gn        ---- used by ->      out/<target>/args.gn
  scripts/           sync | apply | build | rebase | verify   (Python 3)
  connection-list.json, string-audit.json   (inputs to release verification)
tools/chromium-build/Dockerfile   (Ubuntu 22.04 + Chromium build dependencies)
```

- **Patch rules:**
  - Each patch has a header giving its purpose, the files it touches and the capability it serves.
  - New behavior goes into `src/vietbrowser/` whenever a hook makes that possible. Patches carry only hooks and small edits.
  - The patch series has a budget: the number of patched files is reported on every rebase, and its growth needs a reason.
- **Chromium's own browser UI is kept** (window frame, toolbar, settings, extension system). VietBrowser styles it and adds to it, so extensions and Chrome Web Store installs keep working (F-8).
- **Alternatives:**
  - A full git fork of `chromium/src`: rebases become huge merges, and hosting a repository of tens of GB is impractical.
  - Building on ungoogled-chromium's patch set: useful as a reference for removing Google services, but it ties our cadence to theirs. Individual patches may be reused after a licence check.
  - Building on Brave's `brave-core`: an MPL-2.0, large and opinionated codebase; too much to adopt wholesale.
- **The paused code is not reused** at M1-F: Chromium already provides tabs, address bar, history and settings. The paused specs and test ideas feed the carry-over review (D9).

### D3. Tracked channel and security-fix target

- **Track Chrome Extended Stable** [P]: a new major every eight weeks, with security fixes in between (F-1). This needs about 6-7 major rebases a year instead of about 26. Web platform features arrive up to six weeks later than in Chrome Stable, which is acceptable for a new browser.
- **Security-fix target** [P], from the engine-security-currency spec: Critical and High fixes in a release within 7 days; Medium and Low within 14 days.
- **Until auto-update exists** (`add-installer-and-updates`), "a release" means a verified, signed build available to testers.
- The owner confirms both, or changes them (task 0.4). The rebase and security-update dry runs (gates F3, F4) measure whether the team can meet them.
- **Alternative:** track Chrome Stable for faster web features, at four times the rebase work.

### D4. Google services boundary

- **No keys:** release builds are built without Google API keys or OAuth client IDs. The missing-keys warning Chromium shows is replaced by D4's "unavailable" states.
- **Turned off, each shown as unavailable** (background-connections spec):
  - browser sign-in and Chrome Sync;
  - translation;
  - Safe Browsing lookups and reporting;
  - password breach warnings (Google's password leak check), which would otherwise send a check whenever a password is submitted;
  - the Google spelling service (local spell-check dictionaries stay);
  - usage statistics (UMA) and crash upload;
  - Google-specific new-tab content;
  - background requests found by the traffic test (task 3.8): Autofill's form queries without an API key, the accounts check (ListAccounts) without browser sign-in, Google's AI Mode entry points and their eligibility check, the new-tab page's suggestion prefetch, and preconnecting to the search engine.
- **Kept:**
  - websites, including Google sign-in on Google's sites (an ordinary web page);
  - the default search engines offered in settings;
  - extension installs from the Chrome Web Store (an ordinary website visit plus Chromium's install flow) [K]. Terms are checked in task 0.5.
- **Connection list** (`fork/connection-list.json`): host, purpose, feature and data sent for every background connection. Release verification runs the traffic test (D7) and fails on unlisted hosts.
- **Security data updates** (certificate revocation sets and similar components) need a source. Options:
  - **(a) Chromium's default component-update service:** used by many Chromium browsers; terms to be checked.
  - **(b) Our own update server**, republishing components: more operating work.
  - **(c) None:** not allowed by the spec.

  Recommendation: (a), after the terms review. Owner decision in task 0.4. Release builds fail verification until it is set.
- **Google's other key-free services** found by the traffic test: network time and spell-check dictionary downloads. They are listed as `pending` until the owner decides (task 0.4(i)), with the same options as security data updates.
- **Before any public release,** the owner chooses a phishing-protection provider (F-5: Web Risk, a Google agreement, or another feed) and decides on Widevine and proprietary codecs. Until then, M1-F builds are internal only.

### D5. Identity

- **Product name:** "VietBrowser" (`PRODUCT_FULLNAME`, strings, installer and bundle names).
- **Application identifiers:**
  - Windows: an AppUserModelID and registry keys under a VietBrowser publisher key;
  - macOS: a bundle identifier under the owner's reverse domain [A]. The values come from the owner in task 0.4; development builds use `dev` placeholders.
- **User-data directories:**
  - Windows: `%LOCALAPPDATA%\VietBrowser\User Data`;
  - macOS: `~/Library/Application Support/VietBrowser`;
  - Linux development builds: `~/.config/vietbrowser-dev`.
- **User-Agent:** Chrome's reduced UA string with no product token, for compatibility with sites that sniff the UA. The client-hints brand list adds "VietBrowser", as Edge and Brave add their own brands [K].
  - Alternative: add a UA token, as Edge does with "Edg/". Rejected: some sites break on unknown tokens, and client hints already identify the browser.

### D6. Localization

- **Ship only the `vi` and `en-US` locales**, by limiting the build's locale list. Every Chromium string already has a Vietnamese translation [K]. VietBrowser's own strings are added to both catalogs, and a catalog check fails on missing translations.
  - Alternative: keep all ~50 Chromium locales. Rejected: our own strings would be untranslated in 48 of them, and the download would be larger.
- **First-run language:** Chromium picks the locale from the operating system and falls back to `en-US`. With only the `vi` and `en-US` packs shipped, Chromium's own choice is the spec's rule: the first preferred language that has a pack, otherwise `en-US`. So no hook is needed (checked on Linux in task 4.2; the design first planned a small hook).
  - On macOS, the system chooses among the app bundle's localizations, so the bundle must list only `en` and `vi` (task 7.2).
- **Content languages:** until the user changes them, the default list is the interface language, then the other supported language. It is set through the preference-defaults hook (task 4.4). Chromium's catalog defaults put French before English for Vietnamese, and give English no Vietnamese fallback.
- **Changing the language:**
  - Windows: Chromium's language setting, with its relaunch.
  - Linux: Chromium takes the interface language only from the environment (`LANGUAGE`, `LC_ALL`, `LC_MESSAGES`, `LANG`), ignores the language preference, and shows the setting and its Relaunch button only on Windows (found in task 4.3). Patch 0029 lets the preference win over the environment, as on Windows, and builds the setting for Linux. An empty preference, the default, changes nothing, so the first-run language still comes from the system. The Relaunch button is Chromium's restart, which restores the last session.
  - macOS: Chromium follows the system's per-application language, so our setting writes the application's language preference and offers a relaunch [K]. Session restore on that relaunch reuses Chromium's restart path.
- **Vietnamese input in the address bar:** first reproduce the corruption with Unikey and EVKey (F-9) on Windows, and with IBus on Linux. Then fix it in the address bar's inline autocomplete handling. Linux is verified first; Windows and macOS when their machines exist.
  - Found in task 4.5, on Linux:
    - The address bar shows the suggestion as selected text after the caret.
    - Tools that compose (IBus Unikey, macOS input sources) were already handled by Chromium.
    - Tools that retype send Backspace, then the changed letter (Unikey and EVKey, ibus-bamboo's key modes). Their first Backspace deletes only the suggestion, so "vieetj nam" became "vieệt nam". This was reproduced with real X11 key events.
    - Tools that edit the text around the caret deleted the wrong text. Chromium's text field extended a backwards selection from its start and end, not from its first and last characters.
  - Fix (patch 0030, `//vietbrowser/browser/omnibox`):
    - The address bar notes a Backspace that deletes only the suggestion.
    - If the next letter inserted is the letter before the caret with other Vietnamese marks (e → ê, ê → ệ, d → đ, or back), with only Backspaces in between, it replaces that letter.
    - The text field's surrounding-text deletion now works as Blink's does.
  - Rejected: holding the suggestion back while a tool's sequence is in progress. The address bar cannot tell a tool's Backspace from the user's, and the suggestion would stay hidden for every user of these tools.
  - Remaining case: a user who removes a suggestion with Backspace, then types the same letter with other marks without a tool, gets one letter replaced. Few words have such a pair ("goòng").

### D7. Build and test

- **Build container** `tools/chromium-build/Dockerfile` (Ubuntu 22.04, build dependencies installed as root at image build time). The Chromium checkout and `out/` directories live on a volume or bind mount outside the repository.
- **Targets:** `linux-dev` (now), then `win-x64`, `win-arm64`, `mac-arm64`, `mac-x64`.
- **Builds:** release builds without debug symbols, to fit the disk; incremental builds for development. Disk use is recorded at each gate.
- **Tests:**
  - Chromium's unit tests and `browser_tests` for every component we patch;
  - our own `browser_tests` for VietBrowser behavior, tagged with `covers: capability/requirement#scenario` comments (the paused foundation's traceability convention);
  - a ChromeDriver-based smoke test of the built browser: start, navigate over HTTPS, tabs, windows, quit.
- **Traffic test:** the browser runs in its own network namespace inside the container. A DNS and TLS SNI capture (`tcpdump`) lists every host contacted, with no interception of content. Hosts are compared with the connection list.

### D8. Gates

Same model as the paused foundation (design D15 there): each gate has an ID, a pass criterion and a fallback, and is recorded as `PENDING`, `PASSED`, `FAILED` or `DEFERRED` with evidence in `docs/architecture/fork-gates.md`.

| Gate | Pass criterion | Needs | Fallback |
|---|---|---|---|
| F1 Linux build | Vanilla Chromium at the pinned version builds in the container and opens a test page; build time, peak RAM and disk recorded | host | Fewer parallel jobs; release-only builds; free disk |
| F2 Overlay | Branded build from `fork/` (patches + `src/vietbrowser`) builds and passes the smoke test; patch footprint reported | F1 | Move logic into hooks; split patches |
| F3 Rebase dry run | Rebase from the pinned major to the next tracked major: all checks green; hours and conflicts recorded | F2 | Shrink the patch series; revisit D3 |
| F4 Security update dry run | A patch-level update of the tracked branch reaches a verified build within 3 working days | F2 | Automate more steps; revisit D3 |
| F5 Background connections | The traffic test passes on Linux: first run plus 10 minutes idle | F2 | Disable or list the offending feature |
| F6 Windows build | `win-x64` and `win-arm64` build (cross-compiled or native) and pass the smoke test on Windows | Windows toolchain or machine | DEFERRED |
| F7 macOS build | `mac-arm64` and `mac-x64` build and pass the smoke test | a Mac | DEFERRED |
| F8 Signing | Signed Windows installer; signed and notarized macOS app | signing identities | DEFERRED |
| F9 Vietnamese input | Telex in the address bar with matching history: no corruption (Linux IBus now; Windows Unikey/EVKey and macOS later) | F2 | Record as a known issue; fix in a follow-up change |

### D9. Carry-over from the paused foundation

For each of the 13 paused capabilities (trust-boundaries, engine-host, browser-shell, tab-management, navigation, omnibox, browsing-history, browser-settings, connection-security, safe-browsing, site-permissions, localization, accessibility), every requirement is classified:
- **met by Chromium:** no work;
- **customize:** a follow-up change;
- **drop:** with a reason.

The paused specs are read from `../wb_old/openspec/changes/establish-vietbrowser-foundation/specs/`. The output is `docs/product/requirements-carry-over.md` in this repository. The roadmap is then re-planned from it, and the paused change is marked paused in `../wb_old`, not archived.

**Expected shape** [A], to be confirmed by the review:
- engine-host, browser-shell and trust-boundaries are mostly met by Chromium, or replaced by D4 and D10;
- safe-browsing depends on the D4 provider decision;
- omnibox and history Vietnamese features (diacritic-insensitive matching, local-only suggestions) and the vertical-tabs change are "customize".

### D10. Release verification

`fork/scripts/verify.py` runs on every release candidate and fails it on any of:
- **version currency:** the release record against Chrome's published releases of the tracked branch. Data comes from the Chromium release dashboard; the source is listed in the connection list of the build machine, not the browser.
- **no Google keys or client IDs** in the build;
- **unlisted background connections** (traffic test);
- **string audit failures**;
- **missing `vi` or `en` translations**;
- **no security-data source configured**;
- **an unsigned build** (release builds only; development builds are labelled).

## Risks / Trade-offs

- [One developer cannot keep up with rebases and security releases] → Extended Stable, a thin overlay, automation, and measured dry runs (F3, F4). The owner decides on staffing before public release, using the measured numbers.
- [The patch series grows with every feature and rebases get slower] → a patch budget reported on every rebase; new behavior in `src/vietbrowser/` behind hooks.
- [Google's terms (component updates, Chrome Web Store, sign-in) block a planned path] → a terms review (task 0.5) before relying on any of them; the connection list makes every dependency visible.
- [No phishing protection, DRM or proprietary codecs at first] → M1-F builds are internal only; the owner decides on a provider, the Widevine application and codec licensing (task 0.4); the UI states what is unavailable.
- [Disk and build time on one host (215 GB free; full builds take hours)] → release-only builds, recorded disk use, cleaning of old `out/` directories. Docker resources of other projects are not pruned.
- [No Windows or Mac machine] → gates F6-F8 stay `DEFERRED` and are never reported as passed; M1-F is not met until they pass.
- [Trademark misuse (Chrome name and logos)] → string audit and icon replacement are release checks.
- [Supply chain] → pinned depot_tools and Chromium revisions, checksum-verified tools in the container, signing keys held by the owner and never in the repository.

## Migration Plan

1. Done on 2026-12-09: the Tauri version (code, OpenSpec changes, git history, agent worktrees) moved to `../wb_old`, and this repository was started fresh with this change, the product documents and the OpenSpec skills.
2. Mark `establish-vietbrowser-foundation` paused in its tasks and proposal, in `../wb_old` (task 0.1). Keep branch `m1-linux` and the agent worktrees as they are.
3. Add `fork/` and `tools/chromium-build/` in this repository.
4. Update the README, capability map and roadmap to the Chromium plan (D9).
5. Rollback: the paused Tauri foundation remains intact in `../wb_old`, and branch `m1-linux` is also on the GitHub fork. Returning to it needs only an owner decision and an update to the foundation change.

## Open Questions

- ADR-0008's text: needed to cross-reference the new ADR. It does not change this plan.
- The owner's publisher name, bundle identifier and signing identities: needed only by the deferred signing and Windows/macOS tasks.

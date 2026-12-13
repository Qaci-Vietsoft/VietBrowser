# Tasks

**Status tags.**
- `READY`: can start now. Tasks inside a group run in the order listed.
- `BLOCKED: <tasks or gates>`: waits for those tasks to be completed, or those gates to be `PASSED` in `docs/architecture/fork-gates.md` (design D8).
- `OWNER`: needs an owner decision, recorded in task 0.4.
- `DEFERRED: <prerequisite>`: needs a machine or identity the project does not have yet. A deferred task is never reported as passed.

**Evidence.**
- Our tests carry `covers: capability/requirement-slug#scenario-slug` comments, the convention of the paused foundation.
- A scenario counts as verified only by a test, or a recorded manual procedure, run against a VietBrowser build on the platform it names.
- A dry run is reported as a dry run.

**Local gate.** `fork/scripts/verify.py` (design D10), available from task 2.4 and extended by later tasks.

```mermaid
flowchart LR
  G0["0 Decisions + housekeeping"] --> G1["1 Build env + vanilla Chromium (F1)"]
  G1 --> G2["2 Overlay + identity (F2)"]
  G2 --> G3["3 Google services boundary (F5)"]
  G2 --> G4["4 Localization (F9)"]
  G2 --> G5["5 Security currency (F3, F4)"]
  G0 --> G6["6 Carry-over + product docs"]
  G1 --> G6
  G3 --> G8L["8.1 Linux acceptance"]
  G4 --> G8L
  G5 --> G8L
  G6 --> G8L
  G2 --> G7["7 Windows + macOS (DEFERRED)"]
  G7 --> G8R["8.2 Release acceptance (DEFERRED)"]
  G8L --> G8R
```

## 0. Decisions and housekeeping

- [x] 0.1 `READY` Mark `establish-vietbrowser-foundation` as paused, in `../wb_old`: add a status line at the top of its `proposal.md` and `tasks.md` naming this change and the owner decision of 2026-12-09, and commit it there. Verify that `openspec validate establish-vietbrowser-foundation` passes in `../wb_old`, and that the commit shows only the added lines, with no checkbox changed.
- [x] 0.2 `READY` In `../wb_old`, add a "needs revision after the Chromium decision" status line to the proposals of `add-vertical-tabs` (it relies on the Tauri chrome layout protocol) and `spike-mobile-apps` (it relies on a Tauri mobile shell). Verify that both changes still validate there.
- [x] 0.3 `READY` Write the ADR `docs/architecture/adr/chromium-fork.md` from design D1: decision, options compared, sources and consequences. Leave a placeholder for the ADR-0008 cross-reference until the owner provides that text. Verify that every link in the ADR resolves.
- [ ] 0.4 `OWNER` Record the owner's decisions in `docs/architecture/fork-decisions.md`. For each item give the options, the choice, the date and who decided; undecided items stay listed as open, and the tasks that depend on them stay blocked. Verify that the file lists all items below and that each dependent task's tag matches its item's state. Items:
  - (a) build machines: a Windows machine, or one-time access to make the toolchain package, and a Mac;
  - (b) publisher name, bundle identifier, AppUserModelID and signing identities;
  - (c) the tracked channel (Extended Stable [P]) and the security-fix target (7 / 14 days [P]), design D3;
  - (d) the security-data source (design D4: a, b or c);
  - (e) the phishing-protection provider;
  - (f) the Widevine licence application, to start early because of its lead time;
  - (g) proprietary codec licensing;
  - (h) staffing for fork maintenance, decided after gates F3 and F4;
  - (i) Google's other key-free services found by the traffic test: network time and spell-check dictionary downloads (added 2026-12-09, task 3.8).
- [x] 0.5 `READY` Terms review, as desk research with dated sources, written to `docs/architecture/fork-terms-review.md`. Cover: Chromium's component-update service; installing from the Chrome Web Store in a Chromium-based browser; Google sign-in in a fork; Chromium's API-key terms; and the licences of any ungoogled-chromium or Brave patches considered for reuse. State for each item whether legal advice is needed; this review is not legal advice. Verify that every finding cites a source and date.

## 1. Build environment and vanilla Chromium (gate F1)

- [x] 1.1 `READY` Create `tools/chromium-build/Dockerfile`: Ubuntu 22.04, Chromium's build dependencies installed as root when the image is built, depot_tools at a pinned commit, tools verified by checksum. Add `fork/scripts/build_env.py`, which runs a command in the container with the Chromium checkout mounted from `$VB_CHROMIUM_ROOT`. Verify that the image builds, and that `gn --version` and `python3 --version` run through `build_env.py`.
- [x] 1.2 `BLOCKED: 1.1` Pin the Chromium version:
  - write `fork/chromium.version` (version, branch, channel, date) from the Chromium release dashboard, using the channel from 0.4(c), or Extended Stable until it is decided;
  - write `fork/scripts/sync.py`, which fetches that tag without history and runs `gclient sync`.

  Verify that the checkout's `chrome/VERSION` matches the pin, and record the checkout's disk use. Free disk must stay above 60 GB; other projects' Docker resources are not pruned.
- [x] 1.3 `BLOCKED: 1.2` Build vanilla Chromium (`linux-dev`, release build, no debug symbols, no Google keys) in the container. Verify that the built browser opens a local test page headless. Record build time, peak RAM and disk in `docs/architecture/fork-gates.md` (gate F1).

## 2. Overlay and identity (gate F2)

- [x] 2.1 `BLOCKED: F1` Create the `fork/` layout (design D2), plus `fork/scripts/apply.py` and `fork/scripts/build.py`:
  - `apply.py` links `src/vietbrowser`, copies branding and applies the patches in order. It stops on any rejected hunk.
  - `build.py` uses `fork/config/<target>.gn`.

  Verify that applying twice on a clean checkout changes nothing the second time, and that `apply.py --check` reports the patch footprint (patches and files touched).
- [x] 2.2 `BLOCKED: 2.1` Branding:
  - the product name, icons and branding values;
  - installer and bundle names, with `dev` placeholders until 0.4(b) is decided;
  - the user-data directory (design D5).

  Verify browser tests for:
  - `browser-identity/product-name-in-the-user-interface#about-page`;
  - `browser-identity/version-information#versions-on-the-about-page`;
  - `browser-identity/separate-application-identity#installed-beside-google-chrome`, on Linux, beside a stock Chromium build with its own profile.
- [x] 2.3 `BLOCKED: 2.2` User-Agent and client-hints brands (design D5). Verify browser tests that read `navigator.userAgent` and `navigator.userAgentData.brands`, plus a captured `Sec-CH-UA` header (`browser-identity/identification-sent-to-websites#*`).
- [x] 2.4 `BLOCKED: 2.2` Start `fork/scripts/verify.py` with the string audit and `fork/string-audit.json` (allowed exceptions). Verify that `browser-identity/product-name-in-the-user-interface#string-audit-before-release` passes on the branded build, and fails when a test catalog contains a planted "Google Chrome" string.
- [x] 2.5 `BLOCKED: 2.2` Label Linux builds as development builds on the about page. Verify a browser test for `platform-support/linux-development-builds#linux-build-identifies-itself`.
- [x] 2.6 `BLOCKED: 2.2-2.5` Add a ChromeDriver smoke test: start, open an HTTPS page from a local test server, open a second tab and a second window, quit. Verify that it passes on the Linux branded build, and record gate F2 with the patch footprint.

## 3. Google services boundary (gate F5)

- [x] 3.1 `BLOCKED: F2` Configure release builds without keys. Turn off browser sign-in and sync, translation, Safe Browsing lookups and reporting, the spelling service, usage statistics and crash upload, and Google-specific new-tab content (design D4). Verify:
  - `background-connections/no-google-private-apis#build-without-google-api-keys` (verify.py inspects the build arguments and binary strings for keys and client IDs);
  - browser tests showing that each turned-off entry point is hidden or unavailable.
- [x] 3.2 `BLOCKED: 3.1` Show "unavailable" states in settings for phishing protection, translation and sync. Verify browser tests for `background-connections/unavailable-services-shown-as-unavailable#*`.
- [x] 3.3 `BLOCKED: 3.1` Make signing in to Google on a website leave the browser signed out. Verify a browser test that maps the Google accounts host to a local test server (no network) and checks that no browser sign-in, sync offer or profile link appears (`background-connections/no-google-private-apis#signing-in-to-google-on-a-website`).
- [x] 3.4 `BLOCKED: 3.1` Check the diagnostics defaults. Verify `background-connections/no-usage-statistics-or-crash-reports-without-consent#fresh-install`: both settings are off on a fresh profile, and the traffic test run after a forced renderer crash shows no reporting host.
- [ ] 3.5 `BLOCKED: 0.4(d), 0.4(i)` Create `fork/connection-list.json` and the traffic test (a network namespace in the container, with DNS and TLS SNI capture), and add the test to verify.py. Verify that `background-connections/listed-background-connections#first-run-and-idle` passes, that `#password-submission` passes (the traffic test submits synthetic credentials on a local test page, so connections triggered by a password form are recorded too), and that `#unlisted-connection-added-by-a-code-change` fails a test build with a planted fetch. Record gate F5.

  Status 2026-12-09: the traffic test, the connection list and the planted-fetch check are done (gate record in `docs/architecture/fork-gates.md`). `#first-run-and-idle` and `#password-submission` still fail on hosts listed as `pending` decisions 0.4(d) and 0.4(i).
- [ ] 3.6 `BLOCKED: 0.4(d), 0.5, 3.5` Configure the security-data source chosen in 0.4(d). Verify `background-connections/security-data-kept-current-from-a-listed-source#*`: verify.py fails without a source and passes with one, and the traffic test shows the source host is on the list.
- [x] 3.7 `BLOCKED: 3.2` Turn off password breach warnings when no API key is configured: the leak-check service makes no request for a signed-out user, whatever the setting, and the security settings show the feature as unavailable in English and Vietnamese. Keep Chromium's behavior when a key is configured. Verify:
  - a runtime check on the build before and after the change: synthetic credentials submitted on a local page, with the net log searched for the leak-check endpoint and no traffic leaving the machine;
  - browser tests for `background-connections/unavailable-services-shown-as-unavailable#password-breach-warnings-without-a-provider`, each with a positive control that configures a test API key;
  - Chromium's leak-check factory unit tests, updated for the no-key case.
- [x] 3.8 `BLOCKED: 3.5 (the traffic test)` Turn off the background Google requests that the traffic test found and that need no owner decision. Keep Chromium's behavior where a key or browser sign-in is configured.
  - Autofill's form queries and votes (`content-autofill.googleapis.com`), when no API key is configured;
  - the accounts check (`accounts.google.com/ListAccounts`), when browser sign-in is not allowed;
  - the AI Mode eligibility check (`www.google.com/async/folae`), with Google's AI Mode entry points in the address bar and new-tab page;
  - the new-tab page's background suggestion prefetch (`www.google.com/complete/search`);
  - preconnecting to the default search engine.

  List the remaining hosts (component updates, network time, spell-check dictionaries) in `fork/connection-list.json` as `pending` owner decisions 0.4(d) and 0.4(i). Verify:
  - browser tests for each request, each with a positive control that turns Chromium's behavior back on and sees the request;
  - the unit tests of the patched Chromium components;
  - the traffic test, showing no host other than the `pending` ones.

## 4. Localization (gate F9)

- [x] 4.1 `BLOCKED: F2` Ship only the `vi` and `en-US` locales. Add VietBrowser's strings to both catalogs, and add a catalog check to verify.py. Verify `localization/supported-ui-languages#*`.
- [x] 4.2 `BLOCKED: 4.1` Add the first-run language hook (design D6). Verify browser tests with Linux language lists, the Linux forms of `localization/first-run-language-from-the-operating-system#*`. The Windows and macOS forms run in 7.1 and 7.2.
- [x] 4.3 `BLOCKED: 4.1` Change the language with a relaunch that restores windows and tabs, on Linux. Verify `localization/changing-the-interface-language#switch-to-english` on Linux. The macOS per-application language form runs in 7.2.
  - Open: in one real relaunch out of 42, only the settings tab came back; the cause is not known (fork-gates.md, 2026-12-11).
- [x] 4.4 `BLOCKED: 4.1` Set the default `Accept-Language` from the interface language. Verify a header captured by a local server, for `localization/content-language-preference#vietnamese-preference`.
- [x] 4.5 `BLOCKED: 4.1` Reproduce and fix Telex corruption in the address bar (design D6):
  - first on Linux, with an IBus Vietnamese engine under Xvfb;
  - write the Unikey/EVKey (Windows) and macOS input-source procedures into `docs/quality/manual-tests.md`.

  Verify `localization/vietnamese-input-in-browser-fields#*` on Linux, automated where feasible and otherwise by running and recording the manual procedure. Record gate F9 for Linux.

## 5. Security currency (gates F3, F4)

- [x] 5.1 `BLOCKED: F2` Add the release record, and verify.py's version-currency and supported-branch checks, using the Chromium release dashboard data for the tracked channel. Verify the following with recorded fixture data (a past release list) plus one live run:
  - `engine-security-currency/built-from-a-tracked-chromium-branch#release-record`;
  - `engine-security-currency/release-blocked-when-security-fixes-are-missing#*`;
  - `engine-security-currency/supported-branch-only#*`.
- [x] 5.2 `BLOCKED: 5.1` Write `fork/scripts/rebase.py` (sync the new tag, apply, report rejected hunks and the footprint) and `docs/development/fork-maintenance.md` (the rebase and security-release runbook, and the security release log format). Verify that the runbook's commands run as written on the current tag.
- [ ] 5.3 `BLOCKED: 5.2, 2.6, 3.5, 4.1` Rebase dry run onto the next tracked major, ending with every check green. Record hours spent and conflicts (gate F3).
- [ ] 5.4 `BLOCKED: 5.2` Security-update dry run: apply the next patch-level release of the tracked branch and reach a verified build. Record elapsed working time (gate F4) and a security release log entry. This is dry-run evidence for `engine-security-currency/security-fixes-within-the-target-time#*`; the scenarios stay unverified until releases are published (`add-installer-and-updates`).

## 6. Carry-over and product documents

- [x] 6.1 `READY` Write the carry-over classification in `docs/product/requirements-carry-over.md` (design D9). Classify every requirement of the 13 paused foundation specs (`../wb_old/openspec/changes/establish-vietbrowser-foundation/specs/`) as met by Chromium, customize, or drop, with a reason and a Chromium source reference. Verify by script that every requirement header in the paused specs appears exactly once in the matrix.
- [x] 6.2 `BLOCKED: 6.1, F2` Check each "met by Chromium" claim on the Linux branded build, with a recorded behavior check or a cited Chromium test. Verify that no claim is left without a check, and move failed claims to "customize".
- [x] 6.3 `BLOCKED: 6.2` Update the product documents:
  - `docs/product/capability-map.md`: engine-support column to Chromium, our own code, or a service; macOS becomes a release platform;
  - `docs/product/roadmap.md`: M1-F, follow-up changes from 6.2, installer and updates, provider decisions;
  - `README.md`: status, stack, how to build the fork.

  Verify that the links resolve and that the README's build commands run as written on the host.
- [ ] 6.4 `BLOCKED: 6.3` Update the engine row of the comparison sheet to the decision and plan. Verify that the sheet shows the new text.

## 7. Windows and macOS

- [ ] 7.1 `DEFERRED: Windows 10 and ARM64 machines; 0.4(b) for the identity scenarios` (0.4(a) for Windows decided 2026-12-13: a Windows 11 virtual machine on the build server) Build `win-x64` and `win-arm64` (cross-compiled from Linux with the packaged toolchain, or on Windows). Verify:
  - the smoke test on Windows 10 and Windows 11 x64, and on Windows 11 ARM64;
  - `browser-identity/separate-application-identity#*`, including default-browser registration;
  - the Windows form of the first-run language scenarios.

  Record gate F6.

  Progress on 2026-12-13 ([`fork-gates.md`](../../../docs/architecture/fork-gates.md), record of that date; not done):
  - done on Windows 11 x64, in the virtual machine: the `win-x64` build (`fork/config/win-dev.gn`, patches 0034 and 0035), the smoke test (14 of 14 checks), `vietbrowser_unittests` (42 of 42) and `vietbrowser_browser_tests` (182 of 182);
  - the Windows form of the first-run language scenarios: browser tests that set Windows' preferred UI languages (`ScopedSystemUiLanguages`), and the installed browser following Windows' display language, Vietnamese and then English;
  - not done: `win-arm64`, Windows 10, ARM64 machines, and the identity scenarios (the install folder and publisher are still Chromium's until 0.4(b)).
- [ ] 7.2 `DEFERRED: 0.4(a) Mac` Build `mac-arm64` and `mac-x64`. Verify:
  - the smoke test on Apple Silicon and Intel;
  - the identity scenarios;
  - `localization/first-run-language-from-the-operating-system#macos-with-vietnamese-after-french`;
  - the macOS form of `#switch-to-english`.

  Record gate F7.
- [ ] 7.3 `DEFERRED: 0.4(b) signing identities` Sign the Windows installer and binaries; sign and notarize the macOS app. Verify `platform-support/signed-release-builds#*` and record gate F8.
- [ ] 7.4 `DEFERRED: 7.1, 7.2` On the Windows and macOS builds, run:
  - the traffic test;
  - the string and catalog checks;
  - the Vietnamese input procedures (Unikey and EVKey on Windows, Telex input source on macOS; gate F9);
  - `platform-support/release-platforms#operating-system-too-old` on each OS.

  Verify that all pass, or are recorded as failures with an issue.
- [ ] 7.5 `DEFERRED: 7.1-7.4` Run the release-candidate smoke test on all four platform and processor combinations. Verify `platform-support/release-platforms#smoke-test-on-each-release-platform`.

## 8. Acceptance

- [ ] 8.1 `BLOCKED: Groups 1-6` Linux acceptance: run verify.py on the Linux development build (every check except signing), the smoke test, and all VietBrowser browser tests. Verify that all are green and that gates F1-F5 and F9 (Linux) are recorded. Record the Linux part of M1-F in `docs/architecture/fork-gates.md`, without claiming release readiness.
- [ ] 8.2 `DEFERRED: Group 7` Release acceptance on Windows and macOS: full verify.py, including signing, then owner review. Verify that gates F6-F8 are `PASSED` before M1-F is recorded as met.

# Proposal

## Why

Everyday Vietnamese users were chosen as the first group to protect (2026-12-10). The other option was organisations facing targeted attacks. The harms they meet most are:
- scam and phishing sites: fake banks, e-wallets, government services and shops;
- passwords that have leaked in data breaches and are reused;
- malware that steals saved passwords and signed-in sessions ("infostealers").

Against these, VietBrowser is weaker today than Chrome and Cốc Cốc:
- phishing protection and password breach warnings are shown as unavailable, because both were Google services (design D4 of `establish-chromium-fork`);
- Chromium's offline lookalike warnings know 8,464 popular domains, but no Vietnamese bank or e-wallet;
- some protections Chrome turns on through its server-side experiments are off in the code our builds use: HTTPS by default, and the network-service sandbox on Windows;
- nothing measures any of this, so "secure" is only a claim.

A public release needs a phishing-protection provider in any case (D4, decision 0.4(e)). This change chooses how to provide one, and the other protections, without giving up the rule that no browsing data goes to Google.

## What Changes

- **One principle for security services:** a service may run only if nothing that identifies the user, the page or the password leaves the device. That means on-device lists, short hash prefixes, padded answers, and VietBrowser's own server in front of any third party.
- **Phishing and scam protection:**
  - Chromium's Safe Browsing client, with its on-device lists, warning pages and download URL checks, points to a VietBrowser list server instead of Google's;
  - that server combines a global feed (Google Web Risk or another) with Vietnamese sources (Vietnam's NCSC and ChongLuaDao, if agreements allow);
  - warning pages are in Vietnamese, and link to the provider's "report a mistake" page, not to Google.
- **Lookalike warnings for Vietnamese sites:** Vietnamese banks, e-wallets, government services and large shops are added to Chromium's offline lookalike list. A site such as `vietcornbank.com.vn` then gets a warning naming the real site, with no network request.
- **Password breach warnings without Google:**
  - submitted and saved passwords are checked against known breaches by sending only the first 5 characters of the password's SHA-1 hash, with padded answers (the Pwned Passwords range method), and never the username;
  - the warning says the *password* appeared in a breach, not that the account was breached;
  - a check of all saved passwords is available in settings.
- **Stored-login protection:** saved passwords and cookies are encrypted with keys the operating system protects:
  - on Windows, encryption bound to VietBrowser itself (Chromium's app-bound encryption), so other programs running as the same user cannot simply decrypt them;
  - on macOS, the Keychain;
  - device-bound sessions stay on, so stolen session cookies stop working quickly on sites that support them.
- **Security feature parity with Chrome:** a reviewed list of the protections Chrome turns on remotely. Each one is on in our builds or off for a recorded reason, and release verification checks it.
- **A security scorecard for every release candidate**, recording:
  - phishing detection and false positives on a Vietnamese and a global test set;
  - time to block new scam sites;
  - the patch gap;
  - the parity count;
  - the age of the certificate data;
  - the breach-check result;
  - an infostealer simulation per platform.

  A public release is blocked below the owner's thresholds.

Not in this change:
- faster security-fix targets or an auto-updater: the target is owner decision 0.4(c) of `establish-chromium-fork`, and updates belong to `add-installer-and-updates`. The scorecard does report the patch gap;
- the security data source (certificate revocation lists, certificate-log lists): task 3.6 of `establish-chromium-fork`, decision 0.4(d);
- protections aimed at targeted attacks (option B): turning off the JavaScript JIT on unfamiliar sites, and enterprise policies;
- ad and tracker blocking, and extension vetting;
- Google's file-scanning service for downloads; only URL lists and file-type warnings are used.

## Capabilities

### New Capabilities
- `phishing-protection`: warnings for phishing, scam and malware sites from on-device lists kept current from a listed VietBrowser server, plus lookalike warnings for Vietnamese sites. Covers the data that may leave the device, list freshness, the warning pages and reporting mistakes.
- `password-breach-check`: warnings when a password appears in a known breach, checked without the password or username leaving the device. Covers the check at sign-in, the check of saved passwords, the wording, and what happens when the service cannot be reached.
- `stored-login-protection`: how saved passwords and session cookies are protected at rest on each release platform, and against stolen-cookie reuse.
- `security-feature-parity`: the reviewed list of protections Chrome enables remotely, and the release check that keeps VietBrowser's defaults in line with it.
- `security-scorecard`: the security measurements recorded for every release candidate, and the thresholds that block a public release.

### Modified Capabilities
None. `background-connections`, `engine-security-currency` and `browser-identity` exist only in the unarchived change `establish-chromium-fork`, and their requirements stay as written there:
- "Unavailable services shown as unavailable" still applies while no provider is configured;
- the new list and breach-check connections are added to `fork/connection-list.json` under "Listed background connections only".

## Impact

- **New code:**
  - in `fork/src/vietbrowser/browser/`: a breach check behind `LeakDetectionCheckFactory::TryCreateLeakCheck` (where patch 0012 cuts in today), the provider switches in `services/google_services.h`, and strings;
  - `fork/security-features.json` (the parity list), and a Vietnamese lookalike domain list with sources;
  - `fork/scripts/scorecard.py`, plus checks in `verify.py`, with tests.
- **Patches:**
  - Safe Browsing's server address (`sb_protocol_manager_util.cc`, protocol v4) and warning-page links;
  - the lookalike domain list and its generated skeletons;
  - feature defaults, through patch 0008's hooks.
- **New service:** a VietBrowser security server (list updates, hash-prefix lookups, breach-check proxy), with a logging policy, hosting and monitoring. This is the first server VietBrowser operates.
- **Depends on:**
  - owner decision 0.4(e) (now with concrete options);
  - data agreements with the Vietnamese sources;
  - Windows and macOS builds (tasks 7.1, 7.2) for the stored-login checks;
  - the Windows installer (`add-installer-and-updates`) for app-bound encryption.
- **Owner decisions added:**
  - the global feed and its cost;
  - the Vietnamese sources;
  - server hosting and the logging policy;
  - the breach-check source;
  - the scorecard thresholds.
- **Docs:**
  - a page for users, in Vietnamese and English, on what is protected and what is sent;
  - `docs/architecture/fork-decisions.md`;
  - results and timings in `docs/architecture/fork-gates.md`.

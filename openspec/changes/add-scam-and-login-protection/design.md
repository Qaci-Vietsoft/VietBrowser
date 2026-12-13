# Design

Markers: [K] known (documented, or read in the Chromium 156 checkout at `~/vb-chromium/src`), [A] assumption to check in a task, [P] proposed, for the owner to confirm.

## Context

- **Services boundary today:**
  - `fork/src/vietbrowser/browser/services/google_services.{h,cc}` decides which Google services are available. Patch 0008 calls its `OverrideFeatureDefaults` and `OverrideProfilePrefDefaults` hooks [K].
  - Safe Browsing is off through the pref default `kSafeBrowsingEnabled = false`, and the settings show it as unavailable (patch 0011) [K].
  - Patch 0012 makes `LeakDetectionCheckFactoryImpl::TryCreateLeakCheck` return no check when there is no API key [K].
- **Safe Browsing client:**
  - The on-device lists use protocol v4 from `https://safebrowsing.googleapis.com/v4` (`sb_protocol_manager_util.cc`); `kLocalListsUseSBv5` is disabled [K].
  - With Safe Browsing on, the client also has Google endpoints beyond the lists [K]:
    - download pings (`sb-ssl.google.com/safebrowsing/clientreport/download`);
    - client-side phishing reports (`…/clientreport/phishing`);
    - password-reuse reports (`…/clientreport/login`);
    - incident reports, uploads for scanning, extension telemetry, and real-time URL checks;
    - hash-prefix real-time lookups. `kHashPrefixRealTimeLookups` is *enabled by default*, and sends through a Google relay at `ohttp-relay-safebrowsing-chrome.google.fastly-edge.com`, with keys from `www.gstatic.com` [K].
- **Lookalike warnings:**
  - `components/url_formatter/spoof_checks/top_domains/domains.list` has 8,464 domains from the Chrome UX Report of September 2023 [K].
  - The first 838 are the "top bucket", which also gets edit-distance checks (`kTopBucketEditDistanceSkeletons`) [K].
  - `domains.skeletons` is generated from the list by the host tool `make_top_domain_skeletons` and checked in [K].
  - There are no Vietnamese banks or e-wallets in the list. `24h.com.vn`, `shopee.vn`, `lazada.vn`, `zalo.me`, `dichvucong.gov.vn` and `vnexpress.net` are present [K].
- **Stored logins:**
  - Windows app-bound encryption is in `chrome/browser/os_crypt/` and `chrome/elevation_service/`. The level `PROTECTION_PATH_VALIDATION` is only safe for executables in a trusted path such as Program Files (README in `chrome/browser/os_crypt/`) [K].
  - On macOS the Keychain item is "Chromium Safe Storage" unless the build has Google Chrome branding (`components/os_crypt/common/keychain_password_mac.mm`). VietBrowser would therefore share its key with any Chromium build on the same Mac [K]. The Linux key provider has the same name [K].
  - `kDeviceBoundSessions` is enabled by default on Windows and macOS [K]. There is also a study `DeviceBoundSessionCredentialsMac` [K]. Answered in task 2.2: it is a macOS study, not a feature. It turns on `DeviceBoundSessionsForRestrictedSites` and three sign-in features (`EnableChromeRefreshTokenBinding`, `EnableOAuthMultiloginStandardCookiesBinding` and `EnableOAuthMultiloginStandardCookiesBindingForSecondaryPartitions`) that bind Google-account sessions. Browser sign-in is off in VietBrowser, so the study is not enabled; DBSC for other sites needs only `kDeviceBoundSessions` [K].
- **Feature defaults:**
  - `testing/variations/fieldtrial_testing_config.json` lists 1,059 studies [K]. A fork receives none of Google's field-trial configuration [K].
  - `kHttpsFirstBalancedModeAutoEnable` and `kNetworkServiceSandbox` are disabled in code; Chrome turns them on through studies [K].
- **Certificate transparency:** CT is enforced only while the built-in log data is at most 70 days old (`IsLogDataTimely`) [K]. Its update source belongs to task 3.6 of `establish-chromium-fork`.
- **Platforms:** Linux is the development platform. Windows and macOS are the release platforms, and their builds are deferred (tasks 7.1, 7.2 of `establish-chromium-fork`) [K].

See proposal.md for why this change exists.

## Goals / Non-Goals

**Goals:**
- Turn Chromium's existing protections back on, against VietBrowser's own server, rather than write new ones. New client code is limited to the breach check and VietBrowser's lists.
- Everything that can be built and tested on the Linux host is done before any provider is chosen. The browser side is tested against local test servers. Owner decisions then only switch a configured address on.
- Every measure in the scorecard can be rerun by one command, with its data and timing recorded.

**Non-Goals:**
- Real-time URL checks of any kind, in this change. Lists only. A later change could add hash-prefix real-time lookups through a VietBrowser relay.
- Scanning downloaded files, or sending file hashes. Downloads get the URL list check and Chromium's file-type warnings only.
- Changing the client-side phishing model, or downloading Google's models for it.
- A browser for organisations (option B).

## Decisions

### D1. Privacy rule for every security service

A security request may carry only:
- a hash prefix of at most 4 bytes, for URLs;
- 5 hexadecimal characters of a SHA-1 hash, for passwords;
- list state, such as list names, versions and checksums.

It never carries a full URL, a full hash, a username, a cookie or a page's content [P].

Requests go only to VietBrowser's server, which is on the connection list. That server forwards to a third party only what the client sent, never the user's IP address [P].

**Why:** the background-connections spec of `establish-chromium-fork` forbids unlisted connections and browsing data to Google. Brave shows that proxying Safe Browsing works, and Google then sees only the proxy's address.

**Alternative:** use Google directly with a commercial key. Rejected: the user's IP address goes to Google with every lookup.

### D2. Phishing protection: Chromium's client, VietBrowser's list server [P]

```
browser (v4 client, on-device lists)
   |  list updates + full-hash lookups (prefixes only)
   v
VietBrowser security server  -- logs no IP addresses
   |-- global feed: Web Risk computeDiff / hashes.search (or another feed)
   |-- Vietnamese feeds: NCSC, ChongLuaDao (by agreement)
   '-- VietBrowser's own lists: allowlist for false positives
```

- **Client:**
  - The v4 base URL becomes the configured VietBrowser server, through a patch to `sb_protocol_manager_util.cc`.
  - The server address is a build setting [P]. When it is empty, `IsPhishingProtectionAvailable()` stays false, and the "unavailable" state applies as today.
  - When it is set, `kSafeBrowsingEnabled` defaults to true, which is Standard protection.
- **Everything else in Safe Browsing stays off.** That covers every endpoint in Context except the list update and full-hash endpoints, through feature and pref defaults in `google_services.cc`:
  - `kHashPrefixRealTimeLookups` off;
  - Enhanced protection unavailable;
  - extended reporting off;
  - download pings off;
  - password-reuse reports off;
  - client-side detection reports off;
  - incident reporting off.

  The traffic test proves it: with protection on, no request goes to a Google host [P].
- **Server:**
  - It answers the two v4 calls the client makes, `threatListUpdates:fetch` and `fullHashes:find`, for the lists the desktop client uses: malware, social engineering, unwanted software and billing [A: exact list set in V4 `GetListsToCheck`].
  - Vietnamese entries are merged into the same lists, so the client needs no new list types. The server keeps its own list versions and checksums.
  - It asks Web Risk only for a full-hash lookup of a prefix the client sent. **Still open after the research of task 0.1** ([`security-providers.md`](../../../docs/architecture/security-providers.md) 1.3): the Web Risk docs say its information "must not be redistributed", while the Cloud terms let a customer build Web Risk into its own application for end users. Only Google's written confirmation settles it; it is an input to owner decision 0.2.
  - **Correction from task 0.1** (1.2, 1.3): `computeDiff` is free, but `hashes.search` costs USD 50.00 per 1,000 calls with no free tier. Web Risk-derived warnings must say "Advisory provided by Google" and link to one of Google's set "learn more" pages; warnings from other sources must not carry that attribution. Merged lists therefore need a source per entry, and the client needs per-source attribution, if Web Risk is chosen.
- **Warning pages:**
  - Chromium's pages, with Vietnamese strings from Chromium's translations. [A] checked in task 4.4: on the phishing, malware and unwanted-software pages, every one of the 26 strings has a Vietnamese translation. The 3 messages that VietBrowser's branding rewrites ("like Google Safe Browsing, which ...") have Vietnamese replacements, which a native speaker has not reviewed yet.
  - The links open pages on VietBrowser's security server, through patch 0020 to `safe_browsing_loud_error_ui.cc` (a change from the URL constants planned here):
    - "Learn more" opens the help page `/help/safe-browsing?hl=<language>`, in Vietnamese or English, written in `docs/help/`;
    - "Let us know" (report a mistake, on phishing pages) opens `/report?url=<blocked address>&hl=<language>` in a new tab;
    - the "recently found ..." link opens the same page in the current tab, as Chromium does.
  - The report page names the list that has the address and the source of the entry. It is the per-source attribution this design needs, and the place to report a mistake. Where reports go is open: fork-decisions (s9). The pages' host is the security server's, so it follows (s5) [P].
  - If Web Risk is chosen, its warnings link to Google's set pages instead (see the correction above).
  - The "Turn on Enhanced Protection" message is off on warnings: Enhanced protection is unavailable.
  - The extended-reporting links are hidden, because their opt-in is off. Their hidden text still says that reports go to Google, which is true of that feature.
- **False positives:** the server's allowlist removes an entry from the next list update. The browser updates at least every 60 minutes, which is the bound in the spec.

**Alternatives:**
- (b) A VietBrowser-only blocklist component, with our own code and warning page. Rejected: it rebuilds what Chromium has, with less testing.
- (c) Forward client requests to Google unchanged, as Brave does. Rejected: it needs Google's consumer Safe Browsing API, whose terms forbid commercial use (F-5 in `fork-terms-review.md`), and it cannot merge Vietnamese feeds.

**v4 vs v5:** Chromium may move the on-device lists to v5 (`kLocalListsUseSBv5`). The parity update check (D6) watches that default, and the server keeps its protocol layer separate from list building, so v5 endpoints can be added [P].

### D3. Vietnamese lookalike list [P]

- **Source list:** `fork/lookalike/vn-domains.json` holds each domain with its category, its source and a review date. Categories are bank, e-wallet, government and shop. Sources are:
  - the State Bank of Vietnam's lists of licensed credit institutions and payment intermediaries;
  - `.gov.vn` service portals;
  - the largest Vietnamese shopping, delivery and telecom sites.
- **Generation:**
  - A script inserts the domains into `domains.list`, banks and e-wallets inside the top bucket so that edit-distance lookalikes are caught too.
  - It regenerates `domains.skeletons` with `make_top_domain_skeletons` built in our container.
  - It writes both as one patch, which is regenerated on every Chromium update.
- A test checks that each listed domain has an entry in the generated trie, and that `vietcornbank.com.vn` maps to `vietcombank.com.vn`.
- Combo-squatting brand names: [K] checked in task 3.1. They do not come from the top bucket. Chromium uses a hard-coded list, `kBrandNamesForCSQ` in `lookalike_url_util.cc` (50 global brands), plus sites the user already engages with, and suggests brand + `.com` as the real site. Task 3.2's patch therefore adds the Vietnamese bank and e-wallet brands to that list, each with its real domain (`fork/lookalike/vn-domains.json`, `combo_squatting`). Brands of 4 letters or fewer are not checked.
- **Found while building task 3.2 (2026-12-11), checked in Chromium 156's code and by tests.** These change the bullets above:
  - **Plain-ASCII lookalikes:** Chromium compares a name's skeleton with the top domains only when the name has non-ASCII characters. `vietcornbank.com.vn` is plain ASCII, so it was treated as an edit-distance match, which only records metrics. Patch 0027 adds the plain-ASCII case for the protected Vietnamese sites only: the full-page warning naming the real site. Other top domains are unchanged.
  - **Edit distance:** Chromium checks edit distance and swapped letters only against the first 500 suitable domains of the top bucket (`make_top_domain_list_variables`). VietBrowser's block is at the end of the top bucket, so it is not among them. Against a top domain, an edit-distance match only records metrics anyway. "Edit-distance lookalikes are caught too" is therefore wrong. Measured: 8 of 474 one-letter typos get the warning, all "1" for "l" (for example `za1opay.vn`). `vietc0mbank.com.vn`, swapped letters and similar typos get no warning. Moving the block to the top of the list would give swapped letters a Safety Tip, but would drop about 60 global sites from those checks. That is a choice for the owner, not made here.
  - **Combo-squatting** warnings need a flag in the Safety Tips configuration. The brands were not added in task 3.2.
  - **All lookalike warnings need the Safety Tips configuration.** Without it, `LookalikeUrlService` checks nothing. Chromium downloads it through Google's component updater, which is registered in this build and depends on decision 0.4(d). Until the download, nothing is warned: for example in a fresh profile, or with no connection to Google. The browser tests load an empty configuration. `WithoutSafetyTipsConfiguration.NoWarning` records that nothing is warned without one. Open decision (s11) in `fork-decisions.md`.
  - **Generation** is `fork/scripts/lookalike.py`. Only the banks and e-wallets are built in (60 domains), as the owner asked on 2026-12-11 (`in_build` in `vn-domains.json`). The protected list is also compiled into `//vietbrowser/components/lookalikes`, which patch 0027 reads.

**Alternative:** a separate runtime list with our own matching code. Rejected: more code, and Chromium's matcher already handles skeletons, edit distance and the warning UI.

### D4. Password breach check [P]

- **Method:** SHA-1 of the password. The 5-character prefix goes to `GET /range/{prefix}` on the VietBrowser server with `Add-Padding: true`, and the suffix comparison happens on the device. The username is never involved. Real Pwned Passwords ranges now hold about 1,900 to 2,500 suffixes, not the documented 800, and padding adds about 150 to 200 zero-count lines (task 0.1, `security-providers.md` 3.1); the client accepts answers up to 256 KB.
- **Client:**
  - A VietBrowser implementation of the leak-check interface, created by `TryCreateLeakCheck` when a breach-check provider is configured. Patch 0012's no-key branch becomes "no provider".
  - The same implementation backs the bulk check in password settings. [K] read while implementing task 6.1 (the check of task 6.2): `BulkLeakCheckService` creates its check only through `LeakDetectionCheckFactory::TryCreateBulkLeakCheck`, so the factory patch (0012) covers both. No sign-in check stands before the factory: task 6.2's browser test runs the settings check in a profile that is not signed in.
  - It retries at most once, and the page submission never waits for it.
- **Wording:** Chromium's leak dialog and checkup strings are reviewed. Any that say or imply the account was breached are overridden in Vietnamese and English.
- **Server source, two options:**
  - (a) Forward the prefix to the Pwned Passwords range API (free, no key) and cache each range. Recommended to start [P].
  - (b) Host a copy of the Pwned Passwords data on our server, refreshed regularly. No third party is involved at request time, but it needs storage and a refresh job. **Correction from task 0.1** (`security-providers.md` 3.2, 3.3): about 2.2 billion hashes and 80 to 100 GB of text (an estimate from a sample; no official figure); no versioned releases, refreshed with the official downloader's incremental mode. HIBP's terms allow the API and the hash sets "for any lawful purpose, including within commercial products"; whether a range endpoint of our own counts as "a substantially similar service" is still open, and (b) is closer to that wording than (a).

  The choice is an owner decision.

**Alternatives:**
- An on-device filter. Rejected: a useful false-positive rate needs a download of the order of a gigabyte.
- Google's leak check. Rejected: it needs a Google key and sends a username hash.

### D5. Stored-login protection

- **Windows:**
  - The elevation service is built, branded and registered by VietBrowser's system-wide installer. That installer belongs to `add-installer-and-updates`, which this change depends on.
  - The service's CLSIDs, IIDs and names come from VietBrowser's install modes in `chrome/install_static/` [A: the exact files], not Chromium's.
  - System-wide installs use `PROTECTION_PATH_VALIDATION`. Per-user installs fall back to the user's data protection, and the scorecard says so [A: this matches Chrome's behaviour].
- **macOS and Linux:** a patch renames the Keychain service and account to "VietBrowser Safe Storage" / "VietBrowser". The names are not localized, as Chromium's comment requires. The Linux key name is renamed in the same patch, for consistency.
- **Device-bound sessions:** kept on. A local test site implements registration and refresh, to test the spec's scenarios on Windows and macOS (`fork/scripts/dbsc_test_site.py`, task 7.3). macOS needs no `DeviceBoundSessionCredentialsMac` feature: no feature of that name is in Chromium 156, the study of that name binds Google-account sessions (task 2.2, `fork/security-features.json`), and `kDeviceBoundSessions` is on by default on Windows and macOS (`net/base/features.cc`). Found in task 7.3:
  - Chromium handles the session headers only on a response with valid TLS and no certificate error, even on `localhost`. The test site therefore runs over HTTPS. Task 7.6 needs a test certificate that the Windows and macOS test machines trust, or the browser's `--ignore-certificate-errors-spki-list` switch, which shows a warning bar.
  - The site cannot tell a hardware-backed key from a software one, so task 7.6 checks that on the client.
- **Infostealer simulation** (`fork/scripts/infostealer_sim.py`, task 7.2): a test program, run as the same user, does what common infostealers do first:
  - reads the wrapped keys from `Local State`: the app-bound key, and the legacy key if present;
  - calls the Windows data-protection API on each.

  Narrowed in task 7.2: it reports only whether each call succeeded. It never keeps what comes out, and it decrypts no cookie or password. Exposure is inferred from the stored values' version tags, read by `fork/scripts/profile_scan.py`. A `v10` value is open to anyone who unwrapped the legacy key, a bare data-protection blob is open to the user's key, and plaintext is open to everyone.

  It runs on Windows only when a Windows machine exists. Until then it is recorded as not measured.
- **Profile scan** (`fork/scripts/profile_scan.py`, task 7.2): it classifies every stored secret by its version tag, and searches every profile file for the synthetic password. It prints no value or key. The expected tags:
  - Windows system-wide: `v20` (app-bound);
  - Windows per-user: `v10` (the user's key);
  - macOS: `v10` (Keychain);
  - Linux: `v11` or `v12`.

  A Linux `v10` value fails, because on Linux `v10` uses Chromium's fixed built-in key.

### D6. Security feature parity

- **List:** `fork/security-features.json` [P].
  - Each entry has the feature's C++ symbol and header, Chromium's default, Chrome's state with evidence (release notes, chromestatus, or the commit that flipped the default), VietBrowser's state, the reason, the reviewer and the date.
  - Studies judged not security-related go in the same file, with a reason, so that the update check stays quiet about them.
- **One source of truth:** a generator turns the list into the feature overrides that `OverrideFeatureDefaults` applies. A hand-written override cannot disagree with the list.
- **Runtime check:**
  - A switch, `--vietbrowser-dump-security-features=<file>`, writes the state of every listed feature and exits. It is compiled in from the same list [P].
  - `verify.py` starts the built browser with it and compares the output with the list.
- **Update check:** on each Chromium update, a script compares the studies in `fieldtrial_testing_config.json` and the feature defaults in security directories with the list. Rules in `fork/security-study-rules.json` decide what counts as security-related: name patterns, plus directories such as `components/safe_browsing`, `net`, `sandbox`, `components/os_crypt` and `components/lookalikes`.
- **Policy for enabling a study's feature [P]:** turn it on only if it improves security, and either:
  - there is public evidence that Chrome ships it to all Stable users on that platform, or
  - the owner accepts the risk in writing.

  This applies to HTTPS-first balanced mode and the Windows network-service sandbox [A: Chrome Stable state of each].

**Alternative:** copy Chrome's state blindly from the testing config. Rejected: the testing config says which studies exist, not what Chrome ships.

### D7. Scorecard and test sets [P]

- **Command:** `fork/scripts/scorecard.py` writes `scorecard.json` and a Markdown summary next to the release candidate's verification results. Each measure has a value or "not measured", a method, a data reference, a date and a duration. It also compares with the previous scorecard.
- **Phishing measure:**
  - A DevTools-protocol harness opens each address in a fresh profile, and records whether a Safe Browsing or lookalike warning appeared.
  - The same harness drives Chrome, Brave and Cốc Cốc, which are all Chromium-based [A: Cốc Cốc has a Linux build; if not, that column runs on Windows later].
- **Test sets:**
  - The Vietnamese dangerous set combines public scam reports collected by VietBrowser, and entries from global open feeds that target Vietnamese brands. A held-out source that is not used as a feed counts as independent.
  - The clean set has at least 250 addresses: Vietnamese banks, e-wallets, government portals and shops, plus global sites.
  - Each set is stored with its date and sources. Liveness is checked at test time.
- **Isolation:** browsers that do not warn will load live scam pages. The harness therefore runs in a disposable container or VM, with no saved logins and no personal data. It never interacts with a page.
- **Time to block:** a monitor polls the Vietnamese sources' new reports during a measuring period (7 days by default). It checks each new address against a default VietBrowser every 15 minutes until a warning appears, or for 48 hours.
- **Thresholds:** stored in `fork/security-thresholds.json` with who agreed them and when. The proposed starting values are:
  - at least 85% detection on each set;
  - 0 warnings on clean addresses;
  - 0 feature-parity differences;
  - certificate data at most 30 days old at release when no update source exists.

  The 85% / 0 false-positive pair follows the AV-Comparatives anti-phishing approval level.

### D8. The security server [P]

- **One service with three endpoints** (v4 list updates, v4 full hashes, breach ranges), plus a list builder job and a health page.
- **Code:** in `services/security-server/`, in Python like the repository's other tools. It grows from the local test list server that the browser tests use, so both speak the same protocol. Clients update every 30 to 60 minutes and full-hash lookups are rare, so Python's throughput is enough to start [A: measured under load before public release].
- **Logging:** no IP addresses, prefixes or user agents are logged on the lookup endpoints. Only aggregate counts and errors are kept. Rate limiting works on short-lived memory counters, not logs.
- **Hosting:** owner decision. Inputs:
  - latency for Vietnamese users;
  - Vietnam's data rules, which IP addresses may fall under. **Correction from task 0.1** (`security-providers.md` 5, not legal advice): the Cybersecurity Law 2018 ceased on 2026-07-01 (now Law 116/2025/QH15); Decree 53/2022 is replaced in substance by Decree 333/2026; Decree 13/2023 ceased on 2026-01-01 (now Decree 356/2025, under the Personal Data Protection Law 91/2025/QH15). Law 116 and Decree 333 require covered services to keep system logs with IP addresses for at least 12 months, which may conflict with the logging rule above. Whether the security server is a covered service is the first question for the owner's legal review;
  - cost;
  - the agreements with NCSC and ChongLuaDao.
- **Monitoring:**
  - list freshness, alerting when a feed is more than 2 hours stale;
  - the error rate;
  - an alert when a clean-set address appears in a built list.

## Risks / Trade-offs

- **[Web Risk terms or price do not allow serving our clients]** → task 0.2 checks the terms first. Other global feeds are the fallback, with the scorecard showing any loss in detection.
- **[Vietnamese sources give no feed access]** → the global feed plus the lookalike list still ship. The Vietnamese detection measure then shows the gap honestly, and the release thresholds decide whether a public release is allowed.
- **[A false positive blocks a popular Vietnamese site]** → the allowlist goes out with the next update (60 minutes at most), and the clean set is checked against every built list before it is served.
- **[The server sees users' IP addresses and prefixes]** → no logging (D8), a published policy, and the prefix size from D1. A later relay could hide the IP address from VietBrowser too.
- **[The server goes down]** → the lists already on the device keep working. The settings say the lists are out of date after 24 hours, as the spec requires. Breach checks fail quietly. **Found 2026-12-11 (task 4.3):** "keep working" is wrong for Chromium's v4 client. The lists on the device hold 4-byte prefixes, and a match warns only after the server confirms the full hash. With the server out of reach, `security_test.py` showed that a listed page is looked up and then opens with no warning. The settings message (patch 0028) works. What protection should remain is open decision (s12).
- **[An upstream Chromium change re-enables a Google endpoint]** → the traffic test runs on every build with protection on, and the parity update check flags changed defaults.
- **[Enabling a study's feature that Chrome still tests causes breakage]** → the D6 policy, a smoke test per platform, and the feature can be turned off in the list with a reason.
- **[Running live scam pages in tests]** → the D7 isolation, and no credentials anywhere in the test environment.
- **[Stored-login protection cannot be verified until Windows and macOS builds exist]** → the scorecard records "not measured", which blocks a public release. The tasks are marked `DEFERRED`.

## Migration Plan

- There is no installed base to migrate: no public VietBrowser release exists [K]. The Keychain rename therefore needs no data migration [K].
- **Rollout:**
  1. Builds with no provider configured: unchanged behaviour (unavailable states).
  2. Test builds against local test servers on the Linux host.
  3. Internal builds against the real server once decided.
  4. Public release only after a scorecard meets the thresholds.
- **Rollback:**
  - Clearing the server address in the build setting returns the browser to the "unavailable" state.
  - On the server side, an empty list update clears the lists.

## Open Questions

- The exact list update interval within the 60-minute bound: tune it from server load once the server runs.
- Whether a later change adds hash-prefix real-time lookups through a VietBrowser relay, after the list-only scorecard is known.

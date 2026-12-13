# Tasks

**Status tags.** The same as in `establish-chromium-fork`:
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision.
- `DEFERRED: <prerequisite>`: needs a machine or a change the project does not have yet. A deferred task is never reported as passed.

Tasks named `EC x.y` belong to `establish-chromium-fork`. `add-installer-and-updates` is the planned installer change.

**Evidence.**
- A scenario counts as verified only by a test, or a recorded manual procedure, run on the platform it names. A test against a local test server verifies the browser side only. It is recorded as such, and never as a test of the real service.
- Tests carry `covers: <capability>/<requirement-slug>#<scenario-slug>` comments. Below, `requirement#scenario` is within the group's capability, and `#scenario` repeats the last requirement.
- Results and timings of every build, test and measure go in `docs/architecture/fork-gates.md`, under a heading for this change.

```mermaid
flowchart LR
  G0["0 Decisions + research"] --> G5["5 Security server"]
  G1["1 Scorecard baseline"] --> G8["8 Release gate"]
  G2["2 Feature parity"] --> G8
  G3["3 Vietnamese lookalikes"] --> G8
  G4["4 Safe Browsing client (test server)"] --> G5
  G4 --> G8
  G6["6 Breach check (test server)"] --> G8
  G5 --> G6
  G5 --> G8
  G7["7 Stored logins (DEFERRED on Windows/macOS)"] --> G8
```

## 0. Decisions and research

- [x] 0.1 `READY` Write `docs/architecture/security-providers.md`, the provider options of design D2, D4 and D8, with dated prices and sources:
  - Google Web Risk: its terms for serving list data to our clients through our server, and its price per call;
  - at least two other global phishing and malware feeds;
  - the Pwned Passwords range API terms, and the size and licence of its downloadable data;
  - how to get access to NCSC's and ChongLuaDao's data;
  - the Vietnamese data rules that apply to a server receiving IP addresses, summarised from the public texts for the owner's legal review, and marked as not legal advice.

  Replace each [A] of D2, D4 and D8 that the research answers with a finding or a correction. Verify that every price and claim cites a source and a date, and that `fork-decisions.md` item (e) links the page.
- [ ] 0.2 `OWNER` Record in `docs/architecture/fork-decisions.md`, each with options, the choice, the date and who decided; undecided items stay open:
  - the global feed and its budget (completes item (e));
  - the Vietnamese sources and their agreements;
  - the server hosting and the logging policy (D8);
  - the breach-check source (D4 option a or b);
  - the scorecard thresholds (D7).

  Verify that the file lists the items, that `fork/security-thresholds.json` matches the threshold decision, and that the tags of tasks 5.2, 5.3 and 6.5 match their state.

## 1. Scorecard baseline (on the Linux host)

- [x] 1.1 `READY` Write `fork/scripts/scorecard.py` and its tests (D7). It writes `scorecard.json` and a Markdown summary. Each measure has a value or "not measured" with a reason, a method, a data reference, a date and a duration. Measures against a test server are labelled as such. Also add `fork/security-thresholds.json` with the proposed values of D7, marked "proposed, not agreed". Verify, with unit tests on recorded results:
  - `security-scorecard/scorecard-for-every-release-candidate#scorecard-produced` and `#scorecard-kept`, including the comparison with a previous scorecard;
  - `unmeasured-is-never-passed#windows-machine-unavailable` and `#mock-provider`.
- [ ] 1.2 `READY` Build the first test sets (D7):
  - a Vietnamese dangerous set and a global dangerous set;
  - a clean set of at least 250 addresses, including Vietnamese banks, e-wallets, government portals and shops.

  Keep the address files outside the repository, next to the verification results. Keep a manifest in the repository with each set's sources, date, size and SHA-256. Verify with unit tests on fixture sets:
  - `independent-phishing-test-sets#set-built-from-the-feeds-only`;
  - `#dead-addresses`;
  - the manifest check, which fails when a file's hash does not match.

  Not met yet (fork-gates.md, 2026-12-10). `fork/scripts/testsets.py` and its tests on fixture sets are done, and they cover the three checks. The real sets need public feeds whose terms the owner has to accept first, so none has been downloaded.
- [ ] 1.3 `READY` Write the DevTools-protocol harness that opens each address in a fresh profile and records whether a warning appeared. It runs in a disposable container with no saved logins and no host mounts beyond its output folder (D7). Run it on today's VietBrowser build, the current stable Chrome and Brave, and on Cốc Cốc if it installs on Linux. Otherwise record Cốc Cốc as not measured on Linux. Verify `comparison-with-other-browsers#comparison-recorded`, and record the baseline, with each browser's version and the run's duration, in `fork-gates.md`.

  Not met yet (fork-gates.md, 2026-12-10). `fork/scripts/phishing_harness.py` passed its self-test with VietBrowser's build against the local test server: 266 addresses, every count as expected. Still to do, with the owner's approval: the disposable container, the downloads of Chrome, Brave and Cốc Cốc, and the runs against live addresses (needs 1.2's real sets).
- [x] 1.4 `BLOCKED: 1.1` Add the measures that can run now:
  - the patch gap, from the engine-security-currency data;
  - the age of the built-in certificate-transparency data, read from the build;
  - the connection-list result of the traffic test (EC 5.x).

  Produce the first full scorecard of today's build, with every other measure "not measured". Verify that the scorecard lists all nine measures of `scorecard-for-every-release-candidate#scorecard-produced`, and record it in `fork-gates.md`.

## 2. Security feature parity

- [x] 2.1 `READY` Write `fork/security-study-rules.json` and the update-check script (D6). The script compares the studies in `fieldtrial_testing_config.json`, and the feature defaults in security directories, with `fork/security-features.json`. Run it on Chromium 156 to produce the candidate list. Verify with fixture configurations:
  - `security-feature-parity/new-security-studies-classified-on-each-chromium-update#unclassified-study-after-an-update`;
  - `#default-changed-upstream`.
- [x] 2.2 `BLOCKED: 2.1` Review every candidate, and write `fork/security-features.json` with evidence for Chrome's state and VietBrowser's choice, following D6's policy. A feature with no public evidence of a full Chrome Stable launch, and with no owner sign-off, stays off with that reason. Answer D5's [A] about `DeviceBoundSessionCredentialsMac` here. Verify:
  - `reviewed-list-of-security-features#list-entries-complete`, by the list check;
  - `#feature-that-would-contact-google`: the Safe Browsing endpoints of design D2 (hash-prefix real-time lookups, download pings, password-reuse reports and the others) are listed off with that reason.

  Done 2026-12-10 (fork-gates.md): 201 features and 28 studies, 78 on and 123 off. 24 entries differ from Chromium's default: HttpsFirstBalancedModeAutoEnable on (Google's 2026-10-21 post: on for all users), and 23 off because they report to Google; task 2.3 applies them. The list check now also fails on an incomplete entry. Every entry names its reviewer as the Claude Code agent: no person has reviewed the list yet. The Windows network-service sandbox stays off until the owner decides (s10). D5's [A] is answered.
- [ ] 2.3 `BLOCKED: 2.2` Generate `OverrideFeatureDefaults`'s overrides from the list, add the `--vietbrowser-dump-security-features` switch, and add the comparison to `verify.py` (D6). Verify on a Linux build, recording build and test times:
  - `listed-features-hold-in-the-release-build#matching-build`;
  - `#feature-marked-on-but-off-in-the-build`, with a test build that adds one contradicting override.
- [x] 2.4 `BLOCKED: 2.2` Turn on HTTPS by default as the list decides. Verify with browser tests on Linux, using local servers and host-resolver rules for the public test name:
  - `https-by-default#site-available-over-https`;
  - `#site-only-on-http`, with the warning in Vietnamese and in English;
  - `#local-network-address`.

  Done on Linux, 2026-12-11 (fork-gates.md). `HttpsFirstBalancedModeAutoEnable` is on through the reviewed list. Its entry cites Google's statements that Chrome turned this on for all users in October 2026. Like every entry of the list, a person has not yet reviewed it. The tests set no feature, preference or switch, so they test the browser as it ships. Three fixes to the tests: the list check reads the feature switches, since Chromium counts the list's own overrides as command-line overrides; the "continue" click waits out the dialog's input protection; and the local-address test serves its page itself, without reaching the real network.
- [ ] 2.5 `DEFERRED: EC 7.1` On Windows 11 x64, verify `network-service-sandbox-on-windows#sandbox-state` on a release-candidate build.

## 3. Vietnamese lookalike list

- [ ] 3.1 `READY` Write `fork/lookalike/vn-domains.json` (D3). Each domain has a category, a source and a review date. Sources are the State Bank of Vietnam's licensed banks and payment intermediaries, government service portals, and the largest shops. Check D3's [A] on where combo-squatting brand names come from, and add VietBrowser's brands there if needed. Verify `phishing-protection/lookalikes-of-vietnamese-sites-warned-about#list-coverage`: every entry has its source and date, and the counts per category are recorded.
- [ ] 3.2 `BLOCKED: 3.1` Write the generation script and the patch it produces (D3). It puts banks and e-wallets in the top bucket, and regenerates `domains.skeletons` with `make_top_domain_skeletons` in the build container. Add a unit test that each listed domain is in the generated trie. Verify with browser tests on Linux, using host-resolver rules:
  - `lookalikes-of-vietnamese-sites-warned-about#imitation-of-a-banks-address`: `vietcornbank.com.vn` warns and names `vietcombank.com.vn`, with no network request;
  - `#genuine-site`.

  Add the lookalike measure to `scorecard.py` (generated lookalikes of every listed domain, and no warning on the genuine ones), and record it in `fork-gates.md`.

  Status 2026-12-11 (fork-gates.md): built and tested on Linux for the 60 banks and e-wallets, as the owner asked, ahead of 3.1's review. `fork/scripts/lookalike.py` writes patch 0026. Patch 0027 adds the plain-ASCII case, which Chromium does not check (design D3). Unit tests cover the trie, `vietcornbank.com.vn` and the genuine sites. The browser tests pass with a Safety Tips configuration loaded: `vietcornbank.com.vn` shows the full-page warning naming `vietcombank.com.vn`, and the genuine sites none. The measure is in the scorecard: 24 of 24 lookalikes warned, 0 of 60 genuine sites. **Not done:** Chromium shows lookalike warnings only once it has a Safety Tips configuration. It downloads the configuration through Google's component updater, which is registered in this build and waits on decision 0.4(d). This was read in the code, not checked in a run. Until the download, the browser shows no lookalike warning: for example in a fresh profile, or with no connection to Google. So the scenario "a fresh profile, with network requests other than to the test server blocked" fails in the built browser. The scorecard does not count the measure for release until this is settled. This waits on open decision (s11). Combo-squatting brands were not added; they need the same configuration (D3).

## 4. Safe Browsing client, against a local test server

- [x] 4.1 `READY` Add the phishing-provider build setting (D2). `IsPhishingProtectionAvailable()` is true only when it is set, and `kSafeBrowsingEnabled` then defaults to true. Set the defaults that keep every other Safe Browsing endpoint of D2 off. Verify:
  - unit tests of both availability states;
  - `phishing-protection/protection-on-by-default-when-a-provider-is-configured#fresh-profile` and `#turned-off` (no request at all), by browser tests;
  - the settings still show "unavailable" in a build without the setting.

  Done on Linux, 2026-12-10 (fork-gates.md). The setting's configuration is unit-tested in both states. `IsPhishingProtectionAvailable()` itself is checked in both states by browser tests.
- [x] 4.2 `BLOCKED: 4.1` Patch the v4 base URL to the configured server. Write the local test list server in `fork/tests/` (v4 `threatListUpdates:fetch` and `fullHashes:find`, with test lists). Check D2's [A] on the exact list set, and how the client behaves without a Google API key. Verify with browser tests on Linux:
  - `warning-before-a-known-dangerous-site#listed-scam-page`, `#download-from-a-listed-malware-address` and `#address-not-on-any-list`;
  - `checks-reveal-no-visited-address#browsing-pages-on-no-list` and `#page-whose-hash-prefix-matches`, from the test server's request log.

  Done on Linux against a mock, 2026-12-10 (fork-gates.md). The test list server is `services/security-server` in test mode (the start of 5.1's server, which also answers 6.1's ranges), not a separate server in `fork/tests/`. The scenarios run in the built browser through `fork/scripts/security_test.py`. The browser tests use an in-process test server.
- [ ] 4.3 `BLOCKED: 4.2` Verify with browser tests against the test server, using a shortened update wait from the server, and a profile whose last update time is set back:
  - `lists-kept-current#regular-update`;
  - `#server-unreachable-for-a-day`.

  Status 2026-12-11 (fork-gates.md), on Linux against a mock:
  - **Built:** patch 0028 and `//vietbrowser/browser/safe_browsing`. The browser records each completed list update in Local State. The security settings say "Phishing protection is out of date" with that time, once it is more than 24 hours old and protection is on. The strings are in Vietnamese and English; a native speaker has not reviewed the Vietnamese.
  - **`#regular-update`:** verified.
    - With the server's wait shortened to 60 s, consecutive updates came 60.0 s apart, and an address listed in between was warned about after the next update.
    - The browser's record matches the server's log.
    - The security server's default wait is 30 minutes, which `test_vbsecurity.py` keeps at 60 minutes at most. Chromium does not cap the server's wait; it only raises it to at least 60 s.
  - **`#server-unreachable-for-a-day`:** verified, except one finding.
    - With the browser's record set back by 25 hours and the server answering 503, the settings say protection is out of date and give the time.
    - A failed update records nothing.
    - The lists on the device are still consulted: a listed page makes its full-hash request.
    - **Finding:** the listed page then opens with no warning, because Chromium needs the server's full-hash answer to warn. This is left open as decision (s12), so the task stays open.
- [x] 4.4 `BLOCKED: 4.2` Patch the warning pages' "Learn more" and "report a mistake" links (D2). Write the help page they point to, in Vietnamese and English, in `docs/help/`: what is protected, what is sent, and to whom. Check D2's [A] that Chromium's Vietnamese strings cover every Safe Browsing page. Verify:
  - `warning-pages-link-to-vietbrowser-and-the-data-provider#reporting-a-wrong-warning` and `#links-on-the-warning-page`, by browser tests;
  - no Google address in any warning page's links.

  Done on Linux against a mock, 2026-12-10 (fork-gates.md). The links open pages on the security server (patch 0020), which serves the help page and a report page that names the list's source. Where reports go is open: fork-decisions (s9). The scenarios run in the built browser through `fork/scripts/security_test.py`. A native Vietnamese speaker has not yet reviewed the Vietnamese help and report texts.
- [ ] 4.5 `BLOCKED: 4.2` Run the traffic test (EC 5.x) with protection on against the test server, and add the security server's host to `fork/connection-list.json` as `pending` until 0.2. Verify:
  - `checks-reveal-no-visited-address#connection-list`;
  - no request to a Google host during a browsing session with a listed page, a download and a password submission.

  Record the run in `fork-gates.md`.

  Run on Linux against a mock, 2026-12-10 (fork-gates.md): the security server's host is listed as `pending`, and protection adds no Google host. The check is not met yet: the same session still contacts the five Google hosts that wait on decisions 0.4(d) and 0.4(i) (component updates, dictionaries, network time), as it does with protection off.

## 5. Security server

- [x] 5.1 `BLOCKED: 4.2` Write `services/security-server/` (D8), grown from the test list server. It answers the v4 endpoints, merges feeds through adapters, applies the allowlist, checks every built list against the clean set before serving it, and logs no IP addresses. Use test feeds. Verify with its tests:
  - `phishing-protection/vietnamese-scam-sites-covered#site-only-on-a-vietnamese-source`, within the 2-hour bound on a shortened schedule;
  - a clean-set address in a feed is held back and raises an alert;
  - a request's IP address appears in no log.

  Done on Linux with test feeds, 2026-12-10 (fork-gates.md). The real feeds' adapters are task 5.2's.
- [ ] 5.2 `BLOCKED: 0.2, 5.1` Write the feed adapters for the chosen global feed and Vietnamese sources. Verify them with tests on recorded responses, and with one live update run whose timing is recorded.
- [ ] 5.3 `BLOCKED: 0.2, 5.2` Deploy on the chosen hosting, with the monitoring of D8. Change the host's connection-list entry to its decided status, and point an internal build at it. Verify:
  - the traffic test passes against the real server;
  - a planted stale feed raises the freshness alert;
  - the scorecard's phishing measures run against the real server.

## 6. Password breach check, against a local test server

- [x] 6.1 `READY` Add a breach-check provider setting, and a local range test server with synthetic breach data and padded answers. Merge it into 4.2's test server once both exist. Write the VietBrowser leak check behind `TryCreateLeakCheck` (D4), replacing patch 0012's no-key branch. Verify with unit tests and browser tests on Linux:
  - `password-breach-check/warning-for-a-breached-password#submitted-password-found-in-the-breach-data` and `#password-not-in-the-breach-data`;
  - `only-a-hash-prefix-leaves-the-device#traffic-during-a-check`;
  - `on-by-default-when-a-provider-is-configured#fresh-profile` and `#turned-off`.
- [x] 6.2 `BLOCKED: 6.1` Connect the same check to the saved-password check in settings. Check D4's [A] on the hook point in `BulkLeakCheckService`. Verify `check-of-all-saved-passwords#saved-passwords-checked` by a browser test with 5 saved passwords, 2 of them breached.
- [x] 6.3 `BLOCKED: 6.1` Verify `service-unreachable#offline-submission` (at most two attempts, no delay to the page) and `#offline-check-from-the-settings` by browser tests with the test server stopped.
- [ ] 6.4 `BLOCKED: 6.2` Review every Chromium leak-check and checkup string in Vietnamese and English, and override those that imply the account was breached (D4). Add a section on the breach check to the help page of 4.4. Verify `wording-about-the-password-not-the-account#warning-text` by a recorded review of each string. A native Vietnamese speaker reviews the Vietnamese texts, and the review is recorded with their name and date.
- [ ] 6.5 `BLOCKED: 0.2, 5.3, 6.3` Serve the range endpoint from the real source chosen in 0.2 (D4 option a or b), and list its host on the connection list. Verify `only-a-hash-prefix-leaves-the-device#connection-list` with the traffic test against the real server, and record the breach-check measure in the scorecard.

## 7. Stored-login protection

- [ ] 7.1 `READY` Patch the Keychain service and account names, and the Linux key name, to VietBrowser's (D5). Verify by a unit test that a non-Google-branded build uses "VietBrowser Safe Storage" and "VietBrowser", and by a Linux build whose timing is recorded. The macOS scenarios run in 7.5.
- [x] 7.2 `READY` Write the profile-scan tool (`no-unencrypted-saved-passwords-on-release-platforms#profile-files-inspected`) and the Windows infostealer-simulation program (D5). Test both on fixture profiles on Linux. The simulation's real runs are 7.4's.

  Done on Linux with fixture profiles, 2026-12-10 (fork-gates.md). The simulation's Windows data-protection call has never run; it runs in 7.4. It reports only whether each key unwraps, and decrypts no stored value (D5).
- [x] 7.3 `READY` Write the local device-bound-session test site (registration, refresh, ending the session on a failed proof), with a scripted client test on Linux. The browser runs are 7.6's.

  Done on Linux with a scripted client, 2026-12-10 (fork-gates.md). The site needs HTTPS: Chromium ignores the session headers without valid TLS, even on `localhost` (D5).
- [ ] 7.4 `DEFERRED: EC 7.1, add-installer-and-updates` Brand the elevation service in VietBrowser's install modes (D5), and build it into the system-wide installer. On Windows 11 x64, verify:
  - `stored-login-protection/app-bound-encryption-on-windows#same-user-program-tries-the-users-data-protection`, with 7.2's program;
  - `#vietbrowser-reads-its-own-data`;
  - `#elevation-service-under-vietbrowsers-name`;
  - `weaker-protection-is-reported#elevation-service-missing` and `#per-user-installer`;
  - `profile-files-inspected` on Windows.
- [ ] 7.5 `DEFERRED: EC 7.2` On macOS with Apple Silicon, verify:
  - `keychain-item-under-vietbrowsers-name-on-macos#keychain-item-name`;
  - `#another-application-asks-for-the-key`;
  - `profile-files-inspected` on macOS.
- [ ] 7.6 `DEFERRED: EC 7.1, EC 7.2` With 7.3's test site, verify `stolen-sign-in-cookies-stop-working-on-another-device#session-registered-with-a-test-site`, `#copied-cookie-used-elsewhere` and `#no-security-hardware` on Windows and on macOS.

## 8. Scorecard release gate (integration)

- [ ] 8.1 `BLOCKED: 1.4, 2.3, 3.2, 4.5, 6.3` Feed every measure into `scorecard.py`, and add the public-release check to `verify.py`'s release mode. Verify with fixture scorecards:
  - `security-scorecard/public-release-blocked-below-thresholds#conditions-checked`, one fixture per condition;
  - `#detection-below-threshold`;
  - `#all-thresholds-met`.

  Then run the check on today's build. It is expected to fail. Record the failing conditions in `fork-gates.md`.
- [ ] 8.2 `BLOCKED: 5.3, 6.5` Run the time-to-block monitor for 7 days against the real server (D7). Verify `time-to-block#time-to-block-recorded`: each address with its report and warning times, plus the median and the slowest. Record it in `fork-gates.md`.
- [ ] 8.3 `BLOCKED: 8.1, 8.2, 7.4, 7.5, 7.6` Produce the first scorecard of a release candidate on every release platform, and run the public-release check. Record the scorecard and the result in `fork-gates.md`. A pass is claimed only when every measure was taken against the real services on the platforms it names.

## Workflow follow-up

- Archive this change only after the owner's review, once 8.3 has passed. Archiving is not part of these tasks.
- When `establish-chromium-fork` is archived, check whether its `background-connections` requirements need a MODIFIED delta for the security server's connections.

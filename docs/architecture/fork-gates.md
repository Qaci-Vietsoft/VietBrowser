# Fork gates

Gate record for the change [`establish-chromium-fork`](../../openspec/changes/establish-chromium-fork/design.md) (design D8). Each gate has a pass criterion and a fallback, and a status: `PENDING`, `PASSED`, `FAILED` or `DEFERRED`. A gate is `PASSED` only with recorded evidence from a run on the platform it names. A dry run is reported as a dry run. A deferred gate is never reported as passed.

## Status

| Gate | Pass criterion | Status | Evidence |
|---|---|---|---|
| F1 Linux build | Vanilla Chromium at the pinned version builds in the container and opens a test page; build time, peak RAM and disk recorded | PASSED (2026-12-09) | [Record below](#2026-12-09-gate-f1-vanilla-chromium-build-task-13): Chromium 156.0.8078.149, 1 h 53 min, peak 23.3 GB, 37.1 GB on disk |
| F2 Overlay | Branded build from `fork/` builds and passes the smoke test; patch footprint reported | PASSED (2026-12-09) | [Record below](#2026-12-09-gate-f2-overlay-build-and-smoke-test-task-26): Linux branded build, smoke test 11 of 11 checks; footprint 5 patches, 10 patched files, +33 −16 lines, plus 373 string files rebranded in place |
| F3 Rebase dry run | Rebase to the next tracked major: all checks green; hours and conflicts recorded | PENDING | |
| F4 Security update dry run | A patch-level update of the tracked branch reaches a verified build within 3 working days | PENDING | |
| F5 Background connections | Traffic test passes on Linux: first run plus 10 minutes idle | PENDING | |
| F6 Windows build | `win-x64` and `win-arm64` build and pass the smoke test on Windows | DEFERRED: no Windows toolchain or machine (decision 0.4(a)) | |
| F7 macOS build | `mac-arm64` and `mac-x64` build and pass the smoke test | DEFERRED: no Mac (decision 0.4(a)) | |
| F8 Signing | Signed Windows installer; signed and notarized macOS app | DEFERRED: no signing identities (decision 0.4(b)) | |
| F9 Vietnamese input | Telex in the address bar with matching history, no corruption (Linux IBus now; Windows and macOS later) | PENDING | |

## Records

Gate runs are recorded below, newest first, with the date, the Chromium version, the host and the measured numbers.

### 2026-12-09: password breach warnings turned off without a key, for F5 (task 3.7)

The open finding from task 3.2 (below) was confirmed at runtime and fixed. With no API key configured, submitting a password no longer sends anything to Google's leak-check service, and the Security page shows the feature as unavailable. With a key, Chromium's behavior is unchanged. This is part of gate F5, which stays PENDING until the traffic test (task 3.5).

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, container image `vietbrowser-chromium-build:369c3e23dff5`.
- **Planning updates (approved by the owner on 2026-12-09):**
  - task 3.7 added;
  - task 3.5 now also verifies `#password-submission`;
  - spec `background-connections`:
    - a new scenario, `unavailable-services-shown-as-unavailable#password-breach-warnings-without-a-provider`;
    - a new scenario, `listed-background-connections#password-submission`;
    - password breach warnings named in the requirement "Unavailable services shown as unavailable", and Google's leak check named in "No Google private APIs";
  - design D4 lists password breach warnings among the services turned off.

  `openspec validate` passes.
- **Runtime check** (scratch script, the same steps each run):
  - The steps:
    - a login form served on 127.0.0.1;
    - synthetic credentials (`synthetic.user@example.test`) typed and submitted through ChromeDriver;
    - the browser's net log searched for `passwordsleakcheck-pa.googleapis.com`.
  - `--host-resolver-rules` made every host except 127.0.0.1 unresolvable, so no request left the machine. The net log still records each request the browser starts.

  | Build | Leak-check request | Time |
  |---|---|---|
  | before the change (task 3.2 build) | `POST https://passwordsleakcheck-pa.googleapis.com/v1/leaks:lookupSingle`, started 0.2 s after the login page's first request | 8.3 s |
  | after the change | none | 8.3 s |
  | after the change, with `GOOGLE_API_KEY` set to a test key (positive control) | the same `POST` again | 8.3 s |

  In all three runs the page after submitting was the test server's "Welcome" page, so the login went through each time.
- **The change:**
  - **Patch 0012** (`services-no-password-leak-check-without-key`, 3 files, +33 −2):
    - `LeakDetectionCheckFactoryImpl::TryCreateLeakCheck` returns no check for a signed-out user when no API key is configured. Its caller already handles that case, so no request is made, whatever the setting or a policy says.
    - Signed-in users, and builds with a key, keep Chromium's behavior.
    - The check is in the service, not only in settings.
  - **Patch 0011**, now 16 files, +136 −2: on the Security page, the switch "Warn you if a password was compromised in a data breach" gives way to an "unavailable" row.
  - `vietbrowser::IsPasswordLeakDetectionAvailable()` is true when an API key is configured. Unlike the other three availability functions, it ignores the test override, so settings always agree with the service.
  - **Strings:** 2 new messages, in English and Vietnamese. The Security page was screenshotted in both languages: the row lines up with the other rows, and no switch is shown.
- **Tests:**

  | Suite | Result | Time |
  |---|---|---|
  | `vietbrowser_browser_tests` (host, headless Ozone) | 30 of 30 passed (4 new), no retries | 11.6 s |
  | the two password-submission tests, repeated 5 times | 10 of 10 passed | 12.6 s |
  | `components_unittests`: leak-detection suites and the task 3.1 set | 134 of 134 passed | 1.6 s |
  | `components_unittests`: `PasswordManager*`, `PasswordFormManager*`, `*Leak*` | 622 of 622 passed | 3.3 s |
  | `verify.py all` | strings PASS (0 of 28,796), keys PASS (13,837 compile files, 244 shipped files, 827,515 pack resources) | 3.3 s |
  | `smoke_test.py` | 11 of 11 checks | 1.8 s |
  | `identity_check.py` | 6 of 6 checks | 11.1 s |
  | overlay unit tests | 30 of 30 passed, none skipped | 1.8 s |
  | `apply.py --check` | all 12 patches apply | 14.6 s |

  - **Browser tests:**
    - **No key:**
      - `PasswordLeakCheckTest.SecurityPage`: the row with both strings is shown, and no switch.
      - `PasswordLeakCheckTest.SubmittedPasswordIsNotChecked`: synthetic credentials are submitted on Chromium's test login page, and no leak-check request follows within 5 s of the save offer.
    - **With a test API key (positive controls):**
      - `PasswordLeakCheckWithApiKeyTest.SecurityPage`: the switch is back.
      - `PasswordLeakCheckWithApiKeyTest.SubmittedPasswordIsChecked`: exactly one request is seen. In a measured run, it came 1 ms after the save offer.
    - **How the tests work:**
      - A URL-loader interceptor counts every request to the leak-check host and fails it.
      - Before submitting, the tests check that `CanStartLeakCheck` allows the check (the setting is on and no policy blocks the site), so only the service decides.
      - The test key is installed with `SetScopedApiKeyCacheForTesting`, as Chromium's own tests do.
  - **Chromium's unit tests:**
    - `LeakDetectionCheckFactoryImplTest.SignedOut` expected a check with no key, so patch 0012 gives it a test API key.
    - The new test `SignedOutWithoutApiKey` expects no check.
    - The two tests use the same factory and differ only in the key, so each is the other's control.
- **Builds for this task (all detached):**

  | Build | Result | Time | Peak memory |
  |---|---|---|---|
  | `chrome`, `chromedriver`, `vietbrowser_browser_tests`, `components_unittests` | failed: the test-key include declared the key struct inside a namespace | 0.2 min | 4.9 GB |
  | the same | failed: an incomplete logger type in the browser test | 0.5 min | 8.4 GB |
  | the same | built, 6 steps | 0.4 min | 7.6 GB |
  | `vietbrowser_browser_tests` (a comment updated with the measured timing) | built, 2 steps | 0.3 min | 5.4 GB |

- **Footprint:**
  - 12 patches change 46 Chromium files, +289 −47 lines;
  - 238 generated files;
  - 373 string files rebranded in place;
  - `chromium_files_touched`: 419.
- **Other Google requests seen in the runtime check (not changed here):** the same in every run, with or without the fix.
  - `content-autofill.googleapis.com` (Autofill's form query, sent when the login page loads);
  - `accounts.google.com/ListAccounts`;
  - `update.googleapis.com` (component updates);
  - `clients2.google.com/time` (network time);
  - `www.google.com/async/folae`.

  These are for the traffic test, task 3.5. The Autofill query is the kind of request `#password-submission` is meant to catch.
- **Not covered:**
  - The security page v2 (behind `kBundledSecuritySettings`, off by default) still has Chromium's switch. This is the same as for task 3.2.
  - Chromium's `browser_tests` (password manager and settings WebUI tests) is not built.

### 2026-12-09: "unavailable" states in settings, for F5 (task 3.2)

Settings now say that phishing protection, translation and sync are unavailable in this version, each with a short reason, where Chromium would show a control for them. This is part of gate F5, which stays PENDING until the traffic test (task 3.5).

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, container image `vietbrowser-chromium-build:369c3e23dff5`.
- **What changed in settings:**

  | Where | Before (task 3.1 build) | Now | Browser test, and its control |
  |---|---|---|---|
  | Privacy and security › Security | Safe Browsing choices (Enhanced, Standard, No protection) | "Phishing and malware protection is unavailable in this version", with the reason; the choices are hidden | `UnavailableServicesTest.SecurityPage`; `ServicesAvailableTest.SecurityPage` |
  | Privacy and security › Safety check | "Safe Browsing is off" card, a menu reminder to turn it on, and a Safe Browsing tip | an information card "Phishing protection is unavailable"; no reminder; the tip is removed and the Incognito tip stays | `UnavailableServicesTest.SafetyCheckPage`; `ServicesAvailableTest.SafetyCheckPage` |
  | Languages | "Use Google Translate" switch, and "This language is used when translating pages" under a language | "Translation is unavailable in this version", with the reason; no switch and no target-language label | `UnavailableServicesTest.LanguagesPage`; `ServicesAvailableTest.LanguagesPage` |
  | You and Google | no sync row | "Sync is unavailable in this version: your bookmarks, passwords and settings stay on this device only" | `UnavailableServicesTest.PeoplePage`; `ServicesAvailableTest.PeoplePage` |

  - Each control test makes the services available for the test (`ScopedGoogleServicesAvailableForTesting`) and checks that Chromium's own controls come back. So each check can fail, and a build that later configures a provider gets Chromium's controls without another patch.
  - The Privacy Guide needs no change: Chromium shows its Safe Browsing step only when protection is Enhanced or Standard, and VietBrowser's default (task 3.1) is off.
  - Translation in the page itself (no offer to translate a page in another language) was covered in task 3.1 by `GoogleServicesTest.TranslationIsNotOffered`.
- **How the browser decides:**
  - `fork/src/vietbrowser/browser/services/` adds `IsPhishingProtectionAvailable()` and `IsTranslationAvailable()`, which are true when a Google API key is configured, and `IsSyncAvailable()`, which is true when an OAuth client is configured. It also adds the test override.
  - `fork/src/vietbrowser/browser/settings/` (new) adds three booleans and six strings to the settings page's data.
- **Patch 0011** (`services-unavailable-states-in-settings`): 16 files, +113 −2. It changes:
  - the settings page's data source;
  - the Safety Hub card and menu reminder (C++);
  - the Security, Languages, You and Google and Safety check pages (TypeScript and templates);
  - four Safety Hub unit-test fixtures and two test targets.
- **Strings:** 8 new messages in `vietbrowser_ui_strings.grd`, each with a Vietnamese translation in `vietbrowser_ui_strings_vi.xtb`. All four pages were screenshotted in English and Vietnamese, and every new string appears in the right language.
- **Chromium's tests updated:** the four Safety Hub unit-test fixtures (`SafeBrowsingResultTest`, `SafetyHubMenuNotificationServiceTest`, `SafetyHubHatsServiceTest`, `SafetyHubHandlerTest`) test Chromium's Safe Browsing card and reminder. Without a provider, 20 of their 49 tests failed, as expected. Each fixture now holds `ScopedGoogleServicesAvailableForTesting`, and all 49 pass.
- **Problems found and fixed:**
  - **A check that could not fail.** On its first run, the control `ServicesAvailableTest.SafetyCheckPage` failed. The tests read the tips' text from the tip module's host element, and that text is always empty. So the matching check in `UnavailableServicesTest` ("no Safe Browsing tip") passed without testing anything. The tests now read the module's items, and the unavailable test also checks that the Incognito tip is present. Two other visibility checks that could not fail were removed.
  - **Double indent on the Security page.** The new row was 20 px further in than the other rows, because the Safe Browsing section and the row both added padding. Patch 0011 now sets the row's padding for both the current layout and the 2026 settings refresh.
  - **Build failures:**
    - the Lit lint requires reactive property declarations for template fields;
    - a test string ID needed `chrome/grit/branded_strings.h`.
- **Other checks on the final build:**

  | Step | Result | Time |
  |---|---|---|
  | `vietbrowser_browser_tests` (host, headless Ozone) | 26 of 26 passed (8 new) | 11.3 s |
  | `unit_tests` (Safety Hub suites plus the task 3.1 set, under Xvfb in the container) | 175 of 175 passed | 11.2 s |
  | `verify.py all` | strings PASS (0 of 28,792), keys PASS (13,837 compile files, 244 shipped files, 827,401 pack resources) | 3.3 s |
  | `smoke_test.py` | 11 of 11 checks | 1.8 s |
  | `identity_check.py` | 6 of 6 checks | 11.2 s |
  | overlay unit tests | 30 of 30 passed, none skipped | 1.5 s |
  | `apply.py --check` | all patches apply | 14.7 s |
  | screenshots, 4 pages × 2 languages | checked by eye | about 12 s per language |

- **Builds for this task (all detached):**

  | Build | Result | Time | Peak memory |
  |---|---|---|---|
  | `chrome`, `vietbrowser_browser_tests`, `unit_tests`, `chromedriver` | failed: Lit lint, missing reactive property declarations | 0.3 min | 5.8 GB |
  | the same, after the fix | built, 25 steps | 0.8 min | 8.8 GB |
  | `vietbrowser_browser_tests` | failed: undeclared string ID in the test | 0.2 min | 3.8 GB |
  | the same, after the fix | built | 0.3 min | 5.3 GB |
  | `unit_tests` (Safety Hub fixtures) | built | 0.4 min | 6.0 GB |
  | `chrome`, `vietbrowser_browser_tests` (indent fix) | built, 16 steps | 0.3 min | 5.3 GB |

  The output folder is 12.8 GB.
- **Footprint:**
  - 11 patches change 43 Chromium files, +233 −45 lines;
  - 238 generated files;
  - 373 string files rebranded in place;
  - `chromium_files_touched`: 416.
- **Test setup notes:**
  - `vietbrowser_browser_tests` cannot run in the build container, because Chrome has no usable sandbox there ("No usable sandbox!"; 20 timeouts in a trial run). It runs on the host, as in task 3.1, and was not run with the sandbox off.
  - The screenshot tool sets the UI language through `LANGUAGE`, because on Linux `--lang` does not change it.
- **Open finding: password leak detection (not changed; needs a decision).**
  - On the Security page, "Warn you if a password was compromised in a data breach" is shown as on.
  - For a signed-out user, Chromium's leak check authenticates with the Google API key. With no key configured, that key is the placeholder `dummytoken` (`google_apis/default_api_keys.h`).
  - From the code (not yet confirmed at runtime): when a password is submitted, the browser still sends the check to `https://passwordsleakcheck-pa.googleapis.com/v1/leaks:lookupSingle`, with that key and a payload derived from the credential's hash. Google can be expected to reject the key, so the feature cannot work.
  - Two consequences:
    - the setting appears to be on, which the requirement `background-connections/unavailable-services-shown-as-unavailable` does not allow;
    - submitting a password contacts Google. The task 3.5 traffic test (first run plus idle) would not catch this, because it submits no password.
  - Task 3.2 names only phishing protection, translation and sync, so this is left for a decision rather than added silently.
  - **Resolved:** the owner approved a separate task, 3.7. The request was confirmed at runtime and removed; see the task 3.7 record above.
- **Not covered, and known effects:**
  - **Chromium's `browser_tests` is not built.** Its settings WebUI tests for the Security, Languages, You and Google and Safety check pages run without a key. They will see the "unavailable" rows, and tests that expect the Safe Browsing choices or the translate switch may fail.
  - On a Vietnamese UI, Chromium's default website languages are Vietnamese, French and English (Chromium's own default list for `vi`). This is outside task 3.2. It is noted for localization (group 4).

### 2026-12-09: Google services turned off, for F5 (task 3.1)

Builds have no Google keys, and the Google services listed in design D4 are off or hidden. This is part of gate F5, which stays PENDING until the traffic test (task 3.5).

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, container image `vietbrowser-chromium-build:369c3e23dff5`.
- **No keys in any build:**
  - `google_api_key`, `google_default_client_id` and `google_default_client_secret` are empty. They moved from `fork/config/linux-dev.gn` to `fork/src/vietbrowser/build/args.gni`, which every build config imports, so the release configs still to come inherit them. `gn args` reports them "From //vietbrowser/build/args.gni:20". The move caused no rebuild (ninja: no work to do).
  - `verify.py keys` (new, task 2.4 tooling) checks two things: no key defines in the compile files, and no Google API key, OAuth client ID or client secret in the shipped files, including every pack resource.
  - **Result:** PASS. 13,836 compile files and 244 shipped files (826,945 pack resources) were checked, in 3.3 s.
  - Two keys were compiled in even with the build arguments empty. Both were removed by patch:
    - patch 0006: the default OAuth client ID of a remote-actor feature;
    - patch 0007: the Chrome UX Report API key in DevTools.
- **What is off, and how:**

  | Service | Without keys, Chromium already… | VietBrowser adds | Browser test |
  |---|---|---|---|
  | Browser sign-in | has no OAuth client, so it cannot sign in | `signin.allowed_on_next_startup` defaults to false | `GoogleServicesTest.BrowserSignInIsOff` |
  | Sync | cannot start without sign-in | nothing | `GoogleServicesTest.SyncIsOff` |
  | Translation | cannot reach the translate service | `translate.enabled` defaults to false | `GoogleServicesTest.TranslationIsNotOffered` (French page served locally; no manual translate) |
  | Safe Browsing lookups and reporting | has no key for real-time lookups or list downloads | `safebrowsing.enabled` defaults to false; extended reporting is already off | `GoogleServicesTest.SafeBrowsingIsOff` |
  | Spelling service | keeps the enhanced spell check pref off | patch 0010: the "Use enhanced spell check" menu item appears only when an API key is configured | `GoogleServicesTest.EnhancedSpellCheckIsNotOffered` |
  | Usage statistics and crash upload | keeps both consents off | nothing | `GoogleServicesTest.UsageStatisticsAndCrashReportsAreOff` |
  | Google new-tab content | still fetches the Google bar and doodle while Google is the search engine | `kNtpOneGoogleBar` turned off; patch 0010 adds `kVietBrowserNtpDoodle` (off), which guards the doodle fetch | `NewTabPageGoogleContentTest.FetchesNothingFromGoogle`; control `NewTabPageDoodleOnTest.DoodleDownloadIsSeen` |
  | Missing-keys warning bar | shows "Google API keys are missing" at startup | patch 0009 removes it (the "unavailable" states come in task 3.2) | `MissingKeysInfoBarTest.NotShownAtStartup`, with a control that shows the bar on request |

- **Where the defaults live:** `fork/src/vietbrowser/browser/services/` (new). It provides:
  - `OverrideProfilePrefDefaults`, called by patch 0008 after every service has registered its profile preferences;
  - `OverrideFeatureDefaults`, called by patch 0008 at the end of Chromium's feature overrides.

  Both change defaults only, so a policy or a user's choice still applies.
- **Field-trial testing config off:** `args.gni` also sets `disable_fieldtrial_testing_config = true`. Development builds of Chromium otherwise turn on about 1,200 experiments that released browsers never get, and those experiments would take precedence over VietBrowser's feature defaults.
- **Sign-in finding:** Chromium's browser-test suite pretends an OAuth client exists (`SetIgnoreMissingOAuthClientForTesting`), so in tests sign-in looked allowed. Without a client the real browser cannot sign in at all. The pref default now makes sign-in off in both cases, and the test checks the pref, `kSigninAllowed` and `CanOfferSignInForPromos`.
- **Footprint:**
  - 10 patches change 27 Chromium files, +120 −43 lines. Tests are included: patch 0002 and patch 0007 now carry the test updates their changes require.
  - 238 generated files.
  - 373 string files rebranded in place.
  - `chromium_files_touched`: 400.
- **Chromium's own tests for the patched files** (unit tests run like Chromium's Linux bots: under Xvfb with a private D-Bus session and `XDG_CURRENT_DESKTOP` removed, in the build container with no network):

  | Suite | Result |
  |---|---|
  | `unit_tests`: `RemoteActorCredentialPermissionClientTest`, `NewTabPageHandlerTest`, `ShellIntegrationLinux*`, `ShellIntegrationTest`, `ChromePaths`, `RenderViewContextMenu*` | 126 of 126 passed |
  | `components_unittests`: `UserAgentUtilsTest`, `*ClientHint*` (patch 0005) | 23 of 23 passed |
  | DevTools unit tests: `CrUXManager.test.ts` (patch 0007), run in VietBrowser's headless Chrome on the host | 24 of 24 passed |

  - **Failures found and fixed:**
    - `ChromePaths.DefaultUserDataDir`, `ShellIntegrationTest.GetDesktopFileContents` and `ShellIntegrationTest.GetDirectoryFileContents` expected Chromium's folder and icon names. Patch 0002 now updates these tests to expect `vietbrowser-dev`.
    - The DevTools request tests now set a test endpoint. A new test checks that no request is made without one. **Control:** with an endpoint put back into `CrUXManager.ts`, exactly that test fails (1 failed, 23 passed).
  - **Crashes from the test setup, not from the patches:** the first run used `--ozone-platform=headless`, and 7 context-menu tests crashed in teardown. The cause:
    - with headless Ozone, Chromium's extension-shortcut listener (`GlobalAcceleratorListenerLinux`) opens a shared D-Bus connection while the test profile is destroyed;
    - this happens after the test harness has shut D-Bus down;
    - the next test in the same process then crashes.

    The evidence:
    - each crashing test passes alone (3 of 3 runs);
    - gdb shows where the connection is opened;
    - under X11, Ozone provides its own listener, and all tests pass.

    None of the patches touch this code.
  - **Not affected:** `TestingProfile` does not use the function patch 0008 hooks, so Chromium's unit tests do not see VietBrowser's pref defaults. Real profiles do.
- **Other checks on the final build:**

  | Step | Result | Time |
  |---|---|---|
  | `vietbrowser_browser_tests` | 18 of 18 passed (10 new) | 4.9 s |
  | `verify.py all` | strings PASS (0 of 28,776), keys PASS | 3.3 s |
  | `smoke_test.py` | 11 of 11 checks | 1.6 s |
  | `identity_check.py` | 6 of 6 checks | 11.1 s |
  | overlay unit tests | 30 of 30 passed, none skipped | 1.8 s |
  | `unit_tests` (patched components, under Xvfb) | 126 of 126 passed | 9.6 s |
  | `components_unittests` | 23 of 23 passed | 0.9 s |
  | DevTools `CrUXManager.test.ts` | 24 of 24 passed | 6.4 s |

- **Builds for this task (all detached):**

  | Build | Result | Time | Peak memory |
  |---|---|---|---|
  | `chrome`, `chromedriver`, `vietbrowser_browser_tests`, `unit_tests`, `components_unittests` | failed: two compile errors in the new browser test | 4.4 min | 23.8 GB |
  | the same, after the fix | built | 15.1 min | 19.7 GB |
  | sign-in default fix | built | 0.5 min | |
  | `unit_tests` (patch 0002 tests) | built | 0.5 min | 6.1 GB |
  | DevTools `test:unittests`, then `test:run` | built | 0.3 + 0.1 min | 5.1 GB |
  | DevTools control build and restore (with `chrome`) | built | 0.5 + 0.6 min | 6.9 GB |
  | `vietbrowser_browser_tests`, `chromedriver` | built | 0.1 min | 3.2 GB |
  | `chrome` after the key arguments moved | no work to do | 0.1 min | 3.1 GB |

  The output folder is 12.8 GB.
- **Test setup notes:**
  - DevTools' test runner finds the Chromium checkout's output folder. Its ES modules still need `node_modules` beside the generated files, so the run used a symlink inside `out/linux-dev/gen/third_party/devtools-frontend/src/`; nothing in the source tree changed.
  - The runner ran on the host with the checkout's Node and a `python3` stand-in for `vpython3`. Chrome has no usable sandbox inside the container, and the tests were not run with the sandbox off.
- **Not covered, and known effects:**
  - **Chromium's `browser_tests` is not built.** Two consequences:
    - the update to `spelling_menu_observer_browsertest.cc` in patch 0010 (it now sets a test API key) is unverified;
    - browser tests that assume Safe Browsing is on by default may fail.
  - **DevTools:** field data in the Performance panel is unavailable. DevTools' end-to-end field-data tests, which map the CrUX host to a local server, will fail by design. DevTools' page policy still allows connections to the CrUX host, but no request is made.
  - **Later tasks:**
    - "unavailable" states in settings: task 3.2;
    - signing in on a Google website: task 3.3;
    - component and other background downloads, which both browsers still make at startup: task 3.5, gate F5.

### 2026-12-09: gate F2, overlay build and smoke test (task 2.6)

Gate F2 PASSED on Linux: the branded build from `fork/` builds and passes the smoke test. Windows and macOS have their own gates (F6, F7, DEFERRED).

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149. Built in the container image `vietbrowser-chromium-build:369c3e23dff5`; the browser runs on the host with Chromium's headless Ozone platform and the sandbox on.
- **Overlay:** `apply.py --check` on the checkout finds nothing to change: all 5 patches applied, 0 files to write.
- **Footprint:**
  - 5 patches change 10 Chromium files, +33 −16 lines:
    - 0001 build hook;
    - 0002 user-data folder and desktop names;
    - 0003 resource registration;
    - 0004 about-page version;
    - 0005 client hints brand.
  - 238 generated files beside Chromium's (logos, BRANDING, product-string catalogs).
  - 373 Chromium string files rebranded in place by `apply.py` (49 `.grd`/`.grdp`, 324 `.xtb`).
  - `chromium_files_touched`: 383.
  - No Chromium file is replaced by hand.
- **Smoke test:** `fork/scripts/smoke_test.py --target linux-dev` (new) covers `platform-support/release-platforms#smoke-test-on-each-release-platform` in its Linux form. It drives the browser through ChromeDriver with the W3C WebDriver protocol, using only the Python standard library.
  - **start:** a new temporary profile and home folder;
  - **https:** a page from a local HTTPS server over TLS 1.3. The certificate was made for the run and accepted by its public key only. The test also checks the title, `location.protocol` and the brands `Not:A-Brand, Chromium, VietBrowser`;
  - **tab:** a second tab loads its page in the same browser window;
  - **window:** a second window loads its page, in a different window (DevTools `Browser.getWindowForTarget`: two window IDs for three tabs);
  - **quit:** every process of the profile has exited, and the browser's log shows no crash.
  - **Result:** 11 of 11 checks, in 1.7 s (steps 0.46, 0.19, 0.03, 0.10 and 0.27 s).
- **The checks can fail:**
  - against the stock Chromium build, the smoke test fails with exit 1 at "the browser is VietBrowser" (brands `Not:A-Brand, Chromium`);
  - with a renderer crashed on purpose (`chrome://crash`), the crash check fails ("Received signal 11, tab crashed");
  - after the failed run, no browser process of its profile was left.
- **Expected log noise:** without a display, the GPU process logs EGL and ANGLE initialization errors and falls back to software rendering. These are not crashes.
- **Full Linux sequence, run once from the current overlay:**

  | Step | Result | Time |
  |---|---|---|
  | `apply.py --check` | nothing to change | 14.6 s |
  | build of `chrome`, `chromedriver` and `vietbrowser_browser_tests` | up to date | 11.5 s |
  | `vietbrowser_browser_tests` | 8 of 8 passed | 2.5 s |
  | `verify.py strings` | PASS, 0 of 28,776 strings | 0.3 s |
  | `identity_check.py` | 6 of 6 checks | 11.0 s |
  | `smoke_test.py` | 11 of 11 checks | 1.7 s |
  | overlay unit tests | 24 of 24 passed, none skipped | 1.9 s |

- **First `chromedriver` build:** 109 steps, 0.3 min, run detached. Most of its code was already built for the browser tests.
- **Not covered by this gate:**
  - the Windows and macOS builds and their smoke tests (F6, F7, task 7.5);
  - release signing (F8);
  - background connections (task 3.5): both browsers still fetch Chromium components at startup.

### 2026-12-09: string audit, for F2 (task 2.4)

- **Check:** `fork/scripts/verify.py strings`, the start of release verification (design D10).
  - It reads every string of the English and Vietnamese locale packs (`out/linux-dev/locales/{en-US,vi}.pak`) and names each one from grit's generated headers.
  - A string fails if it says "Google Chrome", "Chrome" or "Chromium", unless `fork/string-audit.json` allows it.
  - Exceptions, each with a reason:
    - 8 phrases: Chrome Web Store and its Vietnamese name, the Chrome Extensions and Chrome Web Store skill, Chrome Root Store and Chrome Root Program, Chrome Apps, Chrome Enterprise, Chrome Dino, and the Chromium open-source attribution;
    - 5 messages: the copyright line, the company name, the two license lines and VietBrowser's own "based on Chromium" version line.
- **First run on the branded build of task 2.2:** failed with 830 strings. These came from Chromium's general catalogs (`generated_resources.grd`, `components_strings.grd`, `privacy_sandbox_strings.grd`, `extensions_strings.grd`), which the branding arguments don't select.
- **Fix:** `apply.py` now rebrands those 4 catalogs where they are, from Chromium's committed files (see `fork/branding/README.md`):
  - 548 of 18,741 messages had their English changed, in 49 `.grd`/`.grdp` files;
  - their translations were added under the new IDs, and translations of unchanged messages that named Chrome were rebranded, in 324 `.xtb` files;
  - the product-string catalogs now use the same rules, so their Vietnamese translations that said "Chrome" now say "VietBrowser".
- **Footprint:** 5 patches, 10 patched files, +33 −16 lines. Counting the 373 string files rebranded in place, 383 Chromium files differ from Chromium's (`chromium_files_touched` now counts all three kinds). The rebranded files are regenerated by `apply.py`, never edited by hand.
- **Timings:**
  - apply, which regenerates every catalog with grit: 15 s;
  - incremental build of `chrome` and `vietbrowser_browser_tests`: 234 steps, 0.6 min, 3.1 GB peak;
  - audit: 0.26 s.
- **Result:**
  - on the branded build: `PASS strings: 28776 strings in en-US, vi: 0 name the product as Google Chrome, Chrome or Chromium`, exit 0;
  - when a test catalog contains a planted "Google Chrome" string: exit 1, with the one planted string reported. `fork/scripts/tests/test_verify.py` covers this twice:
    - with small packs it writes itself;
    - with a copy of the build's `vi.pak` whose `IDS_PRODUCT_NAME` text was changed to "Trình duyệt Google Chrome" and written back with Chromium's own pack writer.
  - The same file also checks the store-name exception, attribution allowed only in the listed messages, an exception without a reason (exit 2) and a missing language (exit 2). Its pack reader matches Chromium's writer, aliases included. 21 of 21 overlay tests passed; none skipped.
- **Regression check after rebranding:**
  - `vietbrowser_browser_tests`: all passed (6 s);
  - `identity_check.py`: all 6 checks passed (11 s).

### 2026-12-09: identification sent to websites and the Linux development label, for F2 (tasks 2.3, 2.5)

- **Changes:**
  - patch 0005 (`components/embedder_support/user_agent_utils.cc`, one statement) lists "VietBrowser" in the client hints brands;
  - on Linux the about page's build type reads "Linux development build, not for general use" ("bản dựng phát triển cho Linux, không dành cho sử dụng chung"). This is VietBrowser's own code and needs no new patch.
- **Footprint:** 5 patches, 10 Chromium files patched, +33 −16 lines.
- **Build:** incremental, 235 steps in 0.4 min, after a first attempt stopped on a compile error in the patch (0.1 min).
- **Browser tests:** `vietbrowser_browser_tests`, 8 of 8 passed. New in this run:
  - `UserAgentTest.UserAgentIsChromesReducedFormat`: `browser-identity/identification-sent-to-websites#page-reads-the-user-agent`;
  - `UserAgentTest.BrandsListVietBrowserAndChromium`, which reads `navigator.userAgentData.brands` and captures `Sec-CH-UA` at the test server: `#page-reads-the-client-hints-brands`;
  - `AboutPageTest.LinuxBuildSaysItIsNotForGeneralUse`: `platform-support/linux-development-builds#linux-build-identifies-itself`.
- **Live check through DevTools, with a local server capturing headers:**
  - `Sec-CH-UA: "Not:A-Brand";v="8", "Chromium";v="156", "VietBrowser";v="156"`;
  - user agent `Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) HeadlessChrome/156.0.0.0 Safari/537.36` ("HeadlessChrome" only in headless mode; the browser test, which runs with a window, sees `Chrome/156.0.0.0`);
  - about page: "Version 0.1.0 (Linux development build, not for general use), based on Chromium 156.0.8078.149 (x86_64)".

### 2026-12-09: branding for F2 (task 2.2)

Part of gate F2. The gate itself stays PENDING until the ChromeDriver smoke test (task 2.6).

- **Mechanism:** `fork/scripts/apply.py` applies 4 patches and generates 238 branding files beside Chromium's own: logos and BRANDING under `chrome/app/theme/vietbrowser/`, and product-string catalogs with every translation. The build selects them with Chromium's `branding_path_component` and `branding_path_product` arguments. See `fork/branding/README.md`.
- **Footprint:** 4 patches, 9 Chromium files patched, +29 −12 lines; no Chromium file is replaced. Applying again changes nothing. A fresh apply on reverted files gives the same diff.
- **Build:**
  - `chrome` and `vietbrowser_browser_tests`, incremental after F1: 9.7 min, 21.5 GB peak, out directory 8.9 GB. It stopped on a compile error in a test file.
  - After the fix, the remaining 9 steps took 0.6 min.
  - A resource-only build before it (string catalogs and packs) took 2.3 min.
- **Browser tests:** `vietbrowser_browser_tests --ozone-platform=headless` on the host, 5 of 5 passed in 3 s:
  - `AboutPageTest.ShowsNameLogoBasedOnChromiumAndCredits`, `AboutPageTest.ShowsTheVietBrowserLogo`, `IdentityTest.ProductNameIsVietBrowser`: `browser-identity/product-name-in-the-user-interface#about-page`;
  - `AboutPageTest.ShowsBothVersionsAndTheBuildType`: `browser-identity/version-information#versions-on-the-about-page`;
  - `IdentityTest.LinuxIdentifiersAreVietBrowsers`: the desktop file, window class, icon name and default user-data folder.
- **Beside a stock Chromium:** `fork/scripts/identity_check.py` passed (all 6 checks), covering `browser-identity/separate-application-identity#installed-beside-google-chrome` (Linux form). In a temporary home folder:
  - the stock Chromium 156.0.8078.149 build (`$VB_CHROMIUM_ROOT/stock-chromium-156.0.8078.149/`, a copy of the F1 build) created `~/.config/chromium`, with 135 files;
  - VietBrowser then created its own new profile in `~/.config/vietbrowser-dev`, and the stock profile was unchanged;
  - `--version` reports `Chromium 156.0.8078.149` and `VietBrowser 156.0.8078.149`.
- **About page, checked through DevTools in both languages:**
  - "Version 0.1.0 (development build), based on Chromium 156.0.8078.149 (x86_64)";
  - "Phiên bản 0.1.0 (bản dựng phát triển), dựa trên Chromium 156.0.8078.149 (x86_64)";
  - Chromium attribution and the open-source credits link are kept.
- **Placeholders:** the logo, the publisher name and the macOS bundle ID (`test.vietbrowser.dev`) are development placeholders until decision (b) and the owner's artwork. VietBrowser's version 0.1.0 is assumed. The macOS icon sources stay Chromium's until task 7.2.
- **Found for later tasks:**
  - The branded English and Vietnamese packs still contain "Chrome" in about 374 strings, from catalogs that Chromium does not brand. Fixed in task 2.4 (string audit, record above).
  - Both browsers fetched Chromium components (for example CertificateRevocation and Crowd Deny) within seconds of starting. This is task 3.5 (background connections).

### 2026-12-09: gate F1, vanilla Chromium build (task 1.3)

**Status: PASSED.**

- **Build:** `fork/scripts/build.py linux-dev chrome --jobs 22` in the build container, with `fork/config/linux-dev.gn`: release build, no debug symbols, no Google API keys or OAuth client IDs, open codecs only, Widevine off. `gn gen` made 36,434 targets with no unused-argument warnings.
- **Build time:** 1 h 52.5 min of wall time, in two runs on 24 cores, 22 jobs:
  - run 1, attached to the session: 56.9 min, stopped on purpose at step 34,419 of 63,485 so the build could survive the end of the session;
  - run 2, a detached container (`build.py --detach`): 55.6 min for the remaining 22,922 steps, ending with the link of `chrome`, exit code 0.
  The incremental restart re-planned the remaining steps, so the two runs are not exactly one uninterrupted build; an uninterrupted build is expected to take about the same time.
- **Peak memory of the build container:** 23.3 GB in run 1 (sampled every 10 s with `docker stats`), 23.2 GB in run 2 (cgroup `memory.peak`), of 62.7 GB.
- **Disk:** `out/linux-dev` 7.9 GB; checkout plus output and caches 37.1 GB; 476 GB free afterwards (floor: 60 GB).
- **Opens a test page:** `fork/scripts/headless_check.py out/linux-dev`, run on the host with the sandbox on: `chrome --version` prints "Chromium 156.0.8078.149"; `--headless --dump-dom` of a page served from 127.0.0.1 returns the DOM with the marker its script writes; exit code 0.
- **Finding, sandbox in the container:** inside the build container the browser stops with "No usable sandbox", because Docker's default seccomp profile blocks the user namespaces Chromium's sandbox uses. The check therefore ran on the host (Ubuntu 22.04, `kernel.apparmor_restrict_unprivileged_userns = 0`). Tests that start the browser inside the container, such as the traffic test (task 3.5, design D7), need a decision: a seccomp profile that allows the sandbox, or `--no-sandbox` for that test only.
- **Evidence files** (on the build host, outside the repository): `$VB_CHROMIUM_ROOT/logs/f1-run1-attached.json`, `$VB_CHROMIUM_ROOT/logs/vb-build-linux-dev-1796809242.json` and `.log`.

### 2026-12-09: checkout for F1 (task 1.2)

- **Pin:** `fork/chromium.version`: Chromium 156.0.8078.149, branch 8078, Chrome Extended Stable (released 2026-12-08), commit `9f3bdf990179fe1c34dbeb23fef51d8b854c6410`.
- **Checkout:** `fork/scripts/sync.py` in the build container (`tools/chromium-build/Dockerfile`, image `vietbrowser-chromium-build:369c3e23dff5`, 3.9 GB): `gclient sync --nohooks --no-history -D`, then `gclient runhooks`. Wall time 10 min 30 s.
- **Result:** `src/chrome/VERSION` is 156.0.8078.149, matching the pin; `src` HEAD is the pinned commit, with a history of one commit (no history fetched).
- **Disk:** checkout 29.1 GB (`src` 29 GB, container home with depot_tools and vpython caches 1.4 GB); 484 GB free afterwards (floor: 60 GB).
- **Host:** Ubuntu 22.04, 24 cores, 62 GB RAM.

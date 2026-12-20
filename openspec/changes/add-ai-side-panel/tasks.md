# Tasks

**Status tags** (as in `establish-chromium-fork`):
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision or the developer's own accounts.
- `DEFERRED: <prerequisite>`: needs a machine or change the project does not have yet. A deferred task is never reported as passed.

**Evidence:**
- A scenario counts as verified only by a test, or by a recorded manual procedure, run on the platform it names.
- Tests carry `covers: ai-side-panel/<requirement-slug>#<scenario-slug>` comments.
- Results and timings of every build, test and manual run go in `docs/architecture/fork-gates.md`, under a heading for this change, newest first.
- Linux is the development platform. The Windows 11 VM is the Windows platform. macOS waits for decision 0.4(a).
- **Manual runs with real provider sites:**
  - Pictures must show no IP address and no account details.
  - No CAPTCHA is solved by automation.
  - Real sign-in is done only by the developer, with their own accounts (6.3).

## 0. Decisions

- [ ] 0.1 `OWNER` Record in design D4, D9 and D10 the owner's answers, with their dates. Verify that the design states each answer and that undecided items stay marked [P]. The questions:
  - which providers are listed, and whether Gemini, a Google service, is one of them;
  - the name "Tiện ích AI" / "AI extension", given that Chromium's Vietnamese interface calls extensions "Tiện ích";
  - the icon: Lucide `sparkles` in the pack's style, or another;
  - whether the button is pinned by default, and its place next to the Health button;
  - whether provider logos may be shown (with legal advice).

## 1. Providers, entry point and icon

- [ ] 1.1 `READY` On the Windows 11 VM, signed out, open each proposed provider (D4) in a normal tab of the current development build. For each, record:
  - whether its prompt address fills in or sends the prompt;
  - the longest prompt URL it accepts, tried at 2, 4, 8 and 16 KB;
  - the hosts its sign-in pages use (Google, Apple, Microsoft, email);
  - whether it loads and can be used at the panel's minimum width.

  Verify that design D4's table has no [P] left for the values checked, that each value has its date, and that the run is recorded in `fork-gates.md` with pictures free of IP addresses.
- [x] 1.2 `READY` Add the overlay feature `kVietBrowserAiPanel` and, as one new patch after 0042, in the pattern of patch 0039:
  - the action `kActionShowVietBrowserAiPanel` and the command `IDC_VIETBROWSER_AI_PANEL` (40902);
  - the app-menu item;
  - the window-wide side panel entry id `kVietBrowserAiPanel`;
  - the selection item of the context menu, the navigation throttle's hook and the profile prefs. As built (2026-12-18), there is no WebUI page: the chooser is native views (design D2, D9), so the WebUI config for `chrome://vietbrowser-ai-panel` was dropped.

  Pin the action after the Health button in `frame/frame_defaults.cc`, except for incognito and guest profiles. Verify with browser tests:
  - `ai-side-panel/ai-button-on-the-toolbar#opening-from-the-toolbar` and `#unpinned-button`;
  - `ai-side-panel/not-offered-where-pages-may-be-private#incognito-window`, and the same in a guest window;
  - the patch applies with `fork/scripts/apply.py --check`, every other patch still checks on its own, and the patch is listed in `fork/patches/series`.
- [x] 1.3 `BLOCKED: 1.2` Add the icon chosen in 0.1, or the proposed one until then, through `fork/branding/icons/` with its source and licence in `manifest.json`. Verify that `fork/scripts/brand.py check` passes and `fork/scripts/tests/test_brand.py` passes, and capture the toolbar in light and dark mode for the owner.

## 2. The provider page

- [x] 2.1 `BLOCKED: 1.2` Write `ai_panel/providers.json` with the values of 1.1 (or D4's proposed values until then), its loader, and a test-only override. Also write the chooser page, the profile pref for the choice, and the header's provider menu. Verify:
  - unit tests of the loader: required fields, `https` only, and a missing prompt address read as none;
  - browser tests `ai-side-panel/choosing-a-provider#first-opening`, `#choice-remembered` (with a `PRE_` restart) and `#changing-provider`;
  - `ai-side-panel/providers-come-with-the-build#no-list-from-the-network`, with the test server's request log.
- [x] 2.2 `BLOCKED: 2.1` Write `AiPanelWebView` with its delegate (modelled on Lens's panel web view), the main-frame navigation throttle, pop-up handling for sign-in hosts, the header's host display, and "Mở trong tab" (D2, D3). Keep one provider WebContents per window (D8). Verify with browser tests against fake providers:
  - `ai-side-panel/one-panel-for-the-window#switching-tabs` and `#closed-and-reopened`, where the fake provider counts its page loads;
  - `ai-side-panel/the-real-provider-website-and-account#already-signed-in-on-a-tab` and `#signed-out-in-the-panel`, using a cookie set by the fake provider;
  - `ai-side-panel/sign-in-through-another-company#sign-in-with-google`, a fake sign-in host that posts back to its opener from a pop-up;
  - `ai-side-panel/other-sites-open-in-a-tab#link-in-an-answer`, with a link, a redirect and a script navigation to an off-list host;
  - `ai-side-panel/open-in-a-tab#moving-a-conversation-to-a-tab`.
- [ ] 2.3 `BLOCKED: 2.2` Refuse device and permission requests, and route the file chooser, downloads and JavaScript dialogs (D5). Verify with browser tests:
  - `ai-side-panel/what-the-panel-allows#uploading-a-file`, with a test file chooser;
  - `#microphone-asked-for`, with no permission prompt shown and the notice in the header;
  - a download from the fake provider that reaches the downloads list;
  - an `alert()` that is shown and can be closed.
- [x] 2.4 `BLOCKED: 2.1` Add to `fork/scripts/traffic_test.py` a run with a provider chosen and the panel never opened. Verify `ai-side-panel/nothing-connects-before-the-user-asks#idle-browser` on Linux, with no request to any host of the provider list, and that the script's own tests pass.

## 3. Quick actions and consent

- [x] 3.1 `BLOCKED: 2.1` Write the prompt builder (D6): the template in the interface language, the address without query and fragment, and the cut to fit at a word boundary. Verify with unit tests:
  - the address cases of `ai-side-panel/summarize-this-page#address-with-a-query`;
  - a Vietnamese text that fits the limit exactly when encoded, and one that does not;
  - a cut that never splits a word or a percent-encoded character;
  - the English template when the interface is in English.
- [x] 3.2 `BLOCKED: 2.2, 3.1` Add "Tóm tắt trang này" to the header, with availability from `ai_summary/availability` and the page text from `ai_summary/page_text`. Verify with browser tests:
  - `ai-side-panel/summarize-this-page#article-summarized-with-claude`, where the fake provider records the prompt it received;
  - `#long-page`;
  - `ai-side-panel/not-offered-where-pages-may-be-private#sign-in-page`, and the same on `chrome://`, `file://`, an error page and a warning page.
- [x] 3.3 `BLOCKED: 3.2` Add the context-menu item for selected text, `IDC_VIETBROWSER_AI_ASK_SELECTION` (40903), in the patch of 1.2. Verify with browser tests:
  - `ai-side-panel/ask-about-the-selected-text#selection-sent`;
  - the item is absent on a page with a password field and in an incognito window.
- [x] 3.4 `BLOCKED: 3.2` Add the clipboard path for a provider without a prompt address. Verify `ai-side-panel/provider-without-a-prompt-address#copy-instead-of-send` with a browser test that reads the clipboard and the fake provider's request log.
- [x] 3.5 `BLOCKED: 3.2` Add the inline consent card, the consent pref, and the settings rows in the AI section of patch 0037 (D7). Verify with browser tests:
  - `ai-side-panel/consent-before-page-content-goes-to-a-provider#first-quick-action-with-a-provider`;
  - `#declined`, where the fake provider received nothing;
  - `#cleared-in-settings`.
- [x] 3.6 `READY` Remove "Tóm tắt trang này" and its "unavailable" line from the panel after the owner's review of 2026-12-21 (D6), with the panel's page-text path, its strings and its tests. Move the tests of the prompt, the long text, the clipboard path, consent and the keyboard to "Hỏi Tiện ích AI". Update the user pages and the captures. Verify with browser tests:
  - `ai-side-panel/ask-about-the-selected-text#selection-sent`, `#long-selection`, and `#address-with-a-query`;
  - `ai-side-panel/no-page-button-in-the-panel#any-provider`;
  - `ai-side-panel/provider-without-a-prompt-address#copy-instead-of-send`;
  - `ai-side-panel/consent-before-page-content-goes-to-a-provider#first-quick-action-with-a-provider`, `#declined` and `#cleared-in-settings`;
  - `ai-side-panel/not-offered-where-pages-may-be-private#sign-in-page`, and the item absent on `chrome://`, `file://`, an error page and a warning page;
  - `ai-side-panel/keyboard-and-screen-reader#keyboard-only`;
  - the development summary's tests, unchanged.

## 4. The summary moves into the panel

- [x] 4.1 `BLOCKED: 2.1` Remove patch 0036's menu items while `kVietBrowserAiPanel` is on. Add "VietBrowser AI (thử nghiệm)" to the chooser and the provider menu in builds with a gateway; it runs `IDC_VIETBROWSER_SUMMARIZE_PAGE` (D9). Update `add-ai-page-summary`'s Requirement "Summary on request" and its scenarios to name the panel as the way in, with the date. Move its browser tests from the app menu to the panel. Verify:
  - `ai-side-panel/the-development-summary-in-the-panel#release-build` and `#development-build-with-a-gateway`;
  - every summary browser test passes through the panel;
  - with the feature off, the two menu items are back;
  - `openspec validate add-ai-page-summary --strict` and `openspec validate add-ai-side-panel --strict` pass.

## 5. Strings, accessibility and documents

- [x] 5.1 `BLOCKED: 3.5` Write every string in English and Vietnamese (`vietbrowser_ui_strings.grd` and the `.xtb`), and give each control an accessible name. Check the header's colours in light and dark mode. Verify:
  - `ai-side-panel/keyboard-and-screen-reader#keyboard-only` with a browser test that uses only key presses and checks focus moves;
  - an accessibility-tree check that every control has a name in both languages;
  - `test_brand.py` checks the header's colour pairs at 4.5:1 or more. As built (2026-12-18): the header is native views (D2), whose colours come from the browser's colour pipeline (patch 0023), not from `tokens.json`, so `AiPanelColourTest.TextContrast/Light` and `/Dark` measure every label, button and menu of the chooser, the header and the consent request on the drawn pixels instead, at 4.5:1 or more.
- [x] 5.2 `BLOCKED: 4.1` Write a user page, `docs/help/ai-panel.vi.md` and `ai-panel.en.md`. It covers:
  - choosing a provider and signing in with one's own account;
  - what a quick action sends, and the consent;
  - where the feature is off;
  - that a page's text may contain instructions to the AI;
  - "Mở trong tab".

  Update the capability map's section E and the roadmap with this change. Verify that every relative link in the changed files resolves, and that the user page's wording matches the panel's strings.

## 6. Platforms

- [x] 6.1 `BLOCKED: 5.2` On Linux, run `vietbrowser_unittests` and the full `vietbrowser_browser_tests`. Verify that every test passes, none is newly skipped, and the numbers and times are recorded in `fork-gates.md`.
- [ ] 6.2 `BLOCKED: 6.1` On the Windows 11 VM, run the same tests. Then do the manual run with the real sites, signed out: each listed provider in the panel, a quick action, a link to another site, and "Mở trong tab". Verify that the tests pass on Windows, and that the run is recorded with pictures free of IP addresses and account details.
- [ ] 6.3 `OWNER` The developer signs in, with their own accounts, to each listed provider in the panel on Windows 11, including one sign-in through Google, Apple or Microsoft, and runs one quick action with each. Verify that the result per provider is recorded in `fork-gates.md`, with no credential or account detail in the record.
- [ ] 6.4 `DEFERRED: 0.4(a) (a Mac)` On macOS, run the tests and the manual run of 6.2. Verify that the tests pass on macOS and the run is recorded.

## Workflow follow-up

- Archive the change after the owner's answers (0.1), the developer's sign-in run (6.3) and the review of the captures.
- Archive `add-ai-page-summary` first, or together with this change, since 4.1 changes one of its requirements.

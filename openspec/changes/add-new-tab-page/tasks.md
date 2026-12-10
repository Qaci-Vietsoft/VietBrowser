# Tasks

**Status tags.** The same as in `establish-chromium-fork`:
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision.
- `DEFERRED: <prerequisite>`: needs a machine or a change the project does not have yet. A deferred task is never reported as passed.

**Evidence.**
- A scenario counts as verified only by a test, or by a recorded manual procedure, run on the platform it names.
- Tests carry `covers: new-tab-page/<requirement-slug>#<scenario-slug>` comments. Below, `requirement#scenario` is within `new-tab-page`, and `#scenario` repeats the last requirement named.
- The results and timings of every build, test and check go in `docs/architecture/fork-gates.md`, under a heading for this change.

```mermaid
flowchart LR
  G1["1 Generated resources"] --> G2["2 Page and patch"]
  G2 --> G3["3 Page behaviour tests"]
  G2 --> G4["4 Style and language tests"]
  G3 --> G5["5 Integration"]
  G4 --> G5
```

## 1. Generated resources

- [x] 1.1 `READY` Extend `fork/scripts/brand.py` (D4) to generate `fork/src/vietbrowser/browser/new_tab/resources/generated/`:
  - `vietsoft_tokens.css`;
  - the 9 font files;
  - `VietBrowser.svg`, `vietsoft-mark.svg` and the five app SVGs.

  The token CSS comes from a function shared with the server's `page.css`, and stale files in the folder are removed. Update `fork/branding/README.md`'s table of outputs outside `overrides/`.

  Verify:
  - new `test_brand.py` tests: outputs listed in the manifest; copies byte-identical to the design source; stale file removed; the token CSS has the dark block and the 9 faces with `unicode-range`;
  - `brand.py generate` twice writes nothing the second time, and the server's static files are byte-identical to before;
  - `brand.py check` passes.
- [x] 1.2 `READY` Add a contrast test for the new-tab page's colour pairs, computed from `tokens.json` in light and dark: text on the background, muted text on cards, the button text on the primary colour, the search field's border and the focus outline. Verify that the test passes, and record each pair's ratio in the fork-gates entry. If a pair fails, stop and report: the fix changes the design (`new-tab-page-in-vietsoft-style#contrast`).

## 2. Page and patch

- [x] 2.1 `BLOCKED: 1.1` Add `//vietbrowser/common:new_tab_page`, which depends on `//base` only and holds the feature `VietBrowserNewTabPage` (on by default) and the page's address. Add `//vietbrowser/browser/new_tab` (D2, D3, D5, D6):
  - the WebUI config, the controller, the data source with its CSP, and the message handler for `search` and `openIncognitoWindow`;
  - `vietsoft_apps.cc`, with the six apps and empty addresses;
  - `new_tab_page.html`, `.css` and `.js`;
  - the `generate_grd` and `grit` targets;
  - the new strings in `app/vietbrowser_ui_strings.grd`, with Vietnamese in `vietbrowser_ui_strings_vi.xtb` and IDs from `fork/scripts/xtb_ids.py`.

  Add a unit test for the app list: the order, and that every non-empty address is HTTPS. Verify that it passes in `vietbrowser_unittests`.
- [x] 2.2 `BLOCKED: 2.1` Write the new patch `0022-ntp-vietbrowser-new-tab-page.patch` (D1, D2). It touches:
  - `chrome/browser/search/search.cc` and its `BUILD.gn`: the branch in `NewTabURLDetails::ForProfile`;
  - `chrome/browser/ui/webui/chrome_web_ui_configs.cc` and its `BUILD.gn`: the config registration.

  Extend patch 0003 with the resource pack's entry in `tools/gritsettings/resource_ids.spec`, and patch 0001 with the pack in `chrome/BUILD.gn` (D4: `chrome/chrome_paks.gni` belongs to patch 0017). Give each patch the standard header and add the new one to `series`.

  Verify:
  - `apply.py` applies the series and `apply.py --check` reports nothing to write;
  - `linux-dev` builds `chrome`, `vietbrowser_browser_tests` and `vietbrowser_unittests`;
  - a manual start of the built browser opens the page in a new tab, recorded with a screenshot under the scratchpad.

  Record the build times and the new footprint (patches, files, lines).

## 3. Page behaviour tests

- [x] 3.1 `BLOCKED: 2.2` Add `fork/src/vietbrowser/test/new_tab_page_browsertest.cc`, with tests for:
  - `vietbrowsers-page-opens-in-a-new-tab#new-tab-with-google-as-the-search-engine`: our page; the address bar empty and focused;
  - `#new-tab-with-another-search-engine`: a test engine with an HTTPS new-tab address, which receives no request;
  - `overrides-of-the-new-tab-page-are-kept#administrator-sets-the-new-tab-location` and `#incognito-window`;
  - `search-from-the-new-tab-page#searching` (Enter and the button, with a test engine on the embedded server), `#typing-sends-nothing` and `#search-turned-off-by-policy`;
  - `vietsoft-app-tiles#apps-not-yet-launched` (order, logos loaded, no link, no focus) and `#app-with-an-address` (through the test override of the list);
  - `cards-state-only-what-is-true#cards-in-this-build`, `#opening-an-incognito-window-from-its-card` and `#shortcut-shown-for-the-platform`;
  - `no-network-request-from-the-new-tab-page#opening-the-page` and `#strict-content-policy` (the CSP header from the navigation).

  Make `SuggestionPrefetchOnTest.NewTabPageFetches` turn `VietBrowserNewTabPage` off, since its positive control needs Chromium's page. Verify that the new tests and the background-request tests pass. Record the times.

## 4. Style and language tests

- [x] 4.1 `BLOCKED: 2.2` Add browser tests for:
  - `new-tab-page-in-vietsoft-style#light-and-dark-mode`: the body's computed colours equal the light and the dark tokens; `document.fonts.check` for "ặữĐ" in Be Vietnam Pro;
  - `#keyboard-focus`: after Tab, the search box, the button and the incognito card each have a computed 3 px outline;
  - `new-tab-page-in-vietnamese-and-english#vietnamese-interface` and `#english-interface`: the tab title, the button and the card text.

  Verify that they pass, and that `verify.py strings` still finds no Chrome or Google product name. Record the times.
- [x] 4.2 `BLOCKED: 4.1` Capture the page in light and dark mode, in Vietnamese and English, from the built browser. Save the captures in this change's `review/` folder beside the owner's screenshot, look at them, and note every visible difference from the screenshot in design.md. Verify that the files exist and that design.md lists the differences.
- [ ] 4.3 `OWNER` `BLOCKED: 4.2` The owner reviews the captures against the screenshot and answers the open questions in design.md (tile addresses, the Store logo, the Vietnamese terms, the theme colour). Record the answers and the date in design.md, and turn any change they call for into tasks.

## 5. Integration

- [ ] 5.1 `BLOCKED: 3.1, 4.1, 1.2` Run, on Linux:
  - all `fork/scripts` tests, and `test_brand.py` in the brand environment;
  - the server tests;
  - `apply.py --check`;
  - `verify.py brand` and `verify.py strings`;
  - the full `vietbrowser_browser_tests` and `vietbrowser_unittests` suites;
  - the traffic test's `first-run-idle` scenario, whose host list must be no longer than in the last recorded run.

  Update roadmap item 21 and the capability map's "New tab page customization" row: our page shipped with fixed tiles, and customization not addressed. Record a fork-gates entry for this change with every result and time, the new patch footprint, and the deferred Windows and macOS checks. Verify that nothing failed or was skipped without a recorded reason.
- [ ] 5.2 `DEFERRED: 0.4(a), EC 7.1, EC 7.2` On Windows 11 and macOS, open a new tab in the development package and check the page, the address bar focus and the platform shortcut on the incognito card (`cards-state-only-what-is-true#shortcut-shown-for-the-platform` on macOS).

## Workflow follow-up

- Fill in tile addresses as the apps launch, one entry in `vietsoft_apps.cc` each, with the address-override test extended if needed.
- A separate change covers the screenshot's frame: the address-bar hint, the bookmark and download buttons, the menu icon, the avatar and, once `add-content-blocking` exists, the tracker chip.
- Archive the change after review, once 5.2 has run on Windows and macOS or the owner accepts it as deferred.

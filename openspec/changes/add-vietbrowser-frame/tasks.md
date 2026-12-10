# Tasks

**Status tags.** The same as in `establish-chromium-fork`:
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision.
- `DEFERRED: <prerequisite>`: needs a machine or a change the project does not have yet. A deferred task is never reported as passed.

**Evidence.**
- A scenario counts as verified only by a test, or by a recorded manual procedure, run on the platform it names.
- Tests carry `covers: browser-frame/<requirement-slug>#<scenario-slug>` comments. Below, `requirement#scenario` is within `browser-frame`, and `#scenario` repeats the last requirement named.
- The results and timings of every build, test and check go in `docs/architecture/fork-gates.md`, under a heading for this change.
- New patches are written with `rebase.py refresh`. No file is changed by more than one patch.

```mermaid
flowchart LR
  G1["1 Colour decision in visual-identity"] --> G3["3 Colours"]
  G2["2 Icons"] --> G7["7 Integration and review"]
  G3 --> G7
  G4["4 Tab shape"] --> G7
  G5["5 Address-bar hint"] --> G7
  G6["6 Default buttons"] --> G7
```

## 1. Colour decision in visual-identity

- [x] 1.1 `READY` Record the owner's answer to open question 4 in `openspec/changes/add-vietsoft-visual-identity/design.md`: "Neutral grey, indigo accents", 2026-12-10, built by `add-vietbrowser-frame`. Then make these updates in that change:
  - **Spec, requirement "Default browser colour":** while the profile uses the default appearance, the window frame and tabs take VietSoft greys (`browser-frame`), and buttons and focus indicators keep indigo. Update the light and dark scenarios to match. The user-choice and reset scenarios stay.
  - **Task 3.4:** note that the variant stays tonal spot and that the frame greys come from this change.

  Verify:
  - `openspec validate add-vietsoft-visual-identity --strict` and `openspec validate add-vietbrowser-frame --strict` both pass;
  - no other requirement in `visual-identity` changed (`git diff` on its spec).

## 2. Icons

- [x] 2.1 `READY` Add the icon sources in `fork/branding/icons/` (D1):
  - **References to pack icons:** `arrow`, `menu`, `download`, `search`.
  - **Drawn SVGs:** reload, ×, ribbon, star outline, filled star, +. Use the pack's 24-unit grid, 2-unit stroke, and round caps and joins.
  - **`manifest.json`:** for each icon, its source, transform, target Chromium file, right-to-left flip, origin and licence.

  Add a section to `fork/branding/README.md`.

  Verify with new `test_brand.py` tests:
  - every manifest entry has every field;
  - pack sources resolve to files in `design/vietsoft/assets/Icons/`;
  - drawn SVGs use only the allowed elements, a `0 0 24 24` view box, a stroke of 2, and round caps and joins.
- [x] 2.2 `BLOCKED: 2.1` Add `brand.py icons`, also run by `brand.py generate` (D1). It converts the SVGs into `.icon` files:
  - in `fork/branding/frame-icons/<chromium path>`, listed under "copy" in `fork/branding/branding.json`;
  - in `fork/src/vietbrowser/browser/frame/icons/`, under VietBrowser's names.

  Track the outputs in `generated.json`, and update the README's table of outputs.

  Verify:
  - new converter tests:
    - each path command, absolute and relative, including arcs;
    - `line`, `polyline`, `circle` and `rect`;
    - the mirror transform;
    - `FLIPS_IN_RTL`;
    - a filled icon without `STROKE`;
  - a second `brand.py generate` writes nothing;
  - `brand.py check` and `verify.py brand` pass;
  - a source with no recorded origin makes the generator fail and name it: `recorded-icon-sources#source-without-a-recorded-origin`;
  - a hand-edited copy makes `brand.py check` fail and name the file: `#generated-file-differs-from-its-source`.
- [x] 2.3 `BLOCKED: 2.2` Add the overlay `aggregate_vector_icons` target in `fork/src/vietbrowser/browser/frame/`. Run `apply.py`, then build `chrome` and `browser_tests` with a detached `build.py linux-dev` build.

  Verify:
  - `apply.py --check` lists the 12 copies as "would copy" before applying and "unchanged" after, and refuses none;
  - the build passes.
- [x] 2.4 `BLOCKED: 2.3` Add the icon browser tests in `fork/src/vietbrowser/test/browser_frame_browsertest.cc`:
  - `vietsoft-icons-in-the-frame#icons-in-a-new-window`: every button in the D1 table, compared with the overlay copy;
  - `#menu-button`: the ≡ image, and an accessible name equal to Chromium's string;
  - `#right-to-left-language`;
  - `#button-states`.

  Add a control test: the same comparison against a different overlay icon must report a difference.

  Verify that every test passes three times in a row (`--gtest_repeat=3`).

## 3. Colours

- [x] 3.1 `BLOCKED: 1.1` Add `fork/src/vietbrowser/browser/appearance/frame_colors.cc` with the key check and the D2 colour table. Then add patch 0023 `frame-colours`:
  - the call in `chrome/browser/ui/color/chrome_color_mixers.cc`, right after `AddNativeChromeColorMixer`;
  - the dependency in `chrome/browser/ui/color/BUILD.gn`.

  Confirm the `ColorProviderKey` field names, and the ids of the address bar's focus outline and leading icon. Record them in D2.

  Verify:
  - `gn check` on `//chrome/browser/ui/color` and `//vietbrowser/...` passes;
  - the build passes;
  - `apply.py --check` reports 23 patches.
- [x] 3.2 `BLOCKED: 3.1` Add the colour browser tests:
  - `neutral-grey-frame-in-light-mode#new-profile-in-light-mode`;
  - `#window-not-in-focus`;
  - `neutral-grey-frame-in-dark-mode#new-profile-in-dark-mode`;
  - `#system-switches-mode`;
  - `indigo-accents#keyboard-focus-on-a-toolbar-button`;
  - `#focused-address-bar`;
  - `user-theme-and-policy-colours-take-precedence#user-chooses-a-colour`;
  - `#installed-theme`;
  - `#gtk-theme-on-linux`;
  - `#colour-set-by-policy`;
  - `#reset-to-default`.

  If GTK cannot load in the test environment, record why. In that case, verify `#gtk-theme-on-linux` with a recorded manual start on the host desktop instead; it is not reported as a test pass.

  Verify that the tests pass three times in a row.
- [x] 3.3 `BLOCKED: 3.2` Add the contrast test `readable-frame#contrast-check` for the D2 pairs in light and dark mode. Rerun `appearance_browsertest.cc` (visual-identity tasks 3.1 and 3.3), and update its frame-colour expectations to the requirement as revised in 1.1.

  Verify:
  - both test files pass;
  - each pair's ratio is recorded in the fork-gates entry.

  If a pair fails, stop and report: the fix changes the design.

  When both pass, mark `add-vietsoft-visual-identity` task 3.4 done, citing the owner's answer of 2026-12-10.

## 4. Tab shape

- [x] 4.1 `READY` Add patch 0024 `frame-tab-shape` (D3):
  - `chrome/browser/ui/tabs/tab_style.cc`: top corner radius 8;
  - `chrome/browser/ui/views/tabs/common/horizontal_tab_style_views.cc`: no outward curves on the drawn paths;
  - `chrome/browser/ui/layout_constants.cc`: `kTabHeight` 30.

  Verify:
  - the build passes;
  - Chromium's own tab-strip browser tests (`TabStripBrowsertest.*`, `TabHoverCard*`) pass, or each failure is shown to come from the intended shape change and recorded;
  - `apply.py --check` reports the patch.
- [x] 4.2 `BLOCKED: 4.1` Add the shape browser tests:
  - `rounded-active-tab-without-curved-feet#active-tab-outline`;
  - `#inactive-tab`;
  - `#tab-height`;
  - `pill-shaped-address-bar#address-bar-shape`.

  Verify that they pass three times in a row.

## 5. Address-bar hint

- [x] 5.1 `READY` Add `IDS_VIETBROWSER_OMNIBOX_HINT` to `vietbrowser_ui_strings.grd`, with its Vietnamese translation in `vietbrowser_ui_strings_vi.xtb`. Add patch 0025 `frame-address-bar-hint`, covering `omnibox_placeholder_util.cc` and `chrome/browser/ui/views/omnibox/BUILD.gn` (D4).

  Verify:
  - `verify.py strings` passes, and its string count rises by one;
  - the build passes.
- [x] 5.2 `BLOCKED: 5.1` Add the hint browser tests:
  - `address-bar-hint#vietnamese`;
  - `#english` (both with the `LANGUAGE` fixtures, Linux only);
  - `#any-search-engine`;
  - `#keyword-mode`.

  Verify that they pass three times in a row.

## 6. Default buttons

- [x] 6.1 `READY` Add `vietbrowser::OverrideFramePrefDefaults`, called from the existing profile-pref hook (D5). Add the browser tests:
  - `bookmarks-and-download-buttons-shown-by-default#new-profile`;
  - `#bookmarks-button`;
  - `#unpinned-button` (a `PRE_` test that unpins, and a main test after the restart).

  Verify that they pass three times in a row, and that no patch was added for this task.

## 7. Integration and review

- [ ] 7.1 `BLOCKED: 2.4, 3.3, 4.2, 5.2, 6.1` Run the full checks:
  - all `vietbrowser_browser_tests` and `vietbrowser_unittests`;
  - `verify.py strings` and `verify.py brand`;
  - the `fork/scripts` tests and `test_brand`;
  - `apply.py --check` (25 patches);
  - the traffic test's `first-run-idle` scenario.

  Record each result and timing in a fork-gates entry, with the patch footprint.

  Verify:
  - every test passes;
  - the traffic test shows no unlisted host and the same pending hosts as its last recorded run.

  The paused security change's known failures (5 on 2026-12-10) block this task, as in `add-new-tab-page` task 5.1.
- [x] 7.2 `BLOCKED: 7.1` Capture the window (D6) in Vietnamese and English, light and dark, plus one capture with an extension menu open. Save the captures in `review/` with the owner's screenshot, and list every visible difference in design.md. Update the capability map's "Browser identity" row.

  Verify that the five captures exist, and that the differences list covers tabs, toolbar, address bar, buttons and colours.
- [x] 7.3 `OWNER` `BLOCKED: 7.2` The owner reviews the captures and answers open questions 1 to 3. Record the answers and the date in design.md.
- [ ] 7.4 `DEFERRED: 0.4(a)` On Windows and macOS development packages, verify `same-frame-on-every-desktop-platform#windows-and-macos-packages` with a recorded manual procedure, including the caption buttons beside a 30 dip tab strip on Windows.

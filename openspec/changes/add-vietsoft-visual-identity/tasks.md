# Tasks

**Status tags.** The same as in `establish-chromium-fork`:
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision.
- `DEFERRED: <prerequisite>`: needs a machine or a change the project does not have yet. A deferred task is never reported as passed.

Tasks named `EC x.y` belong to `establish-chromium-fork`.

**Evidence.**
- A scenario counts as verified only by a test, or a recorded manual procedure, run on the platform it names.
- Checks against the security server run against its test mode, and are recorded as such.
- Tests carry `covers: visual-identity/<requirement-slug>#<scenario-slug>` comments. Below, `requirement#scenario` is within `visual-identity`, and `#scenario` repeats the last requirement named.
- Results and timings of every build, test and check go in `docs/architecture/fork-gates.md`, under a heading for this change.

```mermaid
flowchart LR
  G0["0 Design source"] --> G1["1 Generator"]
  G1 --> G2["2 Icons in the build"]
  G1 --> G3["3 Default colour"]
  G1 --> G4["4 Server pages"]
  G2 --> G4
  G2 --> G5["5 Integration"]
  G3 --> G5
  G4 --> G5
```

## 0. Design source

- [x] 0.1 `READY` Move the pack to `design/vietsoft/` (D1):
  - move `VietSoft/` there, and drop the `.DS_Store` files;
  - add `SOURCE.md`, recording the origin from the pack's README, the date received (2026-12-10) and who delivered it, with an empty "Reported to the pack's owner" section;
  - add Lucide's ISC licence as `licenses/ISC-lucide.txt`.

  Verify that every file in `manifest.json` exists under `design/vietsoft/`, that no `.DS_Store` remains, and that `git status` shows only the new folder.

## 1. Generator

- [x] 1.1 `BLOCKED: 0.1` Add `fork/scripts/requirements-brand.txt`, pinning cairosvg, fontTools and brotli, and document creating its virtual environment in `fork/branding/README.md`. Verify that a fresh environment installs from the file and prints the three versions.
- [x] 1.2 `BLOCKED: 1.1` Write `fork/scripts/brand.py generate` for the icon outputs (D3), and remove `make_placeholder_icons.py`. The outputs:
  - PNG sizes, each rendered from the SVG;
  - Windows `.ico` files with separately rendered sizes, and the tiles;
  - the macOS asset-catalog PNGs on Apple's 824/1024 grid;
  - the mono image;
  - the logo-and-name images in Be Vietnam Pro 700;
  - the SVG copies;
  - `product.icon` and `product_refresh.icon` through the vector-icon converter.

  Designer-supplied exports under `design/vietsoft/assets/Apps/VietBrowser/` take precedence. Update `fork/branding/README.md`: the placeholder row goes, the generator is described, and the macOS compiled files stay listed as Chromium's.

  Verify with unit tests in `fork/scripts/tests/test_brand.py`:
  - each ICO parses with all its sizes;
  - the converter's output for the artwork matches a recorded fixture, and it refuses an SVG with an element it does not support;
  - `application-icon-from-the-design-source#artwork-unchanged`: the generated 256 px PNG equals the SVG rendered at 256 px, and so does the inner 824/1024 area of the macOS 1024 image.

  Also save a contact sheet of every output under the scratchpad, and look at it.
- [x] 1.3 `BLOCKED: 1.2` Add the manifest `fork/branding/generated.json` and `brand.py check` (D2). The check fails, naming the file, on:
  - a changed source;
  - a hand-edited output;
  - a missing output;
  - the placeholder's hash;
  - a missing `SOURCE.md` or licence file.

  Verify with unit tests:
  - `#placeholder-left-in-a-build`;
  - `design-source-in-the-repository#design-source-changed-without-regenerating`;
  - `#origin-and-licences-recorded`.

  Also verify `#regenerating-changes-nothing`: run `brand.py generate` twice on the generating host, and `git status` shows no change. Record the host and tool versions in the manifest.
- [x] 1.4 `BLOCKED: 1.3` Add `verify.py brand`. It runs `brand.py check`, then compares the Linux icons in `out/<target>/` (`product_logo_*.png`) with the generated files. Verify with tests in `test_verify.py`, using a fake output folder: matching, one icon different, one icon missing.

## 2. Icons in the build

- [x] 2.1 `BLOCKED: 1.4` Apply and build `linux-dev` (`chrome`, `vietbrowser_browser_tests`).
  - Add a browser test that compares the product-logo images the browser loads (16 and 32 px at 100% and 200%) with the generated files, read through `data` as `AboutPageTest` does: `application-icon-from-the-design-source#icon-in-the-linux-build`.
  - Run `verify.py brand --target linux-dev`.
  - Update the "Browser identity" row of `docs/product/capability-map.md`: the real icon on Linux, Windows and macOS checks deferred.

  Verify that the test and the check pass and that the existing `AboutPageTest` still passes. Record the build and test times.
- [ ] 2.2 `DEFERRED: 0.4(a), EC 7.1, EC 7.2` On Windows 11 and on macOS, install the development package, then check the application file, the shortcut, and the taskbar or dock icon (`#icon-on-windows-and-macos`). On macOS, also build `app.icns`, `Assets.car` and `AppIcon.icon` from the generated asset-catalog PNGs with Apple's tools.
  - **Windows 11, 2026-12-15 (macOS not run, so not done):** `chrome.exe`, its desktop shortcut and the taskbar showed Chromium's icon, because `chrome_exe.rc` and `chrome_dll.rc` name `theme\chromium\win` for every build that is not Google Chrome's. Patch 0038 makes them name `theme\vietbrowser\win`. After it, the installed package shows the VietBrowser icon on `chrome.exe` in File Explorer, the desktop shortcut and the taskbar (fork-gates record of 2026-12-15).

## 3. Default colour

- [x] 3.1 `BLOCKED: 1.3` Add `fork/src/vietbrowser/browser/appearance/` (D4):
  - `brand.py` generates `vietsoft_colors.h`;
  - `OverrideAppearancePrefDefaults` sets `kUserColor`, `kBrowserColorVariant` and, on Linux, `kSystemTheme`;
  - `OverrideProfilePrefDefaults` calls it.

  Verify with browser tests on Linux:
  - `default-browser-colour#new-profile-in-light-mode` and `#new-profile-in-dark-mode`;
  - `#user-chooses-another-colour`: a `PRE_` test picks a colour, then the grey theme, and the main test checks each survives a restart;
  - `#reset-to-default`;
  - `policy-colour-takes-precedence#theme-colour-set-by-policy`, through the policy test provider.

  Record the times.
- [x] 3.2 `BLOCKED: 3.1` Find what Customize Chrome's "Default colour" swatch writes, by reading the code and with a browser test that triggers its handler. Record the result under Risks in design.md. If it writes an explicit transparent colour, keep that behaviour (the user chose Chromium's colour) and add a test that asserts it. Verify that the test passes.
- [x] 3.3 `BLOCKED: 3.1` Add the contrast browser test for the D5 pairs, in light and dark mode: `readable-browser-colours#contrast-check`. Verify that it passes, and record each pair's ratio in the fork-gates entry. If a pair fails, stop and report: changing the variant or the seed changes the design.
- [x] 3.4 `OWNER` `BLOCKED: 3.1` Capture screenshots of a browser window in light and dark mode, with `kTonalSpot` and with `kNeutral`, on the Linux desktop image or the host desktop. The owner chooses the variant (open question 4). Record the choice and the date in design.md, and change the default if it is neutral. Verify that the 3.1 and 3.3 tests still pass after any change.

  Owner's answer, 2026-12-10: "Neutral grey, indigo accents". The variant stays tonal spot (no default changes here). The frame greys come from `add-vietbrowser-frame`, which reruns the 3.1 and 3.3 tests and marks this task done when they pass (its task 3.3).

  Done 2026-12-10 by `add-vietbrowser-frame` task 3.3, citing the owner's answer above: the 9 `appearance_browsertest.cc` tests passed 3 times in a row with the frame greys in place (record in `docs/architecture/fork-gates.md`).

## 4. Server pages

- [x] 4.1 `BLOCKED: 1.3` Restyle the security server's pages (D6):
  - `brand.py` generates `services/security-server/vbsecurity/static/`: the hashed stylesheet with its dark block and VietBrowser's departures, 9 font files, the logo and the OFL text;
  - add the `/assets/` route, limited to the manifest's files, with immutable caching;
  - tighten the CSP;
  - move any inline `style=` into the stylesheet;
  - use the top bar, Card, Message, TextField and Button markup.

  List the departures (field borders, focus outline, dark-mode links) in `design/vietsoft/SOURCE.md` under "Reported to the pack's owner".

  Verify with tests in `services/security-server/tests/test_vbsecurity.py`:
  - `page-resources-from-vietbrowsers-own-server#strict-content-policy`: the exact CSP header, and no inline style or script in any page;
  - the `/assets/` allowlist, content types and cache headers;
  - `accessible-vietbrowser-pages#form-field-boundary`, plus every text pair the stylesheet uses, computed from `tokens.json` in light and dark.
- [x] 4.2 `BLOCKED: 4.1, 2.1` Add a DevTools page check for the built browser against the server in test mode. Reuse the pipe harness from `security_test.py`, in `fork/scripts/page_style_check.py`, with unit tests in `fork/scripts/tests/`. Verify on Linux:
  - `vietsoft-style-on-vietbrowsers-own-pages#help-page-in-vietnamese`: `document.fonts.check` for "ặữĐ" in Be Vietnam Pro, and the body's computed font;
  - `#dark-mode`: emulated dark mode, and computed colours that equal the dark tokens;
  - `page-resources-from-vietbrowsers-own-server#no-request-to-another-host`;
  - `accessible-vietbrowser-pages#keyboard-focus`: a computed 3 px outline after Tab;
  - no CSP violation in the console.

  Record the results, labelled as test-mode server, and the times.

## 5. Integration

- [x] 5.1 `BLOCKED: 2.1, 3.3, 4.2` Run, on Linux:
  - all `fork/scripts` tests;
  - the server tests;
  - `apply.py --check`;
  - `verify.py brand` and `verify.py strings`;
  - the full `vietbrowser_browser_tests` suite.

  Record a fork-gates entry for this change with every result and time, the patch footprint (unchanged: no new Chromium patch), and the deferred checks (2.2). Verify that nothing failed or was skipped without a recorded reason.

## Workflow follow-up

- Send the departures listed in `design/vietsoft/SOURCE.md` to the pack's owner, so that the store's `base.html` can fix the field border and focus outline too.
- Archive the change after review, once 2.2 has run on Windows and macOS or the owner accepts it as deferred.

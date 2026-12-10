# Design

## Context

See proposal.md for why this change exists and what it covers. Requirements are in `specs/visual-identity/spec.md`. This section lists only the facts that shape the approach.

**The VietSoft pack (`VietSoft/`, untracked)**
- `tokens.css` and `tokens.json`: 40 colour tokens, each with a light and a dark value. Dark mode is switched by `data-theme` on `<html>`; there is no `prefers-color-scheme` rule.
- `components/bundle.css`: about 1,000 lines copied from the store's `base.html`.
- `fonts/`: Be Vietnam Pro in 4 weights × 3 subsets (`vietnamese`, `latin-ext`, `latin`), as woff2 only. The licence is SIL OFL 1.1 with no Reserved Font Name.
- `assets/Apps/VietBrowser.svg`: 64×64, corner radius 14, a #C94518 square with a white globe and a #FFD68A cursor. The pack says to use it unchanged.
- 23 line icons and `assets/Logos/vietsoft-mark.svg`.
- The pack records its origin (store repository, `services/feco-server/templates/base.html`, branch `dev`, commit `a28296b`, 2026-12-09). It says the PNG, ICO and ICNS exports exist in that repository, but they are not in the pack.

**Known weak spots in the pack**
- The text-field border is 1.32:1 in light mode and 1.45:1 in dark, below WCAG's 3:1 for control boundaries.
- Text fields replace the focus outline with a 25% tinted glow.
- `vs-primary-strong` on a dark card is 3.36:1, so the pack switches links to `vs-secondary` in dark mode.

**Branding in the fork today**
- `fork/scripts/make_placeholder_icons.py` (Pillow) draws a teal "V" into 42 icon files under `fork/branding/overrides/` (the 43rd file there is the `BRANDING` text file). `apply.py` copies them into the checkout's `vietbrowser` theme folders.
- The macOS compiled files `app.icns`, `Assets.car` and `AppIcon.icon` are still Chromium's, because they need Apple's tools.

**Chromium's theme code (156.0.8078.149)**
- `prefs::kUserColor` is registered with the default `SK_ColorTRANSPARENT`, meaning no colour. `ThemeService::GetUserColor()` returns any other value as the browser colour.
- Reset (`UseDefaultTheme` → `ClearThemePrefs`) clears the pref, which returns it to its default.
- A policy colour (`themes::kPolicyThemeColor`) is checked before the user colour.
- On Linux, `prefs::kSystemTheme` defaults to the desktop's theme: GTK on GNOME and Cinnamon. The GTK theme replaces the user colour.

**Hooks and server**
- Patch 0008 already calls `vietbrowser::OverrideProfilePrefDefaults(registry)` after every service has registered its prefs.
- The security server (`services/security-server/vbsecurity/pages.py`) renders the help, report and "report received" pages:
  - its stylesheet is inline, allowed by `style-src 'unsafe-inline'`;
  - its CSP allows no fonts;
  - it is a test-mode server; production hosting is decision s5.

**Host tools**
- No SVG renderer is installed (no rsvg, Inkscape or cairosvg), and there is no sudo.
- libcairo 2 is present, and cairosvg is available from PyPI.
- Pillow 9.0.1 is installed. It cannot read woff2 or SVG.

## Goals / Non-Goals

**Goals:**
- One generator produces every brand file from `design/vietsoft/`, and a fast check proves the committed files still match the source.
- The default colour needs no new Chromium patch.
- The changes to the server pages also tighten their CSP.
- Every place where VietBrowser departs from the pack is written down and reported back to the pack's owner.

**Non-Goals:**
- Reproducing the pack's exact hex values in the browser's own frame and menus. Chromium derives those from the seed colour with its Material colour pipeline, and the spec asks only that they derive from #4338CA and stay readable.
- Restyling any of Chromium's WebUI pages. The new-tab page changes only through the colour it already takes from the theme.
- A light/dark toggle on the server pages: they follow the system setting.
- Editing the pack. Changes to it arrive as a new drop of the whole pack.

## Decisions

### D1. The design source lives in `design/vietsoft/`, vendored as delivered

- **Move:** move `VietSoft/` to `design/vietsoft/` unchanged, without the `.DS_Store` files.
- **`SOURCE.md`:** add a file next to it that records:
  - the origin given in the pack's README;
  - the date VietBrowser received the pack (2026-12-10);
  - who delivered it.
- **Licences:**
  - the OFL text is already in `licenses/`;
  - add Lucide's ISC licence as `licenses/ISC-lucide.txt`. [A: the line icons come from Lucide, as the pack's README says ("kiểu Lucide, giấy phép ISC"); the designer confirms.] No line icon ships in this change, but the notice belongs with the files.
- **Updates:** nobody edits files under `design/vietsoft/`. A newer pack replaces the folder, and the generator runs again.
- **Alternatives considered:**
  - Keep the pack in the untracked `VietSoft/` folder. Rejected: builds and checks would depend on a folder git does not track.
  - Copy only the files we use. Rejected: the next drop could not then be compared with the last one.

### D2. One generator, `fork/scripts/brand.py`, with `generate` and `check`

`brand.py` replaces `make_placeholder_icons.py` and writes three groups of files from `design/vietsoft/`:

1. The branding overrides: the same 42 icon paths the placeholder script writes (D3).
2. The default colour constant: `fork/src/vietbrowser/browser/appearance/vietsoft_colors.h`, from `tokens.json` (`--vs-primary-strong`, light value) (D4).
3. The server's static files under `services/security-server/vbsecurity/static/` (D6): the stylesheet, the fonts, the logo and the OFL text.

**The manifest, `fork/branding/generated.json`**
- It records, for every output, its SHA-256 and the SHA-256 of each source file it was made from.
- `brand.py check` reads only the manifest and the files. It fails, naming the file, when:
  - a source file changed since generation ("out of date: regenerate");
  - an output was edited by hand ("differs from generated");
  - an output is missing;
  - an override still matches the placeholder's known hash.
- It runs in under a second and needs no renderer.
- `verify.py brand` runs it, then compares every generated icon with its copy in the Chromium checkout, and the one icon the build copies into its output folder (`product_logo_48.png`) with the generated file (D7). The Linux installer reads the other sizes from the checkout's theme folder.

**Reproducibility**
- `brand.py generate` on the same host and with the pinned tool versions gives byte-identical files, which is the spec's "regenerating changes nothing".
- Across hosts, a different libcairo could anti-alias slightly differently. That is why the check compares recorded hashes and does not re-render.

**Tools**
- The pinned versions are in `fork/scripts/requirements-brand.txt`: cairosvg, fontTools and brotli. They are installed in a virtual environment and used at development time only. The outputs are committed, so builds need none of them.
- Pillow is already a dependency.

**Alternatives considered:**
- Render with the built browser's headless screenshot. Rejected: it is slow, it needs a built browser to brand that browser, and screenshots add colour-management steps.
- Redraw the logo in Pillow, as the placeholder does. Rejected: the pack forbids redrawing.

### D3. Icon outputs

**PNG sizes**
- Each size is rendered from the SVG directly, not scaled down from a large image, so small sizes stay as sharp as cairo can make them.
- The artwork is used unchanged at every size. At 16 px the cursor is barely visible (checked 2026-12-10 by rendering at 16, 24, 32 and 48 px). A simplified 16 px drawing is used only if the designer supplies one (open question 2).

**Designer exports**
- If the designer supplies PNG, ICO or ICNS exports, they go under `design/vietsoft/assets/Apps/VietBrowser/`.
- The generator uses a supplied file wherever one exists at the needed size, and renders the rest.

**Windows `.ico`**
- Sizes 16, 20, 24, 32, 40, 48, 64 and 256, each rendered separately. Below 256 px they are 32-bit bitmaps, and the 256 image is stored as PNG, as in Chromium's own `.ico` files.
- `brand.py` writes the ICO container itself (a header, directory entries and image data). Pillow 9's ICO writer resamples one image instead of taking separately rendered sizes.
- The document and PDF icons (`chromium_doc.ico`, `chromium_pdf.ico`) use the app icon until the designer supplies document variants. [A]

**Windows tiles**
- `Logo.png` and `SmallLogo.png` place the icon centred, covering the same share of the tile as Chromium's tiles do (220 of 600 and 118 of 176 pixels, measured 2026-12-10).

**macOS asset-catalog PNGs**
- From 64 px up, the artwork is placed at 824/1024 of the canvas, centred, following Apple's app-icon grid, with no added shadow. [A: margins only; the designer may supply a version with shadow.]
- Smaller sizes use more of the canvas, as Chromium's own macOS icons do (measured 2026-12-10): all of 16 px, and 30 of 32 px.
- The compiled `app.icns`, `Assets.car` and `AppIcon.icon` stay Chromium's until the macOS build machine (0.4(a)). `fork/branding/README.md` keeps listing them as Chromium's.

**`product_logo_22_mono.png`**
- This is Linux's status-tray icon (`IDR_STATUS_TRAY_ICON`), which is dark grey in Chromium.
- It is a mechanical recolouring, not a new drawing. The background square becomes one dark colour (`vs-heading`, #1D1D1F). The globe and cursor are cut out in proportion to how much lighter than the background they are, so the white globe is fully cut out and the gold cursor mostly. [A]

**Logo-and-name images (`product_logo_name_22`, normal and white, at 100% and 200%)**
- The icon followed by "VietBrowser" in Be Vietnam Pro 700, as the pack's Logos notes say: there is no separate wordmark, and the name is set in that font.
- The text is #1D1D1F (`vs-heading`, light), or white for the white variant.
- fontTools decompresses the `latin` 700 woff2 to TTF in a temporary folder, for Pillow.

**`product_logo.svg` and `product_logo_animation.svg`**
- Both are copies of `VietBrowser.svg`; there is no animation.

**Vector icons (`product.icon`, `product_refresh.icon`)**
- These are Chromium's vector-icon format, used in infobars and permission prompts.
- A small converter in `brand.py` translates the primitives the artwork uses into Chromium's commands, with each path's own colour:
  - a rounded rectangle;
  - a circle and an ellipse;
  - stroked lines;
  - a filled and stroked polygon.
- Any other SVG element is refused, so a new artwork with other shapes fails loudly instead of drawing wrong.

### D4. Default colour through the profile-pref hook

**Where the code goes**
- A new overlay module, `fork/src/vietbrowser/browser/appearance/`, provides `OverrideAppearancePrefDefaults(registry)`.
- `OverrideProfilePrefDefaults` in `google_services.cc` calls it, with a comment that it is not a Google-services default.
- No Chromium patch is needed.

**Defaults it sets**

| Pref | Default |
|---|---|
| `prefs::kUserColor` | `kVietSoftIndigo` (0xFF4338CA) from the generated `vietsoft_colors.h` |
| `prefs::kBrowserColorVariant` | `kTonalSpot`, the variant Chromium's own colour picker uses |
| `prefs::kSystemTheme` (Linux only) | `ui::SystemTheme::kDefault`, so a new profile on a GNOME desktop shows the indigo theme instead of GTK. Linux builds are development builds, so this matches what Windows and macOS testers see. The user can still choose GTK in the appearance settings |

**Why a pref default and not a user value**
- Reset clears the prefs and returns to these defaults, which is the spec's "Reset to default".
- A colour the user picks is a user value and persists.
- A policy colour is checked first by Chromium.
- `fork/src/vietbrowser/app/linux/initial_preferences` is not used: initial preferences write user values at first run, so reset would then return to Chromium's grey.

**Existing development profiles**
- Profiles that never chose a colour switch to indigo on update. This is acceptable for development builds.

**Alternatives considered:**
- Patch Chromium's colour mixers (`chrome/browser/ui/color/`) so the baseline palette uses the pack's exact hex values. Rejected: many patches in code that changes every release, and a fork-specific palette that Chromium's contrast tests don't cover.
- Bundle a theme extension. Rejected: it shows as an installed theme, reset removes it, and it disables the user-colour picker.

### D5. Contrast checks for the browser's colours

**The browser test**
- It opens a window in light mode and then in dark mode, using `ThemeService::SetBrowserColorScheme`.
- It reads the window's `ColorProvider` and computes the WCAG contrast ratio for a fixed list of pairs.
- The list is in the test, with each pair's minimum:

| Foreground | Background | Minimum |
|---|---|---|
| Toolbar text and icons | Toolbar | 4.5 / 3 |
| Active-tab text | Active tab | 4.5 |
| Inactive-tab text | Frame | 4.5 |
| Omnibox text | Omnibox background | 4.5 |
| Prominent-button text | Prominent-button background | 4.5 |
| Focus ring | Toolbar | 3 |
| Focus ring | Omnibox background | 3 |

- A failing pair is named with both colours and the ratio.

**Owner review**
- Screenshots of a browser window in light and dark mode, from the Linux desktop image (`desktop_image.py`) or the host desktop, go to the owner for review.
- This is a human review, recorded as such, not an automated pass. The tonal-spot versus neutral choice is settled there (open question 4).

### D6. VietSoft style on the server's pages

**Stylesheet: `static/page.<hash>.css`**
`brand.py` builds it from four parts:
- `tokens.css`, the light values as `:root`;
- a `@media (prefers-color-scheme: dark)` block generated from the dark column of `tokens.json`;
- the subset of `bundle.css` the pages use: base typography, Card, Button, Message, TextField, and a slim Topbar;
- page rules, which hold VietBrowser's departures from the pack:
  - text-field borders in `vs-muted-fg`: #626267 on #FFFFFF is 6.1:1 in light mode, and #A1A1A6 on #1C1C1E is 6.6:1 in dark (the generator computes and the tests check the exact ratios);
  - `:focus-visible { outline: 3px solid var(--vs-ring); outline-offset: 3px }` on every control, including text fields, instead of the pack's tinted glow;
  - links in dark mode use `vs-secondary`, as the pack itself does.

The departures are listed in `SOURCE.md` under "Reported to the pack's owner".

**Fonts**
- 400, 500 and 700 in the three subsets: 9 woff2 files, copied byte for byte.
- Each `@font-face` keeps its `unicode-range`, so a page loads only the subsets its text needs.
- 800 is not copied, because no page uses the display style.

**Logo and licence**
- `VietBrowser.svg` is copied as is, and shown at 32 px in the top bar beside "VietBrowser" in 700.
- The OFL text is served at `/assets/OFL-be-vietnam-pro.txt`.

**Serving**
- A `/assets/<name>` route serves only the files listed in the manifest, with the right content type. Any other name gets 404.
- Files are named by their content hash and sent with `Cache-Control: public, max-age=31536000, immutable`.

**CSP**

`default-src 'none'; style-src 'self'; font-src 'self'; img-src 'self'; form-action 'self'; base-uri 'none'; frame-ancestors 'none'`

- `unsafe-inline` goes. Any inline `style=` attributes in `pages.py` move into the stylesheet.

**Markup**
- `page()` wraps the content in the top bar and a Card, inside a 640 px `main`, which is the pack's form width.
- The help page's notices (today a `blockquote`) become a Message of the `wait` kind.
- The report form uses TextField and a primary Button.
- Text and languages are unchanged.

**Alternatives considered:**
- Keep the inline stylesheet and add `font-src 'self'`. Rejected: it keeps `unsafe-inline` and resends about 20 KB of CSS with every page.
- Load the fonts from Google Fonts. Rejected by the spec and by the pack itself (privacy and CSP).

### D7. How each scenario is verified

| Scenario | Check |
|---|---|
| Icon in the Linux build | A browser test compares the product-logo images the browser loads (16 and 32 px at 100% and 200%) with the generated files, read from the source tree through `data`, as `AboutPageTest` already does. `verify.py brand` compares every generated icon with its copy in the checkout, where the build and the Linux installer read it, and the build output's `product_logo_48.png` with the generated Linux icon |
| Placeholder left in a build; Design source changed without regenerating | `brand.py check` unit tests with a planted placeholder file, a changed source hash and a hand-edited output; `verify.py brand` on the real checkout |
| Artwork unchanged | A unit test renders the SVG at 256 px and compares it with the generated 256 px PNG pixel by pixel; for the macOS images, the inner 824/1024 area |
| Icon on Windows and macOS | Native checks on the development packages, `DEFERRED: 0.4(a)` |
| Default colour scenarios | Browser tests: a new profile in light and dark mode; a colour the user picks surviving a restart (a `PRE_` test); grey theme; reset; a theme-colour policy through the policy test provider |
| Contrast check | The D5 browser test |
| Pages: font, diacritics, dark mode, no other host, keyboard focus | A DevTools check on the built browser, reusing the pipe-driven harness from `security_test.py`. It opens the help and report pages from the test server and records every request's host. It evaluates `document.fonts.check('16px "Be Vietnam Pro"', 'ặữĐ')` and the computed font of the body. It emulates dark mode (`Emulation.setEmulatedMedia`) and reads computed colours. It tabs to the button and reads its computed outline |
| Strict content policy; form-field boundary | Server unit tests: the exact CSP header, no inline style or script in any page, `/assets` allowlist and content types, and contrast ratios of the page's colour pairs computed from `tokens.json` in light and dark |
| Regenerating changes nothing | `brand.py generate` twice on the generating host, then `git status` shows no change |
| Origin and licences recorded | `brand.py check` fails if `SOURCE.md` or either licence file is missing |

## Risks / Trade-offs

- [Chromium's tonal palette from #4338CA may look more lavender than VietSoft's neutral grey surfaces] → owner screenshot review (D5); switching the variant to `kNeutral` is a one-line change that keeps the spec.
- [Code that treats "a user colour is set" as "the user customized the theme"] → found by reading the code (task 3.2, 2026-12-10), and asserted by `AppearanceTest.PickersDefaultSwatchChoosesChromiums` and `ResetReturnsToIndigo`:
  - Customize Chrome's colour picker, "Default colour" swatch: `ThemeColorPickerHandler::SetDefaultColor` calls `ThemeService::SetUserColor(std::nullopt)`, which writes an explicit transparent `kUserColor`. The user then gets Chromium's own baseline colours, not indigo. This is kept: the user chose Chromium's colours, which the spec allows.
  - Customize Chrome's reset button (`CustomizeChromePageHandler::SetDefaultColor`) and the settings page's "Reset to default" (`AppearanceHandler`, `useDefaultTheme`) both call `ThemeService::UseDefaultTheme`. That clears the theme prefs, so the browser returns to indigo.
  - Side effect: on a new profile, the picker marks the custom-colour swatch as selected, not "Default". `ThemeColorPickerHandler::UpdateTheme` treats any user colour as a chosen one, and indigo is not in Chromium's colour list. This is cosmetic; changing it needs a Chromium patch (open question 5).
- [GNOME testers lose the GTK look by default] → they can pick GTK in the appearance settings; Linux builds are development builds only.
- [The cursor is lost at 16 px in tabs and taskbars] → open question 2. The globe and the orange square still identify the app.
- [cairo versions anti-alias differently, so regenerating on another host changes bytes] → the check compares recorded hashes; the generating host and tool versions are recorded in `generated.json`.
- [Mechanical variants (the tray icon, macOS margins, the logo-and-name images) are close to "redrawing", which the pack forbids] → each is marked [A] and listed in `SOURCE.md` for the designer, who can supply replacements at the same paths.
- [The new server CSP blocks something the pages used inline] → server tests assert no inline styles or scripts remain, and the DevTools check reports CSP violations from the console.

## Migration Plan

1. Land `design/vietsoft/` and `brand.py`, and regenerate. The overrides change in place, and `apply.py` copies them as before. Rebuild.
2. The default colour reaches existing development profiles on their next start, if they never picked a colour.
3. Server pages switch with the next server start. Old cached pages had inline styles, so nothing stale breaks.
4. Rollback:
   - revert the commit and run `apply.py`, which restores the placeholder overrides and the old pages;
   - profiles keep any colour users chose, while profiles on the default return to Chromium's.

## Open Questions

1. Will the designer supply the PNG, ICO and ICNS exports from the source repository? Until then the generator renders from the SVG (D3). Supplied files drop in at the documented paths without changing the approach.
2. Should there be a simplified 16 px icon, without the cursor? Only the designer can draw one (the pack forbids redrawing). Without it, 16 px uses the full artwork.
3. Are the line icons from Lucide? This decides the wording of the ISC notice in `design/vietsoft/licenses/`. No icon ships in this change.
4. Tonal spot or neutral variant for the browser frame? This is settled by the owner's screenshot review, and either satisfies the spec. Screenshots for the review (2026-12-10, Linux development build, headless Ozone frame dumps with the GPU sandbox off and the renderer sandbox on, test-mode server pages): `review/browser-colour-variants.png`, and each window as `review/window-<variant>-<mode>.png`.
   - **Answered by the owner on 2026-12-10: "Neutral grey, indigo accents".** Neither variant as-is. The variant stays tonal spot, so buttons, dialogs and focus indicators keep the indigo palette. The window frame and tabs take VietSoft greys while the profile is on the default appearance. `add-vietbrowser-frame` builds this (its design D2), and the requirement "Default browser colour" is revised to match.
5. Should Customize Chrome's colour picker show "Default" as selected when the profile uses indigo, and should its "Default colour" swatch give indigo instead of Chromium's colours? Today it shows the custom-colour swatch as selected, and the swatch gives Chromium's colours (Risks). Either change needs a small Chromium patch to the picker handler.

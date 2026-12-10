# Proposal

## Why

VietBrowser's window still looks like Google Chrome. It has the same back, forward and reload icons, the same ⋮ menu, the same tab shape with its curved feet, and a frame tinted from the browser colour. The new-tab page is now VietBrowser's own (`add-new-tab-page`), but the frame around it is not.

On 2026-12-10 the owner asked for the back and reload buttons, the tab strip and the address bar to look "more modern, different compare with google". The owner's screenshot (`vietbrowser_screen.png`, copied to `openspec/changes/add-new-tab-page/review/owner-screenshot.png`) shows the target frame. A screenshot of another browser (Brave) was shared as a reference for the feel only. The owner said not to copy it, and nothing in this change comes from it.

The owner decided the following on 2026-12-10:
- **Look:** the frame in the owner's screenshot:
  - a grey tab strip with a white, rounded active tab;
  - a white toolbar with VietSoft line icons;
  - a pill-shaped address bar with the hint "Tìm kiếm hoặc nhập địa chỉ";
  - bookmark and download buttons, and a ≡ menu.
- **Depth:** icons, colours and shapes.
  - VietSoft icons replace Chromium's by file replacement.
  - Colours come from VietBrowser's own code.
  - A few small patches set the tab corners, heights, spacing and the address-bar hint.
  - Layout and behaviour stay Chromium's.
- **Colour:** a neutral grey frame with indigo accents. This answers open question 4 of `add-vietsoft-visual-identity`, which asked "tonal spot or neutral variant for the browser frame?". The answer is neither as-is: grey frame surfaces from the VietSoft tokens, and indigo for focus and accents.
- **Process:** plan first, then build after "apply it".
- **Still out:** the tracker-blocking chip ("Chặn theo dõi: Bật") and V-Eco stay out until those features exist. The owner decided this for `add-new-tab-page`.

## What Changes

- **VietSoft line icons in the toolbar and tab strip, as in the screenshot.** These icons are replaced:
  - back and forward: arrows with a shaft;
  - reload: a clockwise circular arrow;
  - stop: ×;
  - the app menu: ≡ instead of ⋮;
  - download: an arrow onto a line;
  - bookmarks: a ribbon;
  - the bookmark star inside the address bar;
  - the address bar's search icon;
  - new tab (+);
  - the tab close button (×).

  The style is the design pack's: 2 px strokes with round caps and joins, on a 24-unit grid, in the toolbar's icon colour. The pack's icons are used where it has them: `arrow`, `menu`, `download`, `search`. Where it has none, the missing icons are drawn in the same style: reload, ×, ribbon, star and plus. Back and forward flip in right-to-left languages.

  The files are generated from SVG and copied over Chromium's by the branding step, with no patch. Chromium also uses some of these files for the same symbol elsewhere: ⋮ in extension and tab-group menus, and the search icon in suggestions and find bars. Those places get the VietSoft icon too, so one symbol looks the same across the browser.
- **A neutral grey frame with indigo accents, in light and dark mode.** It applies while the profile uses VietBrowser's default appearance (`add-vietsoft-visual-identity`).
  - Light mode:
    - the tab strip is VietSoft muted grey (#EFEFF2);
    - the active tab and the toolbar are white;
    - the address bar is filled #F5F5F7;
    - icons and tab titles are #1D1D1F;
    - the address-bar hint is #626267.
  - Dark mode uses the VietSoft dark tokens.
  - Indigo (#4338CA, or #A5A4F7 in dark mode) marks keyboard focus, the focused address bar and the text selection.
  - Dialogs and buttons keep the indigo palette from `add-vietsoft-visual-identity`.
  - A colour or theme chosen by the user, a policy colour, the GTK theme, and high-contrast or forced colours all still win over VietBrowser's frame.
- **Tab shape.**
  - The active tab has rounded top corners (8 dip).
  - It sits flat on the toolbar, without Chrome's outward curves at the bottom.
  - Inactive tabs have no fill until hovered.
- **Address bar.**
  - It stays a pill. Chromium already rounds it fully, so it now gets VietSoft colours.
  - Its height is aligned with the toolbar buttons.
  - Its empty hint is "Tìm kiếm hoặc nhập địa chỉ" in Vietnamese and "Search or type an address" in English, with no search engine name. A keyword hint (such as a site search) still shows as before.
- **Toolbar buttons.**
  - A bookmarks button and a download button are shown by default, to the right of the address bar, as in the screenshot. Both are Chromium's pinnable toolbar actions:
    - the bookmarks button opens the bookmark list in the side panel;
    - the download button opens the downloads bubble.
  - Users can still unpin them.
  - The star inside the address bar still bookmarks the current page.
  - The menu button shows ≡.
- **Not in this change:**
  - the tracker chip and V-Eco;
  - a letter avatar like the screenshot's "L": it needs a Chromium patch, and sign-in is disabled (open question);
  - window-control buttons, which stay the platform's or Chromium's;
  - vertical tabs;
  - touch mode;
  - the side panel;
  - Customize Chrome's picker (open question 5 of `add-vietsoft-visual-identity`);
  - any copy of another browser's icons, layout or colours.

## Capabilities

### New Capabilities
- `browser-frame`: how VietBrowser's window frame looks. It covers:
  - the toolbar and tab-strip icons;
  - the frame's colours in light and dark mode, and what takes precedence over them;
  - the tab shape;
  - the address bar's shape, colours and hint;
  - which toolbar buttons are shown by default;
  - the frame's contrast;
  - the review against the owner's screenshot.

### Modified Capabilities
None formally: no capability has a main spec yet. This change affects one unarchived capability:
- `visual-identity` (in `add-vietsoft-visual-identity`), Requirement "Default browser colour". It says that "the window frame, tabs, buttons and focus indicators SHALL take their colours from" #4338CA. Under this change, the frame and tabs take VietSoft greys while the profile is on the default. Buttons and focus indicators keep indigo.

  The owner's decision changes that requirement, so the build step updates its text and scenarios in `add-vietsoft-visual-identity`. It also records the answer to open question 4 there, with the date. The rest of `visual-identity` stays as it is, including user choice, reset, policy precedence and readable colours.

## Impact

- **Overlay code** (`fork/src/vietbrowser/`):
  - a frame colour mixer in `browser/appearance/` that sets Chromium's frame, tab, toolbar and address-bar colour ids from the VietSoft tokens;
  - a default for the pinned toolbar actions (bookmarks and download) through the existing profile-pref hook (patch 0008);
  - the address-bar hint strings in `app/vietbrowser_ui_strings.grd`, with the Vietnamese translation.
- **Generator:**
  - `fork/scripts/brand.py` converts the icon SVGs into Chromium's `.icon` format;
  - `fork/branding/branding.json` lists the generated files under "copy", so they replace Chromium's files. Today "copy" is empty.
  - The SVG sources go in `fork/branding/icons/`, with their origin and licence.
- **Chromium patches:** small new patches, one per file, to Chromium files that no existing patch touches:
  - `chrome/browser/ui/color/chrome_color_mixers.cc`: call the overlay mixer;
  - `chrome/browser/ui/tabs/tab_style.cc`: the top corner radius;
  - `chrome/browser/ui/views/tabs/common/horizontal_tab_style_views.cc`: no bottom curves;
  - `chrome/browser/ui/layout_constants.cc`: heights and spacing;
  - `chrome/browser/ui/views/omnibox/omnibox_placeholder_util.cc`: the hint string.

  The footprint goes from 22 to about 25 patches. The exact count and lines go in fork-gates.md.
- **Tests:**
  - browser tests for the icons, the colours in both modes and the precedence rules, the tab and address-bar shape, the hint in both languages, the default buttons, and contrast;
  - the visual-identity colour tests (its tasks 3.1 and 3.3) are rerun and updated where the frame pairs change.
- **Review:** screenshots of the window in Vietnamese and English, in light and dark mode, next to the owner's screenshot.
- **Docs:**
  - the visual-identity spec, design and tasks (the colour decision);
  - fork-gates.md;
  - the roadmap and capability map rows for the browser's look.
- **Platforms:** built and tested on Linux. Windows and macOS checks wait for those machines (0.4(a)). No Windows or macOS readiness is claimed.

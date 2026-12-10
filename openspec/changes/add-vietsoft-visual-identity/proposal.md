# Proposal

## Why

VietBrowser still looks like a development build:
- its logo is the teal "V" placeholder that `fork/scripts/make_placeholder_icons.py` draws;
- its window colours are Chromium's grey and blue;
- the help and report pages its security server serves use plain system styling.

The owner now has the VietSoft design system (received 2026-12-10, in `VietSoft/`). It contains:
- the real VietBrowser app icon: a white globe and a gold cursor on #C94518;
- the family's indigo accent and its light and dark colour tokens;
- the Be Vietnam Pro font, with full Vietnamese diacritics;
- 23 line icons and the store's web components.

Applying it now gives testers of the coming Windows and macOS development packages (`add-windows-macos-dev-packages`) a browser that looks like the product. It also settles the look before VietBrowser's own new-tab page (roadmap item 21) is designed.

The owner chose the scope on 2026-12-10:
- a brand foundation only, with no new pages;
- VietSoft indigo as the browser's accent;
- Be Vietnam Pro only on pages VietBrowser draws itself.

## What Changes

- **The design source is kept in the repository.** The VietSoft pack moves from the untracked `VietSoft/` folder to `design/vietsoft/`, with:
  - where it came from (repository, commit and date);
  - its licences: the font's SIL OFL 1.1, and an ISC notice for the Lucide-style line icons.

  A check fails when the pack changes and the files generated from it are not regenerated.
- **The real app icon replaces the placeholder** everywhere the build uses one. That covers the Windows `.ico` files and tiles, the Linux icons, the macOS asset-catalog images, the in-browser logos (about page, infobars, permission prompts) and the logo-and-name image. The icons are generated from `VietBrowser.svg` without redrawing it; the logo-and-name image sets the name in Be Vietnam Pro 700, as the pack specifies.
- **VietSoft indigo becomes the browser's default colour.** A new profile uses #4338CA as its colour, in light and dark mode. Chromium derives the window frame, tabs, buttons and focus rings from it. The user can still choose another colour or Chromium's grey theme, and resetting to the default returns to indigo. An administrator's theme-colour policy still wins.
- **Pages VietBrowser draws use the VietSoft style.** The security server's help, report and "report received" pages get:
  - the VietSoft tokens and components;
  - Be Vietnam Pro, served by the server itself (never from Google Fonts);
  - light and dark modes that follow the system;
  - a stricter Content Security Policy that drops inline styles.

  Form fields get borders with at least 3:1 contrast. That departs from the pack, whose input border is 1.32:1 and below WCAG's 3:1 minimum for form controls.
- **Not in this change:**
  - Chromium's toolbar icons, menus and settings pages, which keep Chromium's icons and the system font;
  - a VietBrowser new-tab page (roadmap item 21) or welcome page;
  - installer and disk-image artwork (roadmap item 9);
  - showing the VietSoft name or mark in the browser: the publisher name is still decision 0.4(b), and the pack says to state only what is confirmed;
  - the macOS compiled icon files (`app.icns`, `Assets.car`, `AppIcon.icon`), which need Apple's tools and wait for the macOS build machine (0.4(a)).

## Capabilities

### New Capabilities
- `visual-identity`: how VietBrowser looks. It covers:
  - the application icon on each platform;
  - the default browser colour and its contrast in light and dark mode;
  - the style of the pages VietBrowser draws itself;
  - the design source the generated assets come from, kept in the repository.

  The product name, about page and separate application identity stay in `browser-identity` (change `establish-chromium-fork`).

### Modified Capabilities
None. No capability has a main spec yet: `browser-identity` is still inside the unarchived `establish-chromium-fork` change, and this change does not alter its requirements.

## Impact

- **Repository:**
  - new `design/vietsoft/` (moved from `VietSoft/`, without the `.DS_Store` files);
  - `fork/scripts/brand.py` replaces `make_placeholder_icons.py`;
  - regenerated files under `fork/branding/overrides/`;
  - `fork/branding/README.md`: the placeholder row goes, and the macOS files stay listed as Chromium's.
- **Browser code:** the default colour is set through the existing profile-pref hook from patch 0008 (`vietbrowser::OverrideProfilePrefDefaults`), so no new Chromium patch is needed. There are new browser tests for the icon resources and the default colour.
- **Security server:**
  - `services/security-server/vbsecurity/pages.py` (templates and CSP);
  - a static route for the stylesheet, fonts and logo;
  - tests in `tests/test_vbsecurity.py`.
- **Verification:** `fork/scripts/verify.py` gains a `brand` check that the committed icons match the design source.
- **Dependencies:** cairosvg, pinned, to render the SVG at development time only. The generated files are committed, so builds don't need it. The host already has libcairo; Pillow is already used.
- **Platforms:** checked on Linux. The Windows and macOS icon and colour checks are deferred to native machines (0.4(a)).
- **Owner and designer inputs** (open, with working assumptions in design.md):
  - the designer's own PNG, ICO and ICNS exports, which the pack says exist in its source repository;
  - whether to make a simplified 16 px icon: at 16 px the cursor is barely visible;
  - confirmation that the line icons come from Lucide.

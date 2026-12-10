# Design

## Context

See proposal.md (Why) for the owner's decisions and specs/browser-frame/spec.md for the requirements. This section records what the Chromium 156.0.8078.149 checkout does today, read on 2026-12-10, because the approach depends on it.

**Icons**
- Toolbar and tab-strip icons are `.icon` files compiled into `gfx::VectorIcon` constants.
- `features::IsRoundedIconsEnabled()` is off by default (`kRoundedIcons` and `kDesktopGlowUp` are both disabled). So the buttons draw the `*_old` variants.
- Each file and every non-test file that uses it:

| Button | Chromium file | Also used by |
|---|---|---|
| Back | `components/vector_icons/back_arrow_chrome_refresh_old.icon` | macOS touch bar |
| Forward | `components/vector_icons/forward_arrow_chrome_refresh_old.icon` | touch bar, toolbar customization, overflow menu |
| Reload | `components/vector_icons/reload_chrome_refresh_old.icon` | touch bar |
| Stop | `chrome/app/vector_icons/navigate_stop_chrome_refresh_old.icon` | touch bar |
| App menu (⋮) | `chrome/app/vector_icons/browser_tools_chrome_refresh_old.icon` | ⋮ buttons in extension menus, tab-group header, toasts, autofill popup, anchored messages |
| Download | `chrome/app/vector_icons/download_toolbar_button_chrome_refresh_old.icon` | the download action, icon table |
| Bookmarks (side panel) | `chrome/app/vector_icons/bookmarks_side_panel_refresh_old.icon` | bookmark menu, icon table |
| Star | `components/omnibox/browser/vector_icons/star_chrome_refresh_old.icon` | touch bar, icon table |
| Star, active | `components/omnibox/browser/vector_icons/star_active_chrome_refresh_old.icon` | touch bar, searchbox |
| Search | `components/vector_icons/search_chrome_refresh_old.icon` | 15 files: suggestions, find and menu search bars, lens, context menu |
| New tab (+) | `components/vector_icons/add_old.icon` | 3 other files |
| Tab close (×) | `chrome/app/vector_icons/close_tab_chrome_refresh_old.icon` | split-view mini toolbar |

- The `.icon` format supports `STROKE <width>`, with a round cap by default. It also has `MOVE_TO`, `LINE_TO`, `H_LINE_TO`, `V_LINE_TO`, `CUBIC_TO`, `ARC_TO` (absolute and relative), `CIRCLE`, `ROUND_RECT`, `CLOSE`, `CANVAS_DIMENSIONS` and `FLIPS_IN_RTL`. The design pack's icons (2 px stroke, round caps, 24×24) map onto it without loss.

**The branding step**
- `apply.py` already has a "copy" step: every `fork/branding/<source>` listed under "copy" in `branding.json` replaces the Chromium file it names.
- The step refuses a file that a patch also changes.
- `rebase.py` treats copied files as VietBrowser's.
- "copy" is empty today.

**Colours**
- `AddChromeColorMixers` (`chrome/browser/ui/color/chrome_color_mixers.cc`) adds, in order:
  1. Chromium's mixers, then the Material mixers;
  2. `AddNativeChromeColorMixer`;
  3. the custom-theme and app mixers.
- `add-vietsoft-visual-identity` sets these pref defaults through the profile-pref hook (patch 0008):
  - `prefs::kUserColor` = #4338CA;
  - `prefs::kBrowserColorVariant` = tonal spot;
  - on Linux, `prefs::kSystemTheme` = default.
- The frame therefore uses Chromium's tonal palette derived from indigo, which has a lavender tint.
- Every colour id this design sets exists in this version: `kColorFrameActive`, `kColorTabBackgroundActiveFrameActive`, `kColorToolbar`, `kColorLocationBarBackground`, `kColorOmniboxTextDimmed`, `kColorFocusableBorderFocused`, and the others in D2.

**Shapes**
- The address bar is already a pill. `LocationBarView::ComputeBorderRadius` uses `views::Emphasis::kMaximum`, which gives half the height.
- `kLocationBarHeight` and `kToolbarButtonHeight` are both 34 dip.
- `TabStyle::GetTopCornerRadius()` returns 10. `GetBottomCornerRadius()` returns 12, which draws the outward curves and also sets the tab overlap (`GetTabOverlap`).
- `HorizontalTabStyleViews::GetPath` draws the curves from `extension_corner_radius`. It already sets that radius to 0 in some cases.
- `kTabHeight` is 34 + `kTabstripToolbarOverlap` (1).

**Hint**
- `omnibox::ComputePlaceholderText` (`chrome/browser/ui/views/omnibox/omnibox_placeholder_util.cc`) builds the hint from `IDS_OMNIBOX_PLACEHOLDER_TEXT`, "Search $1 or type a URL", with the engine's short name.
- `IDS_OMNIBOX_EMPTY_HINT` exists only for iOS, Android and VR.

**Buttons**
- The default `prefs::kPinnedActions` list is registered in `chrome/browser/ui/toolbar/toolbar_pref_names.cc`.
- `kActionShowDownloads` and `kActionSidePanelShowBookmarks` are both pinnable actions.

**Patches**
- No existing patch touches any of these files: `chrome_color_mixers.cc`, `chrome/browser/ui/color/BUILD.gn`, `tab_style.cc`, `horizontal_tab_style_views.cc`, `layout_constants.cc`, `omnibox_placeholder_util.cc`, `chrome/browser/ui/views/omnibox/BUILD.gn`.
- So the rule "no file is changed by more than one patch" holds.

**The owner's screenshot**, measured at 2×, in dip:
- tab strip #EFEFF2;
- active tab: white, top corners about 8 dip, about 28.5 dip tall, with no outward curve at the bottom;
- toolbar: white, 45 dip tall, with a 1 px #E0E0E5 line under it and none between the tab strip and the toolbar;
- address bar: #F5F5F7, with a #E0E0E5 edge, about 32.5 dip tall, and a #626267 search icon;
- back and reload icons #1D1D1F, the disabled forward icon #A1A1A6;
- avatar: an #ECECFA rounded square with an indigo "L".

## Goals / Non-Goals

**Goals:**
- Change only how things look: icons, colours and shapes.
  - Chromium's layout, behaviour, accessibility names and keyboard handling stay as they are.
  - So do the theme machinery and its precedence rules.
- Keep the patch footprint small: three new patches, each changing a few lines.
- Make every visual decision checkable by a test or by `verify.py`.

**Non-Goals:**
- Pixel-matching the screenshot. It is a mockup. The review lists the differences rather than tuning spacing blindly.
- The touch-mode, vertical-tab and rounded-icon (`kRoundedIcons`) variants.
- Window controls, the avatar and the side panel.
- The Customize Chrome colour picker.

## Decisions

### D1. Icons: SVG sources, generated `.icon` files, copied over Chromium's

**Sources:** `fork/branding/icons/`
- One SVG per icon.
- A `manifest.json` gives, for each icon:
  - its source: a pack file in `design/vietsoft/assets/Icons/`, or an SVG drawn for VietBrowser;
  - a transform, `none` or `mirror`;
  - the Chromium file it replaces;
  - whether it flips in right-to-left languages;
  - its origin and licence.

| Icon | Source | Transform | RTL flip |
|---|---|---|---|
| Back | pack `arrow` | mirror | yes |
| Forward | pack `arrow` | none | yes |
| Reload | drawn: a clockwise arc of about 300° with an arrowhead at the top right | none | no |
| Stop | drawn: × | none | no |
| App menu | pack `menu` | none | no |
| Download | pack `download` | none | no |
| Bookmarks | drawn: a ribbon | none | no |
| Star | drawn: a five-point star outline | none | no |
| Star, active | drawn: the same star, filled | none | no |
| Search | pack `search` | none | no |
| New tab | drawn: + | none | no |
| Tab close | drawn: × | none | no |

- The drawn icons are simple geometric shapes, made from coordinates on the pack's 24-unit grid with its stroke and caps.
- They are VietBrowser's own work, so they bring no third-party licence. The pack's own licence notice (open question 3 of `add-vietsoft-visual-identity`) covers the pack icons.
- Nothing is taken from another browser.

**Generator:** `brand.py icons`, also run by `brand.py generate`.
- It parses the SVG elements the sources use: `path` (all commands, absolute and relative), `line`, `polyline`, `circle` and `rect`. It writes:

  ```
  CANVAS_DIMENSIONS, 24,
  STROKE, 2,
  ... path commands ...
  ```

- It adds `FLIPS_IN_RTL` where the manifest asks for it.
- It adds a header comment naming the source and the licence. A filled icon (active star) omits `STROKE`.
- Output is deterministic.
- `generated.json` tracks every output, so `brand.py check` and `verify.py brand` fail on any difference.
- A source without an origin or licence fails the generator.

**Outputs:**
- `fork/branding/frame-icons/<chromium path>`, listed under "copy" in `branding.json`, so `apply.py` replaces the Chromium file.
- The same icons under VietBrowser's own names, in `fork/src/vietbrowser/browser/frame/icons/`, compiled by an overlay `aggregate_vector_icons` target. The browser tests use them as the expected images.

**Why file replacement rather than patching each button to use a VietBrowser icon:**
- It needs no patch, and a rebase cannot conflict with it.
- It keeps one symbol consistent everywhere Chromium uses that file, for example ⋮ in the extension menus.
- Its cost is that every listed user of a file changes (Context table). Each of those uses means the same symbol, so the change is intended.

**Stroke width:** the pack's geometry as-is, 2 units on a 24-unit canvas. Chromium scales it to the button's 20 dip icon size, which draws 1.67 dip lines.
- The screenshot's icons appear to be the same size relative to the buttons.
- A heavier stroke is a one-number change in the manifest if the review asks for it.

### D2. Colours: an overlay colour mixer, called after the native mixer

**The mixer:** `vietbrowser::AddFrameColorMixer(ui::ColorProvider*, const ui::ColorProviderKey&)` in `fork/src/vietbrowser/browser/appearance/frame_colors.cc`.

**Where it is called:** one line in `AddChromeColorMixers`, right after `AddNativeChromeColorMixer` and before the custom-theme mixers. The patch also adds the dependency to `chrome/browser/ui/color/BUILD.gn`.
- An installed theme's mixers run after ours, so they still win.
- The overlay target depends only on `//ui/color`, `//skia` and the Chromium colour-id headers, not on the mixers. That keeps the dependency graph acyclic; `gn check` confirms it.

**When it applies:** the mixer adds nothing unless the key describes VietBrowser's default appearance:
- no custom theme;
- `user_color` is #4338CA;
- the user-colour source is the accent, not grayscale;
- the scheme variant is tonal spot;
- the system theme is the default (not GTK or Qt);
- forced colours are off;
- the contrast mode is normal.

The exact field names are confirmed while building it. Any change the user makes leaves this state and gives Chromium's own colours:
- another colour;
- the grey theme;
- a theme;
- GTK;
- Customize Chrome's "Default colour", which writes transparent (`add-vietsoft-visual-identity` 3.2).

Resetting to the default returns to it.

**The colours** (light / dark). Values come from `design/vietsoft/tokens.css`.

| Colour ids | Light | Dark | Token |
|---|---|---|---|
| `kColorFrameActive`, `kColorFrameInactive` | #EFEFF2 | #000000 | muted / dark bg |
| `kColorTabBackgroundInactive{,Hover}Frame{Active,Inactive}`: inactive same as frame, hover | #EFEFF2, hover #E0E0E5 | #000000, hover #2C2C2E | muted, border / dark muted |
| `kColorTabBackgroundActiveFrame{Active,Inactive}`, `kColorToolbar` | #FFFFFF | #1C1C1E | card |
| `kColorTabForeground{Active,Inactive}Frame{Active,Inactive}`, `kColorToolbarButtonIcon{,Hovered,Pressed}`, `kColorOmniboxText`, `kColorNewTabButtonForegroundFrame{Active,Inactive}`, the tab-strip control button icons | #1D1D1F | #F5F5F7 | heading |
| `kColorToolbarButtonIconInactive` (disabled) | #1D1D1F at 38% opacity | #F5F5F7 at 38% opacity | (the screenshot's #A1A1A6 within a few levels) |
| `kColorLocationBarBackground`, hovered | #F5F5F7, hover #EFEFF2 | #2C2C2E, hover #38383A | bg, muted / dark muted, border |
| `kColorLocationBarBorder` | #E0E0E5 | #38383A | border |
| `kColorOmniboxTextDimmed` (hint), the address bar's leading search icon | #626267 | #A1A1A6 | muted-fg |
| `kColorFocusableBorderFocused`, the address bar's focus outline | #4338CA | #A5A4F7 | ring |
| `kColorOmniboxSelectionBackground` | #DCDAF7 | #3F3D9E | indigo tints (12.35:1 and 8.13:1 with the text) |
| `kColorToolbarTopSeparatorFrame{Active,Inactive}` | the toolbar colour (no line) | the toolbar colour | |
| `kColorToolbarContentAreaSeparator` | #E0E0E5 | #38383A | border |
| `kColorTabDividerFrame{Active,Inactive}` | #E0E0E5 | #38383A | border |

- The address bar's focus outline and leading icon are drawn from ids that are found and confirmed while building (the location bar's focus ring and the omnibox icon colour). Each goes into this table with its value.
- Dialogs, prominent buttons, toggles and links are not listed. They keep the indigo tonal palette from `add-vietsoft-visual-identity`, which is the "indigo accents" part outside the frame.

**Contrast:** every text, icon and focus pair meets AA (computed 2026-12-10):

| Pair | Light | Dark |
|---|---|---|
| Tab title on the active tab | 16.83 | 15.63 |
| Tab title on the strip | 14.67 | 19.29 |
| Toolbar icon | 16.83 | 15.63 |
| Hint and search icon on the address bar | 5.57 | 5.42 |
| Address text | 15.46 | 12.80 |
| Focus ring on the toolbar | 7.90 | 7.50 |
| Focus ring on the strip | 6.89 | 9.25 |

The address bar's fill and edge against the toolbar are 1.09:1 and 1.32:1 in light mode, and 1.22:1 and 1.45:1 in dark mode (see Risks).

**Why a mixer rather than other routes:**
- Chromium's `kNeutral` variant was rejected. It gives a lavender-tinted grey, not VietSoft's greys (`add-vietsoft-visual-identity` review capture `window-neutral-light.png`). It also turns the accents grey.
- A built-in theme was rejected. It would show as "a theme is installed" in settings, block the user's colour choices, and need extension-theme packaging.
- Appending an initializer in `chrome_browser_main.cc` was rejected. It runs after the custom-theme mixers, so it would have to re-check every theme case itself.

### D3. Tab shape and height: two tab patches and one layout constant

- **Top corners:** `chrome/browser/ui/tabs/tab_style.cc`. `GetTopCornerRadius()` returns 8.
- **No outward curves:** `chrome/browser/ui/views/tabs/common/horizontal_tab_style_views.cc`.
  - `GetPath` sets `extension_corner_radius` to 0 for the paths that are drawn: fill, active tab, border and highlight.
  - The hit-test path and `GetBottomCornerRadius()` stay as they are, so tab widths, overlap and drag behaviour do not change.
  - The visible tab body becomes 12 dip narrower on each side than its slot. The captures show the resulting gap between tabs.
- **Height:** `chrome/browser/ui/layout_constants.cc`. `kTabHeight` changes from 34 to 30 (+1 overlap), matching the screenshot's 28.5 dip within 2 dip. `kTabStripHeight` follows from it.
  - Toolbar and address-bar heights stay at 34: the address bar already matches the buttons, and the screenshot's toolbar (45 dip) matches Chromium's within a dip.
  - Spacing stays Chromium's. The review lists any difference larger than 4 dip for the owner.
- **One patch:** these three files form one patch (`frame-tab-shape`). Each file is in no other patch.
- **Rejected:** a `TabStyle` subclass installed through a factory. Chromium has no such hook, so it would need a larger patch.

### D4. Address-bar hint: a VietBrowser string and a one-branch patch

- **Strings:** `IDS_VIETBROWSER_OMNIBOX_HINT` in `fork/src/vietbrowser/app/vietbrowser_ui_strings.grd`.
  - English: "Search or type an address".
  - The Vietnamese translation, in the existing `.xtb`: "Tìm kiếm hoặc nhập địa chỉ".
- **Patch** (`frame-address-bar-hint`, in `omnibox_placeholder_util.cc`): in the default-search-engine branch of `ComputePlaceholderText`, both of its sub-branches set `out_placeholder_text = l10n_util::GetStringUTF16(IDS_VIETBROWSER_OMNIBOX_HINT)`. The patch adds the strings dependency to `chrome/browser/ui/views/omnibox/BUILD.gn`.
  - These branches are unchanged: keyword, AI-mode focus and contextual-tasks.
  - `ShouldShowPlaceholderText` is unchanged, so the hint shows in the same cases as before.
  - The accessible placeholder follows the visible one.
- **Rejected: rewriting `IDS_OMNIBOX_PLACEHOLDER_TEXT` in place** (`in_place_strings`).
  - That message has a `$1` placeholder. Dropping it trips `l10n_util`'s check that every replacement is used, in debug builds.
  - It would also leave every other locale's translation naming the search engine.

### D5. Default toolbar buttons: the pinned-actions default through the profile-pref hook

- `OverrideProfilePrefDefaults` (patch 0008) runs after Chromium registers `prefs::kPinnedActions`.
- `vietbrowser::OverrideFramePrefDefaults` reads the registered default list and appends:
  - `kActionSidePanelShowBookmarks`;
  - `kActionShowDownloads`, using `actions::ActionIdMap` names as Chromium does.
- It does not add an entry that is already there. It sets the result as the new default.
- A profile that has changed its pins keeps its own list. A user's unpin is stored like any other pin change.
- No patch is needed. The menu button's ≡ comes from D1.

### D6. Tests and review

**New `fork/src/vietbrowser/test/browser_frame_browsertest.cc`.** The spec's scenarios map to tests, with `covers` comments in the `browser-frame/<requirement>#<scenario>` form:

- **Icons**
  - Each button's image is rendered at 20 dip and compared with the overlay copy of the same icon. That proves the copy step took effect.
  - Right-to-left is checked with `base::i18n::SetRTLForTesting(true)`: the back icon equals the left-to-right render, mirrored.
  - The forward icon's colour is checked with no forward history.
- **Colours:** the window's `ColorProvider` is read in light and dark mode (`ThemeService::SetBrowserColorScheme`), along with the inactive-window colours, for every id in D2.
- **Precedence:**
  - user colour: `SetUserColorAndBrowserColorVariant`;
  - grey theme: `SetIsGrayscale`;
  - installed theme: an autogenerated theme;
  - GTK: `UseSystemTheme`;
  - policy colour: the `BrowserThemeColor` policy through `MockConfigurationPolicyProvider`;
  - reset: `UseDefaultTheme`.
- **Shapes:**
  - the active tab's path: its corner arcs and its bounds within the tab's width;
  - the tab height;
  - the address bar's corner radius and its height against the buttons.
- **Hint:**
  - the placeholder text after blur, in Vietnamese and English (the `LANGUAGE` fixtures used by the new-tab page tests), and with a second search engine;
  - keyword mode, using a starter-pack keyword whose placeholder Chromium defines.
- **Buttons:**
  - the pinned model and the button order;
  - the bookmarks button opens the bookmarks side panel;
  - an unpin persists across a `PRE_` restart.
- **Contrast:** the D2 pairs, computed from the `ColorProvider`, named when they fail.

**Existing tests.** `appearance_browsertest.cc` (visual-identity tasks 3.1 and 3.3) is rerun. Its "window colours derived from #4338CA" expectations for frame ids change to the new requirement, and its D5 contrast pairs now read the frame's values.

**Owner review**
- Four captures, as for the new-tab page: Vietnamese and English, light and dark, a 1026×700 window at scale 2.
- Saved in `review/` with the owner's screenshot.
- Every visible difference is listed in this file.
- This is a human review, recorded as such.

## Risks / Trade-offs

- [Replacing a shared icon file changes it everywhere it is used, for example ⋮ to ≡ in extension menus] → Every use is listed in Context and means the same symbol. The review captures include an extension menu.
- [A Chromium update turns on `kRoundedIcons` or `kDesktopGlowUp`, and the buttons switch to the non-`_old` icons, which are Chromium's] → The icon tests fail, because the images no longer match. The rebase then either adds the new files to "copy" or turns the feature off through the feature-default hook. That choice is made at the rebase, with the new Chromium in hand.
- [A Chromium update renames a colour id or moves the frame onto other ids] → The colour tests read each id by name and fail at compile time or on value.
- [The address bar's fill and edge are below 3:1 against the toolbar] → The spec treats them as decorative: the search icon (5.57:1) and the hint (5.57:1) identify the field, and the focus outline is indigo at 7.9:1. This follows WCAG 1.4.11, which asks for 3:1 on the visual information needed to identify a component. The owner sees it in the review.
- [A policy colour of exactly #4338CA cannot be told apart from the default, so it gives VietBrowser's greys] → The colour is the same one VietBrowser uses, so the result is VietBrowser's frame. This is recorded in fork-gates.md.
- [Removing the outward curves but keeping the overlap may leave a gap or a seam at the active tab's bottom corners] → The path test checks the bounds, and the captures show the joint. If a seam shows, the toolbar's top separator stays the toolbar colour (D2), so no line appears.
- [A 30 dip tab is tighter for the favicon, title and close button (16 + 6 + 6 dip vertical)] → It still fits. On Windows the caption buttons need checking; that is deferred with Windows (0.4(a)).
- [Existing development profiles that never touched pinning gain the two buttons] → Intended: the default applies to every profile still on it.
- [The visual-identity spec text says the frame derives from #4338CA] → It is updated in that change as the first build task, before any code. See proposal.md (Modified Capabilities).

## Migration Plan

- **Apply:**
  - `apply.py` copies the icon files and applies the three new patches: 0023 `frame-colours`, 0024 `frame-tab-shape` and 0025 `frame-address-bar-hint`.
  - The footprint goes from 22 to 25 patches. The exact lines go in fork-gates.md.
- **Profiles:** nothing to migrate.
  - The colours follow the key on every start.
  - The pinned-actions change is a pref default.
- **Rollback:**
  - revert the commit and run `apply.py`, which restores Chromium's icon files from the checkout's git and drops the patches;
  - profiles keep any pins users changed.

## Open Questions

1. **Avatar.** Should the avatar button show a letter in an indigo-tinted rounded square, like the screenshot's "L"?
   - Sign-in is disabled, so there is no account letter.
   - A local-profile initial would need a patch to the avatar button.
   - Not in this change; a follow-up if the owner wants it.
2. **Window controls.** Should Linux's own-frame window controls get VietSoft line icons, like the screenshot's – □ ×?
   - Today they come from Chromium's frame or the platform.
   - Not in this change; a follow-up if the owner wants it.
3. **Bookmarks button.** Should it bookmark the current page instead of opening the bookmark list?
   - The screenshot does not say which. This change builds the bookmark list, which needs no patch.
   - Bookmarking the page from that button would move the star out of the address bar. That needs a patch, so it would be a follow-up change.

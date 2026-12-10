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
| Back | pack `arrow` | mirror | no (the button flips) |
| Forward | pack `arrow` | none | no (the button flips) |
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
  - No icon asks for it. Chromium's `ToolbarButton` already mirrors its whole canvas in right-to-left languages (`SetFlipCanvasOnPaintForRTLUI(true)`), and Chromium's own back and forward icons have no `FLIPS_IN_RTL`.
  - So back and forward point the other way without it; with it they would be mirrored twice. *(Corrected while building, 2026-12-10: the table first said "yes" for back and forward.)*
- It adds a header comment naming the source and the licence.
- Filled shapes are written first, as one path; stroked shapes follow in a second path with `STROKE`. An icon with only fills omits `STROKE`.
  - The active star is drawn filled and then outlined, so it is exactly the size of the outline star, with the same rounded points. A fill alone would be smaller, with sharp points. *(Decided while building.)*
  - Known limit: if a theme ever drew the star in a translucent colour, the inner half of the outline would look darker where it covers the fill.
- **Round joins:** the format has round caps but no join setting, and Skia's default join is a mitre. So each segment of a stroked shape with round joins is written as a sub-path of its own. Their round caps overlap into exact round joins, and the stroke is still drawn once, so a translucent colour is not doubled. *(Decided while building.)*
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

Confirmed while building (`ui::ColorProviderKey`, `vietbrowser::IsDefaultFrameAppearance`): `custom_theme` is null, `user_color` is #4338CA, `user_color_source` is `kAccent`, `scheme_variant` is `kTonalSpot`, `system_theme` is `ui::SystemTheme::kDefault`, `forced_colors` is `kNone` and `contrast_mode` is `kNormal`. An incognito window's key has the `kGrayscale` source, so incognito keeps Chromium's own frame. Any change the user makes leaves this state and gives Chromium's own colours:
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
| `kColorTabForeground{Active,Inactive}Frame{Active,Inactive}`, `kColorToolbarButtonIcon{,Hovered,Pressed}`, `kColorOmniboxText`, `kColorNewTabButtonForegroundFrame{Active,Inactive}`, the tab-strip control button icons (`kColorNewTabButtonCRForegroundFrame{Active,Inactive}`, `kColorTabSearchButtonCRForegroundFrame{Active,Inactive}`) | #1D1D1F | #F5F5F7 | heading |
| `kColorToolbarButtonIconInactive` (disabled) | #1D1D1F at 38% opacity | #F5F5F7 at 38% opacity | (the screenshot's #A1A1A6 within a few levels) |
| `kColorLocationBarBackground`, hovered | #F5F5F7, hover #EFEFF2 | #2C2C2E, hover #38383A | bg, muted / dark muted, border |
| `kColorOmniboxIconBackground` (behind the address bar's leading icon and its page chips) *(added from the captures, 2026-12-10)* | transparent | transparent | the address bar shows through |
| `kColorLocationBarBorder` | #E0E0E5 | #38383A | border |
| `kColorOmniboxTextDimmed` (hint), `kColorOmniboxResultsIcon` (the address bar's leading search icon) | #626267 | #A1A1A6 | muted-fg |
| `kColorFocusableBorderFocused` (toolbar buttons and the address bar's focus outline), `kColorTabFocusRing{Active,Inactive}`, `kColorTabCloseButtonFocusRing{Active,Inactive}`, `kColorNewTabButtonFocusRing` | #4338CA | #A5A4F7 | ring |
| `kColorOmniboxSelectionBackground` | #DCDAF7 | #3F3D9E | indigo tints (12.35:1 and 8.13:1 with the text) |
| `kColorToolbarTopSeparatorFrame{Active,Inactive}` | the toolbar colour (no line) | the toolbar colour | |
| `kColorToolbarContentAreaSeparator` | #E0E0E5 | #38383A | border |
| `kColorTabDividerFrame{Active,Inactive}`, `kColorToolbarExtensionSeparatorEnabled` (the toolbar's dividers between button groups; *added from the captures, 2026-12-10*: Chromium's is the indigo-tinted `kColorSysDivider`, #E3DFFF in light mode) | #E0E0E5 | #38383A | border |

- Confirmed while building:
  - **Focus outline:** the address bar's and the toolbar buttons' focus rings have no colour id of their own. They draw `views::GetCascadingAccentColor`, which is `kColorFocusableBorderFocused`, blended only when it would fall below 3:1 against the toolbar. Indigo is 7.90:1 there in light mode and 7.50:1 in dark mode, so it is drawn unchanged.
  - **Tab-strip focus rings:** Chromium derives them from the focus colour with `PickGoogleColor`, which would snap indigo to the nearest Google palette colour, so the mixer sets them too.
  - **Leading icon:** on an empty address bar, `OmniboxView::GetIcon` shows the default search engine's favicon when one is cached. A new profile has none, so it shows the generic search icon in `kColorOmniboxResultsIcon`. The same id colours the suggestion icons in the drop-down and the content-setting icons in the address bar; grey suits both.
  - **Address bar edge:** Chromium draws `kColorLocationBarBorder` only in high contrast, or when the unfocused address bar holds unfinished input. In normal contrast the address bar has no edge, only its fill.
  - **Hint colour** *(found by the browser test, 2026-12-10)*: the table row was wrong about the id. `OmniboxViewViews::UpdatePlaceholderTextColor` draws the search hint in `kColorOmniboxText`, the address text's colour, on purpose ("to draw attention to the omnibox"). Only keyword, AI-mode and contextual-tasks hints are dim, in `kColorOmniboxForegroundDisabled`. So the hint came out #1D1D1F, not the spec's #626267.
    - Patch 0025 now also changes that one id: the search hint is drawn in `kColorOmniboxTextDimmed`, which this table sets to #626267 / #A1A1A6. The dim hints keep their colour.
    - With a user colour, a theme, GTK or a policy colour, the hint takes that palette's dimmed text colour instead of its text colour. That is the one effect of this change outside the default appearance.
  - **Disc behind the search icon** *(found in the captures, 2026-12-10)*: Chromium draws the address bar's leading icon on a disc in `kColorOmniboxIconBackground`. That id is `kColorSysBaseContainerElevated`, an indigo-tinted surface: #FCF8FF on the light bar, #3A394D on the dark one. The owner's screenshot shows the search icon straight on the bar.
    - The mixer now makes that id transparent, so the bar shows through in every state. A focused bar takes the drop-down's colour (`kColorOmniboxResultsBackground`). A first try that set the id to the bar's resting colour left a faint grey disc on the focused bar; the traffic test's screen capture showed it.
    - The same id fills the page chips that show a label, such as "ⓘ Tệp" on a local file. Those chips now sit straight on the bar too, and keep their hover and pressed states.
    - A chip passes the id to its label as the label's background. `views::Label` adjusts its text colour for contrast only against an opaque background, so the text keeps its own colour.
    - The contrast test now also checks the hint and the search icon on a focused bar.
- Dialogs, prominent buttons, toggles and links are not listed. They keep the indigo tonal palette from `add-vietsoft-visual-identity`, which is the "indigo accents" part outside the frame.

**Contrast:** every text, icon and focus pair meets AA (computed 2026-12-10):

| Pair | Light | Dark |
|---|---|---|
| Tab title on the active tab | 16.83 | 15.63 |
| Tab title on the strip | 14.67 | 19.29 |
| Toolbar icon | 16.83 | 15.63 |
| Hint and search icon on the address bar | 5.57 | 5.42 |
| Search icon on the focused address bar (the drop-down's colour; the hint is not shown there) *(added 2026-12-11)* | 5.78 | 4.36 |
| Tab title on a hovered tab | 12.79 | 12.80 |
| Focus ring on the address bar | 7.26 | 6.14 |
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
  - `GetPath` sets `extension_corner_radius` to 0 for the paths that are drawn: fill, active tab and border. The highlight path (hover and selection) is a detached rounded shape with no curves to remove. *(As built: one assignment after the stroke adjustments, so `extension`, which places the body, keeps its value.)*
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
- **Patch** (`frame-address-bar-hint`, in `omnibox_placeholder_util.cc`): in the default-search-engine branch of `ComputePlaceholderText`, both of its sub-branches set `out_placeholder_text = l10n_util::GetStringUTF16(IDS_VIETBROWSER_OMNIBOX_HINT)`. *(As built: the two sub-branches became one assignment.)* The patch adds the strings dependency to `chrome/browser/ui/views/omnibox/BUILD.gn`.
  - *(Added while building, 2026-12-10:)* the patch also changes one colour id in `omnibox_view_views.cc`, so the hint is drawn grey as the spec requires (D2, "Hint colour"). It is the only patch that changes that file.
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
- *(As built:)* the code is in `fork/src/vietbrowser/browser/frame/frame_defaults.cc`. It names the pref itself (`toolbar.pinned_actions`), because the target that declares `prefs::kPinnedActions` depends on most of the browser, and the profile-pref hook is part of `//chrome/browser`. A browser test checks that the two names are equal.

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

**Captures (task 7.2, 2026-12-10)**, in `review/`:
- `vi-light.png`, `vi-dark.png`, `en-light.png`, `en-dark.png`: the new-tab page in front of two local test pages.
- `extension-menu.png`: the same window in Vietnamese and light mode, with a test extension loaded and its menu open.
- `owner-screenshot.png`: the owner's screenshot, the same file as in the new-tab page's review.
- How they were taken:
  - the Linux development build, on X11 with Xvfb in the build container, with no window manager and the network off;
  - a new profile, a 1026×700 window at scale 2;
  - `--no-sandbox`, because the container has no user namespaces, and `--test-type`, which hides the warning bar about that flag;
  - the new-tab page opened with the + button, then one click in the page, so the address bar loses focus and shows its hint;
  - the script is `~/vb-chromium/logs/frame-review/frame_capture.py`, next to the build logs; each capture took 17 to 20 s, with no CHECK failure.
- The text uses the container's only font, DejaVu Sans. On a desktop it is the platform's interface font.

**Differences from the owner's screenshot.** Measured at 2×, in dip.

*Tabs*
- Matches: the #EFEFF2 strip; the white active tab with rounded top corners and no outward curves; inactive tabs drawn on the strip; a close button on every tab; + after the last tab.
- The active tab is 30 dip tall; the screenshot's is about 28.5. 30 is the height set in D3.
- Tabs are wider: 232 dip each with three tabs in the window, against about 175 in the screenshot. Chromium's tab-width layout is kept (Goals).
- A tab-search button (⌄) sits at the start of the strip, on a tinted rounded square. It is Chromium's; the screenshot has none.
- Thin #E0E0E5 dividers separate inactive tabs. They are Chromium's; the screenshot has none.
- The new tab shows a generic globe icon and the title "Thẻ mới", Chromium's Vietnamese for "New Tab". The screenshot shows the VietBrowser icon and "Tab mới". Both belong to the new-tab page, not to the frame.
- Tab titles use regular weight; the screenshot's look semibold and use VietSoft's typeface.

*Toolbar*
- Matches: white; back, forward and reload in VietSoft line icons; no line between the tab strip and the toolbar; a 1 px line under it.
- It is 46 dip tall; the screenshot's is 45.
- No window controls (– □ ×) appear, because the capture's X server has no window manager. On a desktop they come from Chromium's frame or the platform (open question 2: not required, answered 2026-12-11).
- The profile button shows Chromium's generic avatar icon where the screenshot shows an "L" on an #ECECFA rounded square (open question 1: no letter, answered 2026-12-11).
- Dividers separate the button groups: one before the profile button, and one after the extensions button when an extension is installed. They are Chromium's; the screenshot has none. *Fixed while capturing:* they were indigo-tinted (#E3DFFF), and are now the frame's grey line (D2).

*Address bar*
- Matches: the pill shape; the #F5F5F7 fill; the hint "Tìm kiếm hoặc nhập địa chỉ" (English: "Search or type an address") in #626267; the search icon at the start, in #626267 (measured from the capture).
- It is 34 dip tall and starts 121 dip from the window's left edge; the screenshot's is about 33 dip tall with its edge, and starts at 127.5.
- The tracker-blocking chip ("Chặn theo dõi: Bật") is not built; it waits for that feature (earlier decision).
- *Fixed while capturing:* the search icon sat on a tinted disc (#FCF8FF light, #3A394D dark). It is now drawn straight on the bar, focused or not (D2).
- On a web page, Chromium's page chip (for example "ⓘ Tệp" on a local file) and the bookmark star show in the address bar. The screenshot shows only the new-tab page, where neither appears.
- With the focus, the address bar takes the drop-down's colour, a light indigo tint (#FCF8FF; #3A394D in dark mode), inside the indigo focus outline, and shows no hint. This is Chromium's behaviour; the screenshot shows no focused state. Checked in two extra captures kept with the build logs, `check-focused-light.png` and `check-focused-dark.png`.

*Buttons*
- Matches: the bookmarks and download buttons pinned to the right of the address bar, then ≡.
- When an extension is installed, Chromium's extensions (puzzle) button appears before them. Its icon is not replaced.
- In the extension menu, each extension's "more" button shows ≡, because ⋮ and ≡ share an icon file (Risks).
- The extension menu has no shadow in the capture, again because there is no window manager.

*Colours*
- Light mode matches the screenshot: strip #EFEFF2, toolbar and active tab #FFFFFF, address bar #F5F5F7, icons and text #1D1D1F, hint and search icon #626267.
- The disabled forward icon is #1D1D1F at 38%, which measures #A9A9AA on white; the screenshot's is #A1A1A6 (D2).
- Dark mode has no screenshot to compare against. It uses the dark tokens: strip #000000, toolbar and active tab #1C1C1E, address bar #2C2C2E, text #F5F5F7, hint #A1A1A6.
- Menus and bubbles, such as the extension menu, keep the indigo tonal surfaces from `add-vietsoft-visual-identity`.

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

The owner answered questions 1 to 3 on 2026-12-11, in reply to the review of the captures (task 7.3). No change to the listed differences was asked for.

1. **Avatar.** Should the avatar button show a letter in an indigo-tinted rounded square, like the screenshot's "L"?
   - Sign-in is disabled, so there is no account letter.
   - A local-profile initial would need a patch to the avatar button.
   - Not in this change; a follow-up if the owner wants it.
   - **Answered 2026-12-11: "No".** The profile button keeps Chromium's avatar icon. No follow-up.
2. **Window controls.** Should Linux's own-frame window controls get VietSoft line icons, like the screenshot's – □ ×?
   - Today they come from Chromium's frame or the platform.
   - Not in this change; a follow-up if the owner wants it.
   - **Answered 2026-12-11: "Not obligation".** Not required: the window controls stay Chromium's or the platform's. VietSoft line icons for them remain optional, with no change planned.
3. **Bookmarks button.** Should it bookmark the current page instead of opening the bookmark list?
   - The screenshot does not say which. This change builds the bookmark list, which needs no patch.
   - Bookmarking the page from that button would move the star out of the address bar. That needs a patch, so it would be a follow-up change.
   - **Answered 2026-12-11: "Not obligation".** Not required: the button keeps opening the bookmark list, and the star stays in the address bar. Bookmarking from the button remains optional, with no change planned.

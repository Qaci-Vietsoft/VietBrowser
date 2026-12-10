# Design

## Context

See proposal.md for why, and `specs/new-tab-page/spec.md` for the requirements.

How Chromium 156 picks the new-tab page today (`chrome/browser/search/search.cc`, `NewTabURLDetails::ForProfile`): `chrome://newtab` is rewritten to one of three pages.
- With Google as the default search engine, it goes to `chrome://new-tab-page`.
- With another engine, it goes to that engine's own new-tab address, if the address is valid HTTPS.
- Otherwise it goes to `chrome://new-tab-page-third-party`.

Off-the-record profiles get an empty URL and keep their own page.

Three other things depend on that choice:
- **The reverse rewrite** (`HandleNewTabURLReverseRewrite`) turns the page's URL back into `chrome://newtab` when it matches `GetNewTabPageURL()`. That virtual URL is what empties the address bar (`ChromeLocationBarModelDelegate::ShouldDisplayURL`) and gives it focus (`BrowserWebContentsDelegate::ShouldFocusLocationBarByDefault`).
- **An administrator's NewTabPageLocation policy** is applied by its own URL handler (`HandleNewTabPageLocationOverride` in `chrome_content_browser_client.cc`), before `search.cc` is asked.
- **Extension overrides** are applied earlier still, by `ExtensionWebUI`.

The overlay already has:
- its own strings catalog with Vietnamese translations (`//vietbrowser/app:vietbrowser_ui_strings`, packed by patch 0003);
- a build-only dependency from Chrome (patch 0001);
- the brand generator and manifest from `add-vietsoft-visual-identity` (`fork/scripts/brand.py`, `fork/branding/generated.json`).

## Goals / Non-Goals

**Goals:**
- A new tab shows VietBrowser's page through one small, well-placed Chromium change. The address bar, focus, policy, extension and incognito behaviour stay as they are.
- The page's colours, fonts and logos are generated from `design/vietsoft/` and checked by `brand.py check`, like the other brand files.
- Every requirement is checked by an automated test on Linux.

**Non-Goals:**
- Reusing Chromium's new-tab page code (its Mojo handlers, modules, Customize Chrome side panel or background service).
- Changing how `search::IsNTPURL` classifies pages (see Risks).
- A TypeScript or Lit build for the page.

## Decisions

### D1. One condition in `NewTabURLDetails::ForProfile`, behind a feature
A new patch adds a branch for regular profiles on desktop, after the off-the-record check. When the feature `VietBrowserNewTabPage` is on, it returns `chrome://vietbrowser-new-tab/` as a valid URL. The feature is on by default.

That one return covers everything:
- the forward rewrite;
- the reverse rewrite, and so the empty, focused address bar;
- `search::IsNTPOrRelatedURL`.

All of these read `GetNewTabPageURL()`. Policy and extension overrides keep working, because they run before this code.

The feature and the page's address live in a new `//vietbrowser/common:new_tab_page` target that depends on `//base` only. That is the only kind of overlay target `//chrome/browser/search` may depend on without a cycle.

The feature gives two things:
- A way to turn the page off: `--disable-features=VietBrowserNewTabPage` brings back Chromium's page.
- Tests whose positive controls need Chromium's page can keep using it.

Alternatives considered:
- **A component extension that overrides the new tab.** Chromium treats it as an extension override: settings say an extension controls the page, and it costs an extension's machinery for one page.
- **Taking over `chrome://new-tab-page-third-party`.** It covers only non-Google engines, and it ties us to Chromium's page code.
- **Setting a search engine's new-tab address.** It must be HTTPS, it does nothing for Google, and the engine list belongs to `add-vietbrowser-defaults`.

### D2. A plain WebUI page in the overlay
`//vietbrowser/browser/new_tab` adds:
- a `content::DefaultWebUIConfig` for the host `vietbrowser-new-tab`;
- a `content::WebUIController` that builds the data source;
- a `content::WebUIMessageHandler` with two messages: `search(text)` and `openIncognitoWindow()`.

The same new patch registers the config with one `AddWebUIConfig` line in `chrome/browser/ui/webui/chrome_web_ui_configs.cc`, plus that target's dependency. `//chrome/browser/ui/webui:configs` already depends on `//chrome/browser/ui`, so the overlay target can use browser code without a cycle.

The page is hand-written HTML, CSS and one JavaScript module. Its data comes through `loadTimeData` (`strings.m.js`):
- the strings;
- whether search is available;
- the app list, as a list value;
- the platform's incognito shortcut.

Two messages do not justify a Mojo interface or a TypeScript build. The JavaScript builds the tiles with DOM methods only, so Trusted Types can stay enforced.

- **Search.** The handler reads the default search provider from `TemplateURLService` and builds the results URL with `ReplaceSearchTerms`, including POST data for engines that use it. It opens the URL in the same tab with a generated transition, as a search typed into the address bar does. Without a default provider, `searchEnabled` is false, the page leaves the box out, and the handler ignores `search`.
- **Incognito.** The handler opens `chrome://newtab` with the `OFF_THE_RECORD` window disposition, the path "Open link in incognito window" uses. That avoids depending on browser commands.

### D3. Content Security Policy
The data source overrides the WebUI defaults:
- `script-src 'self' chrome://resources`, the last for `load_time_data.js`;
- `style-src 'self'`, `font-src 'self'`, `img-src 'self'`;
- `connect-src 'none'`;
- `form-action 'none'`: the search form is handled by JavaScript and never submits;
- Chromium's `object-src 'none'`, `frame-ancestors 'none'` and Trusted Types requirement stay.

A browser test reads the header from the navigation.

### D4. Resources generated from the design source
`brand.py` gains outputs under `fork/src/vietbrowser/browser/new_tab/resources/generated/`, recorded in `generated.json`:
- `vietsoft_tokens.css`: the light and dark custom properties, and `@font-face` rules for the 9 Be Vietnam Pro faces with their `unicode-range`. It comes from the same function that writes the server's stylesheet; the refactor must leave the server's files byte-identical, and `brand.py generate` is checked to write nothing for them.
- The 9 font files and the logos, copied byte for byte: `VietBrowser.svg`, `vietsoft-mark.svg` and the five app SVGs.

The layout lives in hand-written `new_tab_page.css`, which uses only the tokens' custom properties. Its structure follows the pack's Card, TextField and Button. The tiles follow the screenshot, not the large AppCard.

Names are not content-hashed: the files are served from the resource pack, not over a network.

The build:
- `generate_grd` and `grit` in the overlay, as `chrome/browser/resources/saved_tab_groups_unsupported/BUILD.gn` does;
- patch 0003, whose purpose is registering VietBrowser's resources, gains the pack's `resource_ids.spec` entry;
- the overlay's `//vietbrowser:resources` target repacks the page's pack into `vietbrowser_resources.pak`, and patch 0001 adds that file to Chrome's `packed_resources` (`additional_extra_paks`) with its dependency in `chrome/BUILD.gn`. The plan was a line in `chrome/chrome_paks.gni`, but patch 0017 already owns that file, and the fork keeps each file in one patch so that `rebase.py refresh` can rewrite a patch from its files.

The pack also holds the two licence texts, `OFL-be-vietnam-pro.txt` and `ISC-lucide.txt`, next to the fonts and the icon. WebUI serves an unknown `.txt` type as `text/html`, so opening one directly shows the text as HTML. It is static, covered by the page's content policy, and has no scripts. Listing both licences in `chrome://credits` is a follow-up.

### D5. The app list
One constant list in `vietsoft_apps.cc` holds, for each app, its id, its name, its logo file and its address. Names are product names and are not translated.

The six entries are Store, VietMail, VietCalendar, VietWord, VietCell and VietNotion, with empty addresses. A non-empty address must be HTTPS: a unit test checks the list, and the page treats any other address as empty. For tests, a scoped override replaces the list.

A preference or a policy would let the list change without a build. Nothing needs that yet, and it can be added when an address exists.

### D6. Cards and words
**Incognito card.** It is a `<button>` titled "Cửa sổ ẩn danh" / "Incognito window", with the shortcut on its second line. When policy turns incognito off, the card is hidden, so that the page offers nothing it cannot do. The shortcut is chosen at build time: "Ctrl + Shift + N", or "⌘ ⇧ N" on macOS.

**Device-only data card.** It is static text. The title is new: "Dữ liệu trên thiết bị này" / "Data on this device", using the reused sentence's word "thiết bị". The body reuses `IDS_VIETBROWSER_SYNC_UNAVAILABLE_REASON` ("Your bookmarks, passwords and settings stay on this device only."), which settings already show. It is reused so that the page and settings say the same thing.

**Other strings.** The tab title is Chromium's `IDS_NEW_TAB_TITLE` ("Thẻ mới"). The new strings are:
- the search placeholder, which is also the search box's accessible name;
- the search button;
- "Sắp ra mắt";
- the two card titles;
- a visually hidden heading "Ứng dụng" / "Apps" for the tile list.

No string names VietSoft. The tiles say "Store", and the publisher name is still decision 0.4(b).

### D7. Tests
**Browser tests** (`new_tab_page_browsertest.cc`) cover:
- every scenario in the spec;
- the address bar being empty and focused;
- the policy and incognito overrides;
- that a non-Google engine's new-tab address gets no request;
- search with a test engine on the embedded test server;
- no request while typing, and no request while the page loads, both through a URL loader interceptor;
- the CSP header;
- the tiles and the address override;
- the cards, the incognito window, and the absence of the words for tracker blocking and sync;
- the fonts, in light and dark mode (dark through `ui::MockOsSettingsProvider`);
- focus outlines after Tab;
- the two languages.

**Unit and generator tests:**
- the app list (HTTPS only, order);
- the new generator outputs, with stale-file removal;
- contrast for every colour pair the page uses, computed from `tokens.json`, as the server's test does.

**Existing tests:** `SuggestionPrefetchOnTest.NewTabPageFetches` uses Chromium's page as its positive control. It turns `VietBrowserNewTabPage` off. The tests that open `chrome://new-tab-page` directly are unaffected.

**Integration:** the traffic test's `first-run-idle` scenario, whose host list must not grow, and owner-review screenshots in light and dark, in Vietnamese and English.

## Risks / Trade-offs

- **[Chromium features that recognise the new-tab page by `search::IsNTPURL`]** That function lists only Chromium's two new-tab origins, and 6 callers use it:
  - tile-click transitions and the NTP process flag, in `chrome_content_browser_client.cc`;
  - the actor service;
  - the split-view mini toolbar;
  - the full-WebUI omnibox popup;
  - the Finds tab helper;
  - Android glic.

  They will treat VietBrowser's page as an ordinary WebUI page. → Accepted for this round: the tiles have no links, and the rest are Google features that are off or experimental. Revisit when tiles get addresses, so that tile clicks count as bookmarks in history ranking.
- **[The page ignores the user's chosen browser colour]** VietSoft tokens are fixed, while Chromium's page follows the theme colour. → Accepted: the page is the VietSoft identity. Recorded as an open question.
- **[No "Customize Chrome" button on the page]** The side panel remains in the menu, and its changes apply to Chromium's page, not ours. → Accepted, since customization is out of scope (proposal). The roadmap row says so.
- **[Patch drift]** `NewTabURLDetails::ForProfile` changes in Chromium updates. → The patch is one branch near the top of the function. `apply.py --check` reports a conflict on the next update.
- **[Performance budget, "new tab to first paint ≤ 1.2x Chrome"]** The page is small and local, but it loads up to 9 font faces. → Fonts use `unicode-range`, so a Vietnamese page loads the faces it uses. Measured by `add-performance-baseline`.

## Migration Plan

There is no data migration. Existing profiles get the new page on their next new tab. To roll back, turn the page off with `--disable-features=VietBrowserNewTabPage`, or remove the new patch and the 0001 and 0003 lines. Tabs already open on `chrome://newtab` show Chromium's page after a reload.

## Open Questions

1. **Tile addresses** (owner). Each becomes one entry in the app list; the Store's depends on Q1 and Q5.
2. **The Store tile's logo** (owner). It uses the VietSoft mark, as on the screenshot's Store tab, because the pack has no Store logo. Confirm it, or supply a Store logo.
3. **Browser-wide Vietnamese terms** (owner): "thẻ" or "tab", "ẩn danh" or "riêng tư". The page follows the browser until the owner decides; changing the terms is a localization change for the whole browser.
4. **The user's theme colour** (owner): should the page follow it, rather than the fixed VietSoft tokens?
5. **Review against the screenshot** (owner): the review screenshots go in this change's `review/` folder.

## Review Captures (task 4.2, 2026-12-10)

The captures in `review/` come from the built browser on Linux, 156.0.8078.149, headless, in a 1026 × 700 window at device scale 2, so that they compare with the owner's screenshot (`review/owner-screenshot.png`, a copy of `vietbrowser_screen.png`, also at scale 2):

- `vi-light.png` and `vi-dark.png`: Vietnamese interface (`LANGUAGE=vi`), light mode and `--force-dark-mode`;
- `en-light.png` and `en-dark.png`: English interface (`LANGUAGE=en-US`).

Sizes below are CSS pixels, measured on the captures by scanning for box edges against the page background. They are approximate to a pixel or two.

**Differences on the page:**

1. **Overall scale.** The page is about 16 % wider and larger than the screenshot:

   | | Screenshot | Ours |
   |---|---|---|
   | Search box and card row width | 510 | 592 |
   | Logo | 45 | 64 |
   | Tile box | 44, at a 90 pitch | 64, at a 100 pitch |
   | Search box height | about 55 | about 63 |
   | Logo top, below the toolbar | about 51 | 73 |

   The heading text is also larger. Matching the screenshot means smaller sizes in `new_tab_page.css` only; the contrast and focus tests do not depend on them. The owner chooses.
2. **Tile logos.** The screenshot has empty placeholder squares; ours show the pack's logos, with the VietSoft mark for the Store (open question 2).
3. **"Sắp ra mắt" / "Coming soon"** under each tile name, which the screenshot does not have (owner decision of 2026-12-10).
4. **Cards.** Two cards instead of three:
   - no "Chặn trình theo dõi" and no "Đồng bộ V-Eco" card, since neither feature is built (owner decision);
   - the incognito card says "Cửa sổ ẩn danh", not "Cửa sổ riêng tư" (open question 3);
   - the device-only data card is new. Its Vietnamese text takes 3 lines, so the card row is about 131 tall in Vietnamese and 108 in English, against about 62 on the screenshot.
5. **Search box border.** Ours has a 1 px border in the muted text colour, which gives the field's boundary 3:1 contrast (5.57 light, 8.16 dark). The screenshot's border is #e0e0e5 (the border token), 1.21:1 against the page and 1.32:1 against the field, so its boundary does not meet the spec's 3:1.
6. **Dark mode.** The screenshot has none. Ours uses the dark tokens: a black page, dark grey cards and tiles, and a lighter indigo button.

**Differences in the frame**, which are left to the separate frame change:

7. The tab title is "Thẻ mới", not "Tab mới" (open question 3). The tab shows Chromium's generic globe icon, not the VietBrowser logo.
8. The address bar is empty, with no "Tìm kiếm hoặc nhập địa chỉ" hint. It has a focus ring because it has the focus, as the spec requires.
9. There is no "Chặn theo dõi: Bật" chip (not built), and no bookmark or download button.
10. The profile button is Chromium's generic icon, not a letter avatar. The menu is Chromium's three dots, not a hamburger.
11. Chromium's tab-search button sits at the left of the tab strip. In light mode the tab strip is the browser colour's light indigo, not the screenshot's grey.
12. The captures have no window buttons: the headless platform draws no system frame.

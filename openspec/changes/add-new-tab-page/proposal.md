# Proposal

## Why

A new tab in VietBrowser still opens Chromium's new-tab page. Its Google content is turned off (`establish-chromium-fork`, task 3.1), so what remains is a search box and Chromium's shortcut tiles: nothing says VietBrowser or VietSoft. The new-tab page is the page users see most, and it is roadmap item 21 (`add-new-tab-page`).

On 2026-12-10 the owner supplied a screenshot of how VietBrowser should look (`vietbrowser_screen.png` in the repository root). The new-tab page in it has:
- the VietBrowser logo and name;
- a search box with a "Tìm" button;
- six VietSoft app tiles: Store, VietMail, VietCalendar, VietWord, VietCell and VietNotion;
- three cards: tracker blocking ("Chặn trình theo dõi: Bật cho mọi trang"), V-Eco sync ("Đồng bộ V-Eco: Dấu trang và mật khẩu") and the private window ("Ctrl + Shift + N").

The VietSoft visual identity (`add-vietsoft-visual-identity`) already provides the tokens, font, colours and app logos this page needs.

The owner settled the scope on 2026-12-10:
- **Tracker blocking and V-Eco sync are left out until they are built.** Neither exists. Blocking waits on Q10 (filter lists, roadmap item 17), and sync waits on Q4 (who runs the server, roadmap item 26). The spec `background-connections` already forbids showing an unavailable service as on.
- **The six app tiles show their logo, their name and "Sắp ra mắt" (coming soon), with no link.** The design pack says these apps are coming soon and gives no addresses. The addresses are kept in one list, so a tile starts working once its address is filled in.
- **This round is the new-tab page only.** The screenshot's frame changes become a separate change: the address-bar hint, the always-shown bookmark and download buttons, the three-line menu icon, the letter avatar and the tracker chip.

## What Changes

- **A new tab opens VietBrowser's own page,** a WebUI page drawn by VietBrowser's code. This holds for every search engine, Google included. Chromium's own page stays reachable at its address but is no longer the new tab. These are unchanged:
  - an incognito window keeps Chromium's incognito new-tab page;
  - an administrator's NewTabPageLocation policy still wins;
  - an extension that replaces the new-tab page still does so.
- **The page follows the screenshot, with the owner's changes:**
  - **The VietBrowser logo and name.** The name is a heading set in Be Vietnam Pro 700.
  - **A search box** ("Tìm kiếm trên web") with a "Tìm" button. It searches with the user's default search engine. It sends nothing while the user types: no suggestions and no prefetch. If an administrator turns search off, the box is not shown.
  - **Six app tiles** with the VietSoft logos from the design pack: the VietSoft mark for Store, and the app logos for the others. Each tile shows "Sắp ra mắt" and is not a link while its address is empty.
  - **Two cards that are true today.**
    - Incognito: "Cửa sổ ẩn danh", with the platform's shortcut (Ctrl + Shift + N, or ⌘ ⇧ N on macOS). It opens an incognito window when chosen.
    - Device-only data: bookmarks and passwords stay on this device. This is the true counterpart of the sync card. Its words match the reason settings already gives for sync being unavailable.
  - **The page uses the browser's existing Vietnamese words:** "Thẻ mới" for its title, and "ẩn danh" for incognito, as the menus do. The screenshot's "Tab mới" and "Cửa sổ riêng tư" differ from them. Changing those words across the browser is a localization decision, recorded as an open question.
  - **Style:** VietSoft tokens in light and dark mode, following the browser's colour scheme, and Be Vietnam Pro loaded from the browser itself. It meets WCAG 2.2 AA contrast, every control shows a keyboard focus outline, and the strings come in Vietnamese and English.
- **The page makes no network request of its own.** Every resource comes from inside the browser, and a strict Content Security Policy blocks everything else.
- **Not in this change:**
  - The frame changes in the screenshot: the address-bar hint, the bookmark and download buttons, the menu icon, the avatar and the tracker chip.
  - The tracker-blocking and sync cards; each comes with its own change.
  - Tile addresses: none is known yet. The Store's address depends on Q1 and Q5.
  - User customization of the page (backgrounds, own shortcuts). The roadmap's exit criterion "customization persists" is not addressed. The owner chose fixed tiles, and the roadmap row is updated to say so.
  - Changing the browser's Vietnamese terms ("thẻ"/"tab", "ẩn danh"/"riêng tư").

## Capabilities

### New Capabilities
- `new-tab-page`: what a new tab shows in VietBrowser. It covers:
  - which page opens, and when policy, extensions or incognito override it;
  - its search box and the search engine it uses;
  - the VietSoft app tiles and their addresses;
  - the information cards and the rule that they state only what is true;
  - its style, accessibility and languages;
  - its network behaviour.

### Modified Capabilities
None. No capability has a main spec yet. This change relies on these unarchived capabilities without changing their requirements:
- `background-connections`: no unlisted connections, and unavailable services never shown as on;
- `visual-identity`: tokens, font and logos.

## Impact

- **Browser code** (overlay, `fork/src/vietbrowser/`):
  - a new `browser/new_tab/` with the WebUI controller, the message handler, the app list and the page's resources;
  - new strings in `app/vietbrowser_ui_strings.grd` with their Vietnamese translations;
  - the page's address in `common/`.
- **Chromium patches:**
  - **One new patch.** It makes `chrome://newtab` open the VietBrowser page (`chrome/browser/search/search.cc`) and registers the page (`chrome/browser/ui/webui/chrome_web_ui_configs.cc`).
  - **Patches 0001 and 0003 gain the page's resource pack.** Patch 0003 gets its entry in `tools/gritsettings/resource_ids.spec`; patch 0001 adds VietBrowser's resource file to Chrome's packed resources in `chrome/BUILD.gn`.
  - The footprint grows from 21 to 22 patches, and the exact lines are recorded in fork-gates.md.
- **Generator:** `fork/scripts/brand.py` also generates the page's token stylesheet, and copies the fonts and logos. All of them are tracked by `fork/branding/generated.json`, so `brand.py check` and `verify.py brand` cover them.
- **Tests:**
  - new browser tests for the page;
  - existing tests that use Chromium's new-tab page as a positive control open it at its own address, or turn VietBrowser's page off with its feature;
  - the traffic test's `first-run-idle` scenario now shows this page.
- **Docs:** the roadmap row for item 21, the capability map's "New tab page customization" row and fork-gates.md.
- **Platforms:** built and tested on Linux. Windows and macOS checks wait for those machines (0.4(a)).
- **Owner inputs** (open):
  - the tile addresses;
  - the browser-wide Vietnamese terms;
  - a review of the page against the screenshot.

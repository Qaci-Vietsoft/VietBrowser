# Proposal

## Why

The carry-over check of `establish-chromium-fork` (task 6.2) found that VietBrowser cannot remove a whole site from history. On `chrome://history`, the nearest steps are "More from this site", then select all, then delete. They delete only the entries the page has loaded, at most 150 at a time: with 200 visits to a site, 50 stayed, and the page gave no sign that some were left. A user who believes a site is gone from history can still see it suggested in the address bar.

The carry-over row browsing-history "Delete history" was moved to customize for this, and it became roadmap row 32 (`add-history-site-deletion`, MVP [P]). Its acceptance: with 200 visits to a site, the action leaves none, and the site's pages are no longer suggested or found.

## What Changes

- **A new action in the history page's item menu:** "Delete all from this site" ("Xoá mọi lượt truy cập trang web này"), below Chromium's "Delete from history".
- **It asks first.** A dialog names the site and says that every page of the site and its subdomains is removed from history on this device. Nothing is removed if the user cancels.
- **It removes every visit, not just the loaded ones.** The browser finds every page of the site in the history database, whatever the page has loaded, and deletes those pages with all their visits. "The site" is exactly what "More from this site" lists for that entry: its domain as the page shows it, and its subdomains.
- **Everything that comes from those visits goes too,** as when Chromium deletes a page from history: the address bar's history suggestions and its learned shortcuts for those pages, and the pages in history search.
- **The page then shows the result:** the list reloads without the site, and a screen reader hears that the site's history was removed.
- **Where deleting history is not allowed** (the AllowDeletingBrowserHistory policy or preference is false), the action is not shown, and the browser refuses the request, as Chromium does for its own deletions.
- **Not in this change:**
  - Chromium's own steps, "More from this site", select all and delete, keep working as they do;
  - other site data: cookies, cache and site settings stay. "Delete browsing data" and site settings already cover them;
  - history on other devices: VietBrowser has no sync (`establish-chromium-fork`, task 3.2);
  - the history side panel, which shares the history list: the action is shown on `chrome://history` only.

## Capabilities

### New Capabilities
- `history-site-deletion`: removing all of a site's visits from the browsing history in one action: what "the site" covers, the confirmation, what is removed and what stays, where the action is available, and the address bar and history search afterwards.

### Modified Capabilities
None. No capability has a main spec yet, and none of the unarchived changes specifies deletion from history.

## Impact

- **Browser code** (overlay, `fork/src/vietbrowser/`): a new `browser/history/` with the handler that finds and deletes a site's pages on the history database's thread, and the page's strings. New strings in `app/vietbrowser_ui_strings.grd` with their Vietnamese translations.
- **Chromium patch:** one new patch:
  - `chrome/browser/ui/webui/history/history_ui.cc` and its `BUILD.gn`: the handler and the strings registered for `chrome://history`;
  - `chrome/browser/resources/history/history_list.html.ts` and `history_list.ts`: the menu item, the dialog and the call.
- **Tests:** browser tests for every scenario, with 200 synthetic visits; Chromium's own history page and history service tests. The carry-over test that records Chromium's select-all behaviour stays as it is.
- **Docs:** roadmap row 32, the capability map's "Browsing history and search" row, the carry-over row "Delete history", and fork-gates.md.
- **Platforms:** built and tested on Linux. Windows and macOS checks wait for those machines (0.4(a)).

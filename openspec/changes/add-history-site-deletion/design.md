# Design

## Context

See proposal.md for why, and `specs/history-site-deletion/spec.md` for the requirements.

How Chromium 156's history page works today:
- **The list** (`chrome/browser/resources/history/history_list.ts`) loads results 150 at a time (`RESULTS_PER_PAGE`) through the Mojo `PageHandler` of `ui/webui/resources/cr_components/history/history.mojom`, implemented by `BrowsingHistoryHandler`.
- **The item menu** (`history_list.html.ts`, `#sharedMenu`) has "More from this site", "Delete from history" and, for starred pages, "Remove bookmark".
- **"More from this site"** runs the query `host:<domain>`. `domain` is the entry's `UrlIdentity` name with the scheme, path and trivial subdomains left out, so `www.vi-du.test/a` shows `vi-du.test`. With `kBrowsingHistoryImprovedHostnameSuffixMatching` (on by default), `HistoryBackend::GetMatchesForHost` keeps every URL row whose URL `DomainIs` that domain: the domain itself and all its subdomains.
- **Deleting** goes through `BrowsingHistoryService::RemoveVisits`, which expires the visits the page sends, day by day. Select all selects only the loaded entries, which is why 50 of 200 stayed.
- **Permission:** the page reads `allowDeletingHistory` (the `AllowDeletingBrowserHistory` preference, which the policy of the same name sets); `BrowsingHistoryService` checks the same preference through its driver.
- **chrome.send:** `HistoryUI` is a `MojoWebUIController` created with `enable_chrome_send = true`, and it already adds `WebUIMessageHandler`s (navigation, metrics, foreign sessions).
- **The history side panel** (`HistorySidePanelUI`) reuses the history list element but not `HistoryUI`.
- **After a deletion,** `HistoryBackend::DeleteURLs` removes the URL rows with all their visits, favicons and related data, and notifies `HistoryServiceObserver::OnHistoryDeletions`. The address bar's history index (`InMemoryURLIndex`) and its learned shortcuts (`ShortcutsBackend`) remove the deleted URLs when notified, and `BrowsingHistoryHandler` tells the page that history changed, which reloads its query.

## Goals / Non-Goals

**Goals:**
- Delete every visit to the site in the history database, whatever the page has loaded, in one step on the database's thread.
- Delete through the same path as Chromium's other URL deletions, so every observer updates as it already does.
- Keep the Chromium patch to registration and the page's menu; the deletion logic and its strings live in the overlay.

**Non-Goals:**
- Changing Chromium's "Delete from history" or select-all deletion.
- Deleting cookies, cache or site settings.
- Remote history: VietBrowser has no sync. If sync is ever turned on, this action needs its own delete directives (see Risks).
- An undo.

## Decisions

### D1. Find and delete on the history database's thread
`//vietbrowser/browser/history` adds a `HistoryDBTask` scheduled with `HistoryService::ScheduleDBTask`. On the database's thread it:
1. walks every URL row with `InitURLEnumeratorForEverything`, hidden rows included, and keeps those whose URL `DomainIs` the lowercased domain: the rule of `GetMatchesForHost`;
2. calls `HistoryBackend::DeleteURLs` with them;
3. answers on the UI thread with the number of pages deleted.

Hidden rows (pages seen only as subframes or redirects) are deleted too. The history page never lists them, but they are history of the site.

Alternatives considered:
- **Query `host:<domain>` with no limit, then `RemoveVisits` with every result.** No new code on the database's thread, but it sends every visit to the page and back, expires them day by day, misses hidden rows, and competes with the page's own paged query state in `BrowsingHistoryHandler`.
- **Change select all to load every result first.** It changes Chromium's selection model and still sends every visit through the page.
- **A new `HistoryService` method.** Cleaner for Chromium, but a patch to a core service for what a scheduled task already allows.

### D2. A chrome.send handler, not a Mojo method
The page calls the new handler with `sendWithPromise('vietbrowserRemoveSiteHistory', domain)`. The handler is a `WebUIMessageHandler` in the overlay. It is created with the profile's `HistoryService` and `PrefService`, so the overlay target does not depend on `//chrome/browser/ui`.

It refuses (resolves with `false`, deletes nothing) when:
- `AllowDeletingBrowserHistory` is false;
- the domain is empty, has a `:` (the page's fallback for URLs without a host, such as `file:`), or is not a valid host;
- a removal is already running.

Alternatives considered:
- **A method on `history.mojom`'s `PageHandler`.** The interface is shared with the side panel and other history surfaces, and a change to it touches Chromium's generated bindings and every implementation; the chrome.send route needs none of that.

### D3. The page: one menu item and one dialog
The patch to `history_list.html.ts` and `history_list.ts` adds:
- `#menuRemoveSiteButton`, after "Delete from history", hidden unless `loadTimeData` has `vietbrowserRemoveSite` (set by `HistoryUI` only, so the side panel never shows it), deleting history is allowed, and the entry's domain has no `:`;
- a `cr-dialog` that names the domain, with Chromium's existing "Cancel" and "Delete" buttons (`cancel`, `deleteConfirm`);
- on confirm: the call, the button disabled while it runs, then an announcement through the page's existing `cr-a11y-announcer`. The list reloads itself when the history service reports the deletion (Context).

The dialog's words: "Delete all of the history of `$1`?" / "Every page of `$1` and its subdomains will be deleted from history on this device." The Vietnamese is "Xoá toàn bộ nhật ký của `$1`?" / "Mọi trang của `$1` và các tên miền con sẽ bị xoá khỏi nhật ký trên thiết bị này." The menu item is "Delete all from this site" / "Xoá mọi lượt truy cập trang web này". After the removal, screen readers hear "History of `$1` deleted" / "Đã xoá nhật ký của `$1`". The words follow Chromium's own on the same page: in English "Delete from history" and a "Delete" button, in Vietnamese "Nhật ký" for history and "Xoá" for delete. The strings are VietBrowser's (`vietbrowser_ui_strings.grd`), added to the history page's data source by an overlay function.

### D4. One patch
`history-remove-all-visits-to-a-site`, numbered when it is written:
- `history_ui.cc`: one call that adds the strings and the `vietbrowserRemoveSite` flag, and one `AddMessageHandler`;
- `chrome/browser/ui/webui/history/BUILD.gn`: the dependency;
- `history_list.html.ts` and `history_list.ts`: D3.

`add-vietnamese-text-matching` patches `searched_label.ts` and the history backend, not these files. Whichever change is built second checks with `apply.py --check` that no patch shares context lines with another.

### D5. Tests
Browser tests in `vietbrowser_browser_tests` (`HistorySiteDeletionTest`), one or more per spec scenario:
- history is filled through `HistoryService::AddPage` and `SetPageTitle`, with 200 synthetic pages of `nhieu-trang.test` and pages of other made-up `.test` sites;
- the page is driven as a user would: the item's menu button, the new menu item, the dialog's buttons;
- the database is checked afterwards with a scheduled task that counts every URL row of the site, hidden rows included, and with history search;
- the address bar is checked through the omnibox controller: no history, history-title or shortcut match leads to the site. A shortcut for one of the site's pages is created first, by opening it from a suggestion, so the shortcut half is tested;
- the policy case sets `AllowDeletingBrowserHistory` to false, checks the menu, and calls the handler directly;
- the cookie case sets a cookie from the embedded test server first.

The history page draws its list only in a visible tab. Under the headless platform the carry-over tests found a tab brought to the front stays hidden, so tests that need the list skip there with the reason printed, and run under X11 (Xvfb), as the carry-over tests do.

Chromium's own tests: the history page's list and app tests (`browser_tests`, history WebUI), and `HistoryBackendTest.*` and `ShortcutsBackendTest.*` (`components_unittests`, `unit_tests`) for the deletion and the shortcut clean-up this design relies on.

## Risks / Trade-offs

- [A large site in a large history: the walk reads every URL row] → it runs on the history database's thread, as Chromium's own host query does, and is timed in the tests; no page-visible wait other than the button's disabled state.
- [A user removes a site by mistake] → the confirmation dialog names the site; there is no undo, as for Chromium's other history deletions.
- [Subdomains surprise a user: removing `google.com` also removes `mail.google.com`] → the dialog says the subdomains are included, and the rule is the one "More from this site" already uses to list them.
- [Sync turned on later] → this action does not create delete directives. If a change ever turns sync on, it must extend the action or hide it when sync is on.
- [Chromium changes `GetMatchesForHost` or the domain rule] → the test with subdomains fails, and the rebase updates D1 to match.

## Migration Plan

Nothing to migrate. To roll back, drop the patch: the overlay code is then unused.

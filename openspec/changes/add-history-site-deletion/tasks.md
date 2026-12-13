# Tasks

**Status tags.** The same as in `establish-chromium-fork`:
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision.
- `DEFERRED: <prerequisite>`: needs a machine or a change the project does not have yet. A deferred task is never reported as passed.

**Evidence.**
- A scenario counts as verified only by a test, or by a recorded manual procedure, run on the platform it names.
- Tests carry `covers: history-site-deletion/<requirement-slug>#<scenario-slug>` comments. Below, `requirement#scenario` is within `history-site-deletion`, and `#scenario` repeats the last requirement named.
- The results and timings of every build, test and check go in `docs/architecture/fork-gates.md`, under a heading for this change.
- Test data is synthetic: made-up `.test` sites and titles.

```mermaid
flowchart LR
  G1["1 Deletion and strings"] --> G2["2 Page and patch"]
  G2 --> G3["3 Tests"]
  G3 --> G4["4 Integration"]
```

## 1. Deletion and strings

- [x] 1.1 `READY` Add `//vietbrowser/browser/history` (design D1, D2): the history task that finds every URL row of a domain and deletes it with `DeleteURLs`, and the `WebUIMessageHandler` for `vietbrowserRemoveSiteHistory` with its refusals. Add the strings of D3 to `app/vietbrowser_ui_strings.grd`, with Vietnamese in `vietbrowser_ui_strings_vi.xtb` and IDs from `fork/scripts/xtb_ids.py`, and the function that adds them and the `vietbrowserRemoveSite` flag to a data source. Add unit tests in `vietbrowser_unittests` for the domain checks (empty, with `:`, invalid, uppercase) and for the task on a test history database: a domain, its subdomains and a look-alike domain (`vi-du-khac.test`), hidden rows included. Verify `gn check` for the new target, the unit tests, and `verify.py strings`. Record the times.

## 2. Page and patch

- [x] 2.1 `BLOCKED: 1.1` Write the patch `history-remove-all-visits-to-a-site` (design D3, D4), numbered after the last patch in `series`: `history_ui.cc` and its `BUILD.gn`, `history_list.html.ts` and `history_list.ts`. Give it the standard header and add it to `series`. Verify that `apply.py` applies the series, that `apply.py --check` reports nothing to write and every patch checks on its own, that `gn check` passes for `//chrome/browser/ui/webui/history`, and that `linux-dev` builds `chrome` and `vietbrowser_browser_tests`, including the history page's TypeScript checks. Open the built browser's history page and look at the menu and the dialog in both languages; save the captures under the scratchpad. Record the build times and the footprint.

## 3. Tests

- [x] 3.1 `BLOCKED: 2.1` Add `fork/src/vietbrowser/test/history_site_deletion_browsertest.cc` (design D5) with tests for:
  - `remove-all-visits-to-a-site-from-the-history-page#more-visits-than-the-page-has-loaded`, `#subdomains-included` and `#other-sites-untouched`;
  - `confirmation-before-removal#cancelled` and `#dialog-in-vietnamese`;
  - `removed-pages-are-no-longer-suggested-or-found#address-bar-after-removal` (history and shortcut matches), `#history-search-after-removal`, `#the-list-updates` and `#cookies-kept`;
  - `only-where-deleting-history-is-allowed#policy-forbids-deleting-history` and `#entry-without-a-domain`.

  Verify that they pass under X11 with one job, 3 runs in a row with no retries, and headless, where those that need the list skip with their reason. Record the times.
- [x] 3.2 `BLOCKED: 2.1` Build and run Chromium's tests for what the patch and the design rely on: the history page's WebUI tests in `browser_tests` (the list, the app, the menu), `HistoryBackendTest.*` from `components_unittests`, and `ShortcutsBackendTest.*` from `unit_tests`. Verify that they pass, or that each failure is shown to fail without the patch too, with its cause recorded in fork-gates.md. Record the times.

## 4. Integration

- [x] 4.1 `BLOCKED: 3.1, 3.2` Run, on Linux:
  - the full `vietbrowser_browser_tests` (headless, and the skipped tests under X11) and `vietbrowser_unittests` suites;
  - all `fork/scripts` tests;
  - `apply.py --check`, and the series on a clean checkout index;
  - `verify.py strings`;
  - the carry-over test `CarryOverTest.SiteDeletionFromHistoryPageLeavesVisits`, which still records Chromium's own select-all behaviour.

  Update roadmap row 32 with a link to this proposal, the capability map's "Browsing history and search" row, the carry-over row "Delete history" in `requirements-carry-over.md`, and a fork-gates entry with every result, time and the new footprint. Verify that nothing failed or was skipped without a recorded reason.
- [ ] 4.2 `DEFERRED: EC 7.2 (macOS)` On Windows 11 and macOS, remove a site with more than 150 visits from the history page of the development package, and check the address bar and history search afterwards.
  - Windows 11, 2026-12-13 (`fork-gates.md`, record of that date): the 8 browser tests of `history_site_deletion_browsertest.cc` passed in the Windows 11 virtual machine (`win-dev` test binary), including the 201-visit site, the address bar and history search afterwards, and the Vietnamese dialog. The manual run on the installed package has not been done.
  - macOS: not run (no Mac, decision 0.4(a)).

## Workflow follow-up

- If a later change turns on sync, it must give this action delete directives or hide it while sync is on (design, Risks).
- Archive the change after review, once 4.2 has run on Windows and macOS or the owner accepts it as deferred.

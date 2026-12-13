# Tasks

**Status tags.** The same as in `establish-chromium-fork`:
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision.
- `DEFERRED: <prerequisite>`: needs a machine or a change the project does not have yet. A deferred task is never reported as passed.

**Evidence.**
- A scenario counts as verified only by a test, or by a recorded manual procedure, run on the platform it names.
- Tests carry `covers: vietnamese-text-matching/<requirement-slug>#<scenario-slug>` comments. Below, `requirement#scenario` is within `vietnamese-text-matching`, and `#scenario` repeats the last requirement named.
- The results and timings of every build, test and check go in `docs/architecture/fork-gates.md`, under a heading for this change.
- Test data is synthetic: made-up `.test` hosts and generated titles. No real browsing history is used.

```mermaid
flowchart LR
  G1["1 Folding function"] --> G2["2 Address bar"]
  G1 --> G3["3 History page"]
  G2 --> G4["4 Latency"]
  G3 --> G4
  G4 --> G5["5 Integration"]
```

## 1. Folding function

- [ ] 1.1 `READY` Add `//vietbrowser/components/text_matching` (design D1): `FoldForMatching`, `FoldKeepingOffsets` and the feature `VietBrowserVietnameseTextMatching`, on by default. It depends on `//base`, `//base:i18n` and ICU only. Add its unit tests to `vietbrowser_unittests`:
  - every one of the 134 marked Vietnamese letters, lowercase and uppercase, folds to its base letter; `đ`/`Đ` fold to `d`/`D`;
  - decomposed input gives the same result as precomposed input;
  - `ü`, `ç`, `ø`, `ß` and CJK text are unchanged; ASCII and empty strings come back unchanged;
  - NFC input keeps its length; `FoldKeepingOffsets` never changes the length;
  - with the feature off, both functions return their input.

  Verify that `gn check` passes for the new target and that the tests pass. Record the build and test times.

## 2. Address bar

- [ ] 2.1 `BLOCKED: 1.1` Write the omnibox part of patch `0032-l10n-vietnamese-text-matching.patch` (design D2, D3, D4):
  - `url_index_private_data.cc`: fold the index's title and URL words, and the query before it is split into words;
  - `scored_history_match.cc`: fold the title and URL used for scoring;
  - `autocomplete_match_classification.cc`: fold in `clean()`;
  - `history_quick_provider.cc`: show the title in NFC;
  - `components/omnibox/browser/BUILD.gn`: the dependency on `//vietbrowser/components/text_matching`.

  Give the patch the standard header and add it to `series`. Verify that `apply.py` applies the series, that `apply.py --check` reports nothing to write and every patch checks on its own, that `gn check` passes for `//components/omnibox/browser`, and that `linux-dev` builds `chrome` and `vietbrowser_browser_tests`. Record the build times and the footprint.
- [ ] 2.2 `BLOCKED: 2.1` Add `fork/src/vietbrowser/test/vietnamese_text_matching_browsertest.cc` with the address-bar tests (design D5):
  - `address-bar-suggestions-from-history-ignore-marks#unmarked-typing-finds-a-marked-title` (the suggestion and the highlighted ranges in its title), `#marked-typing-finds-an-unmarked-title` and `#marked-typing-finds-an-unmarked-address`;
  - `inline-completion-stays-literal#marked-typing-does-not-complete-an-unmarked-address` (the text shown, the inline completion, the default match) and `#literal-completion-kept`;
  - `decomposed-and-precomposed-text-are-the-same#decomposed-title-found-in-the-address-bar`, typed both precomposed and unmarked;
  - `folding-can-be-turned-off#folding-turned-off`, the address-bar half.

  Verify that the tests pass headless, 3 runs in a row with no retries, and that each fails on a build with the feature turned off (except the turned-off test and `#literal-completion-kept`, which pass either way). Record the times.
- [ ] 2.3 `BLOCKED: 2.1` Build `components_unittests` and run Chromium's tests for the patched omnibox files: `InMemoryURLIndexTest.*`, `HistoryQuickProviderTest.*`, `ScoredHistoryMatchTest.*`, `*FindTermMatches*`, `*ClassifyTermMatches*` and `URLPrefixTest.*`. Verify that they pass. A test that fails because marks no longer count is updated in the patch only when it checks exactly what this change means to change (design D5); list each such test with its reason in fork-gates.md. Record the times.

## 3. History page

- [ ] 3.1 `BLOCKED: 1.1` Add the history part to patch 0032 (`url_database.cc` folds the query, the URL, the Unicode host and the title in `GetTextMatchesWithAlgorithm`; `components/history/core/browser/BUILD.gn` gets the dependency). Write patch `0032-l10n-history-page-folded-highlights.patch` for `searched_label.ts` (design D3) and add it to `series`. Verify `apply.py --check`, `gn check` for `//components/history/core/browser`, and a `linux-dev` build of `chrome` and `vietbrowser_browser_tests`, including the history page's TypeScript checks. Record the times.
- [ ] 3.2 `BLOCKED: 3.1` Add the history-page tests to `vietnamese_text_matching_browsertest.cc`:
  - `folded-comparison-of-vietnamese-text#tone-and-vowel-marks-ignored`, `#letter-đ-folded`, `#marked-query-finds-unmarked-title` and `#marks-that-vietnamese-does-not-use`;
  - `history-search-ignores-marks#unmarked-search-finds-a-marked-title` (the result and its bold range) and `#marked-search-finds-an-unmarked-address`;
  - `decomposed-and-precomposed-text-are-the-same#decomposed-title-found-in-history-search`;
  - `folding-can-be-turned-off#folding-turned-off`, the history-page half;
  - the check that the page's TypeScript fold and the C++ fold agree on every marked Vietnamese letter (design D3).

  Verify that they pass headless, 3 runs in a row with no retries, and that the folding tests fail with the feature turned off. Record the times.
- [ ] 3.3 `BLOCKED: 3.1` Run Chromium's tests for the patched history files: `URLDatabaseTest.*` and `HistoryBackendTest.*` from `components_unittests`, and the history page's searched-label tests from `browser_tests`. Verify that they pass, under the same rule for updated tests as 2.3. Record the times.

## 4. Latency

- [ ] 4.1 `BLOCKED: 2.1, 3.1` Add the test binary `vietbrowser_perftests` (design D6): the synthetic history database with 100,000 rows from a fixed seed; the index build (10 runs), at least 200 address-bar queries and at least 50 two-word history searches; folding on and off, alternating, after a warm-up pass; p50, p95 and maximum printed; a failed budget fails the test. Verify that it builds, and that a run with 1,000 rows finishes and prints all three tables. Record the build time.
- [ ] 4.2 `BLOCKED: 4.1` Run `vietbrowser_perftests` with 100,000 rows on the Linux machine, 3 times. Record every table, the machine (CPU, memory, load) and the times in fork-gates.md. Verify every budget of `latency-with-100000-history-entries#*` in all 3 runs. If a budget is missed, stop and report the numbers: making it fit changes the design (D1, D6) or the budgets, which are the owner's.

## 5. Integration

- [ ] 5.1 `BLOCKED: 2.2, 2.3, 3.2, 3.3, 4.2` Run, on Linux:
  - the full `vietbrowser_browser_tests` and `vietbrowser_unittests` suites;
  - all `fork/scripts` tests;
  - `apply.py --check`, and the series on a clean checkout index;
  - `verify.py strings`.

  Update the capability map's "History-based suggestions" and "Browsing history and search" rows (with the folded non-Vietnamese letters of design D1), roadmap row 5 with a link to this proposal, the three carry-over rows of `requirements-carry-over.md`, and a fork-gates entry with every result, time and the new footprint. Verify that nothing failed or was skipped without a recorded reason.
- [ ] 5.2 `OWNER` `BLOCKED: 4.2` The owner reviews the proposed budgets (design D6, with the measured numbers) and the both-ways folding (design D2). Record the answers and the date in design.md, and turn any change they call for into tasks.
- [ ] 5.3 `DEFERRED: 0.4(a), EC 7.1, EC 7.2` On Windows 11 and macOS, run the browser tests and the benchmark, and type `da nang` with the platform's Vietnamese input (Unikey or EVKey, and the macOS Vietnamese input source) in the address bar and on the history page of the development package.

## Workflow follow-up

- When `add-performance-baseline` sets the project's budgets, run `vietbrowser_perftests` against them and update the spec's budgets.
- Bookmarks, the address bar's shortcuts and ranking by exact marks are left for later changes, if the owner asks for them.
- Archive the change after review, once 5.3 has run on Windows and macOS or the owner accepts it as deferred.

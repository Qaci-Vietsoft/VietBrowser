# Proposal

## Why

Vietnamese users often type without marks: `da nang` for `Đà Nẵng`, `huong dan nau pho` for `Hướng dẫn nấu phở`. Chromium only lowercases text before it matches it, so in VietBrowser today neither the address bar nor the history page finds `Đà Nẵng` from `da nang`. Chromium also matches text without Unicode normalization, so a title stored in decomposed form (a base letter followed by combining marks, as some Vietnamese sites and input tools produce) does not match the same words typed in the usual precomposed form.

The carry-over review (`docs/product/requirements-carry-over.md`, rows "History suggestions", "Search history" and "Unicode normalization") classified these as customize. They are roadmap row 5 (`add-vietnamese-text-matching`, MVP). Its acceptance is: `da nang` finds `Đà Nẵng` in both places, and the p95 latency budgets are met with 100,000 history entries.

## What Changes

- **Folding.** Before history text is compared, it is normalized to NFC and each Vietnamese letter is replaced by its base letter: the tone marks (à á ả ã ạ), the vowel marks (â ă ê ô ơ ư) and `đ`/`Đ` → `d`. The rule is the same on both sides of a comparison, so it works both ways:
  - `da nang` finds `Đà Nẵng`;
  - `Hà Nội` finds `Ha Noi travel guide`.
- **The address bar.** Suggestions from history (Chromium's HistoryQuick provider) match page titles and addresses with folding, and the matched words are highlighted in the suggestion, `Đà Nẵng` for `da nang`.
- **The history page.** Searching history (`chrome://history`) matches titles and addresses with folding, and highlights the matched text in each result's title.
- **Inline completion stays literal.** The address bar completes an address inline only when the typed text is, letter for letter, the start of that address, as in Chromium. Typing `đà` never completes to `da.vn`, so what the user sees in the address bar is always the start of where Enter goes.
- **Decomposed text.** A title stored in decomposed form is found, highlighted and shown in the precomposed form it renders as.
- **Performance budgets** for 100,000 history entries, measured on Linux: the p95 time of an address-bar history query, of a history-page search and of building the address bar's history index at start-up. Roadmap row 7 (`add-performance-baseline`) does not exist yet, so this change proposes its own budgets [P], relative to Chromium's own matching on the same data and with absolute ceilings. They are replaced by row 7's budgets when those exist.
- **A feature switch**, on by default, turns folding off. It is a way back if a problem shows up after release, and the benchmarks use it to measure Chromium's own matching on the same build.
- **Not in this change:**
  - bookmarks, the shortcuts the address bar learns, and remote search suggestions;
  - Chromium's quote syntax on the history page: a quoted phrase still matches as a phrase. The carry-over's "literal matching of quotes" stays open for `add-baseline-specs`;
  - ranking: Chromium's ranking (match quality, visits, recency) is unchanged. A title with the exact marks typed is not ranked above one without them;
  - other languages' marks that Vietnamese does not use, such as `ü`, `ç` or `ø`.

## Capabilities

### New Capabilities
- `vietnamese-text-matching`: how VietBrowser compares Vietnamese text typed by the user with the text of visited pages: folding of marks and `đ`, Unicode normalization, where folding applies (address-bar history suggestions, history search) and where it must not (inline completion of addresses), highlighting of folded matches, and the latency budgets with 100,000 history entries.

### Modified Capabilities
None. No capability has a main spec yet. This change relies on these unarchived capabilities without changing their requirements:
- `localization` (`establish-chromium-fork`): Vietnamese input in the address bar (task 4.5), which this change does not touch.

## Impact

- **Browser code** (overlay, `fork/src/vietbrowser/`): a new `components/text_matching/` with the folding function, the feature switch and their unit tests. It depends on `//base` and ICU only, so Chromium's components can depend on it.
- **Chromium patches:** two new patches, about 10 hunks in hot code paths:
  - the C++ matching: the history index and its scoring, the suggestion highlighting and the history database's text search (`components/omnibox/browser/`, `components/history/core/browser/`), with their `BUILD.gn` files;
  - the history page's highlighting (`chrome/browser/resources/history/searched_label.ts`).
- **Tests:** browser tests for both places, including decomposed titles and the inline-completion rule; Chromium's own tests for the patched files; a benchmark with 100,000 synthetic history entries that runs only on request.
- **Docs:** the capability map's "History-based suggestions" and "Browsing history and search" rows, roadmap row 5, `requirements-carry-over.md` and fork-gates.md.
- **Platforms:** built and tested on Linux. Windows and macOS checks wait for those machines (0.4(a)).
- **Owner review:** the proposed budgets and the both-ways folding (a query with marks also finds titles without them).

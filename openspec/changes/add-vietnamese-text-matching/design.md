# Design

## Context

See proposal.md for why, and `specs/vietnamese-text-matching/spec.md` for the requirements.

How Chromium 156 matches history text today. Every path lowercases with `base::i18n::ToLower` and does nothing else: no Unicode normalization and no folding of marks.

| Path | Code | What it compares |
|---|---|---|
| Address-bar index (HistoryQuick provider) | `URLIndexPrivateData::AddRowWordsToIndex` (`components/omnibox/browser/url_index_private_data.cc`) | the words of `CleanUpUrlForMatching(url)` and `CleanUpTitleForMatching(title)` go into a word index and a character index |
| Address-bar query | `URLIndexPrivateData::HistoryItemsForTerms` (same file) | the lowercased input is split into words, which select candidate rows by prefix through those indexes |
| Address-bar scoring | `ScoredHistoryMatch` (`scored_history_match.cc`) | each term is searched as a substring of the cleaned URL and title (`MatchTermInString`); a term found in neither rejects the row |
| Address-bar highlighting | `FindTermMatches` and its `clean()` (`autocomplete_match_classification.cc`), called by `HistoryQuickProvider::QuickMatchToACMatch` on the shown URL and title | lowercased input against lowercased text. If lowercasing changes either length, Chromium returns no highlights |
| Address-bar inline completion | `URLPrefix::GetInlineAutocompleteOffset` (`url_prefix.cc`) | the raw input must be, after lowercasing, a prefix of the URL after a known scheme or `www.` prefix |
| History-page search | `URLDatabase::GetTextMatchesWithAlgorithm` (`components/history/core/browser/url_database.cc`) | every visible row is read; the words of the lowercased URL, its Unicode host and its title are matched against the parsed query (`query_parser`) |
| History-page highlighting | `history-searched-label` (`chrome/browser/resources/history/searched_label.ts`) | a case-insensitive regular expression of the whole search text against the title |

Other facts the design relies on:
- The address bar's history index has no on-disk cache in Chromium 156. It is rebuilt from the history database at every start, so changing what goes into it needs no migration.
- Stored titles are kept as the page gave them. Nothing normalizes them.
- `ExtractQueryWords` DCHECKs that its text is already lowercase.
- `query_parser` also serves bookmarks, history clusters and other features. The history page reaches it only through `GetTextMatchesWithAlgorithm`.
- Every Vietnamese letter has a precomposed form in the Basic Multilingual Plane, so folding a string already in NFC maps each UTF-16 code unit to one code unit: offsets in the folded string are offsets in the original.

## Goals / Non-Goals

**Goals:**
- One folding function, shared by every patched path, so the address bar and the history page agree.
- Small Chromium hunks that call into the overlay, with the logic and its tests in `fork/src/vietbrowser/`.
- Highlights at the right letters, for precomposed and decomposed titles.
- Measured latency against Chromium's own matching on the same build and data.

**Non-Goals:**
- Changing the history database, its schema or the stored titles.
- Changing ranking.
- Folding in `query_parser` itself, which would also change bookmarks and other features (see D2).
- Folding in the address bar's other providers: bookmarks, shortcuts, search suggestions.

## Decisions

### D1. One folding function in the overlay
A new `//vietbrowser/components/text_matching` holds `FoldForMatching(std::u16string_view)` and the feature `VietBrowserVietnameseTextMatching` (on by default). It depends on `//base`, `//base:i18n` and ICU only, so the omnibox and history components can depend on it without a cycle.

The fold:
1. **NFC.** ICU's NFC normalizer, after its quick check: text already in NFC is not copied twice. All-ASCII text returns at once.
2. **Map.** Each code unit is looked up in a table built once, on first use, from ICU's NFD data. A character is folded to its base letter when its NFD form is an ASCII letter followed only by marks Vietnamese uses: U+0300 grave, U+0301 acute, U+0302 circumflex, U+0303 tilde, U+0306 breve, U+0309 hook above, U+031B horn and U+0323 dot below. `đ` and `Đ`, which have no decomposition, are added by hand. Case is kept, so callers fold after lowercasing or before it.

The table covers U+00C0 to U+1EF9. Everything outside it maps to itself. The table is derived from ICU rather than typed in, so it cannot miss a letter; its unit test lists all 134 marked Vietnamese letters, in both cases, and checks the result of each.

A second function, `FoldKeepingOffsets`, does step 2 only. It never changes the length, for text whose offsets other code still uses (D2).

With the feature off, both functions return their input unchanged.

Letters outside Vietnamese that use only these marks are folded too, such as Spanish `ñ` → `n` or French `é` → `e`. The marks are the same characters, and telling the languages apart would need the page's language. This is accepted. Letters with other marks, such as `ü`, `ç` or `ø`, are not folded (spec scenario "Marks that Vietnamese does not use").

Alternatives considered:
- **ICU's collator at primary strength**, which ignores all marks and case. It folds every language's marks, its handling of `đ` is not the one Vietnamese users expect, and it works on whole-string comparisons, not on the substring and prefix searches these paths do.
- **NFD, then dropping every combining mark.** Simple, but it changes lengths for every marked letter, so every highlight would need an offset map. It also folds `ü` and `ç`.
- **A hand-typed table.** Easy to get wrong, and harder to check than one built from ICU.

### D2. Where folding is applied
Both sides of each comparison are folded, so a query with marks also finds text without them (spec "Folded comparison of Vietnamese text"). The patch points:

| Path | Change |
|---|---|
| Address-bar index | title words from `FoldForMatching(CleanUpTitleForMatching(title))`; URL words from `FoldKeepingOffsets(CleanUpUrlForMatching(url))` |
| Address-bar query | the lowercased input is folded before it is split into words (`HistoryItemsForTerms`) |
| Address-bar scoring | the same two folds of the title and URL in `ScoredHistoryMatch` |
| Address-bar highlighting | `clean()` in `autocomplete_match_classification.cc` folds after lowercasing; `QuickMatchToACMatch` shows the title in NFC (D3) |
| History-page search | `GetTextMatchesWithAlgorithm` folds the query, the lowercased URL, its Unicode host and the lowercased title |
| History-page highlighting | `searched_label.ts` (D3) |

**URLs keep their offsets.** `ScoredHistoryMatch` maps URL match offsets back to the full URL through `OffsetAdjuster` adjustments, so the URL text must keep its length: `FoldKeepingOffsets` folds precomposed letters only. A decomposed letter in an address keeps its marks; addresses rarely contain marked letters at all, so this is accepted.

**Inline completion is not patched.** `GetInlineAutocompleteOffset` compares the raw input with the URL, so folded matches never inline-complete, and the text in the address bar stays what the user typed (spec "Inline completion stays literal"). A folded match at the start of a URL can still be scored as "could inline". It is then shown as a suggestion but cannot be the default match, because `SetAllowedToBeDefault` needs the literal offset. Rich autocompletion of titles also compares literally (`AutocompleteMatch::TryRichAutocompletion`) and is not patched either.

**Highlighting for every provider.** `clean()` is shared by all address-bar providers, so bookmark and other suggestions also get folded highlights of the text they already matched. They do not find more results: their matching is not patched.

Alternatives considered:
- **Folding inside `query_parser`** (`ParseQueryImpl` and `ExtractQueryWords`). One place for the history page, but it also changes bookmark search, history clusters and every other user of the parser, which this change does not cover or test.
- **Folding inside `CleanUpTitleForMatching`.** One line for the index and the scoring, but it would also fold the title for the scoring-signal annotators and the enterprise search provider, whose terms come from elsewhere unfolded.
- **Folding only the query.** Unmarked titles would then match marked queries, but `da nang` would still not find `Đà Nẵng`.
- **Matching marks one way only** (an unmarked letter typed matches any marks; a marked letter matches only itself). More precise for users who type marks, but `Hà Nội` would no longer find `Ha Noi travel guide`, which the carry-over requirement asks for. It is noted for the owner's review.

### D3. Highlights at the right letters
- **Address bar.** `FindTermMatches` already gives up when lowercasing changes a length. Folding NFC text keeps lengths, so precomposed titles are highlighted correctly. For a decomposed title, `QuickMatchToACMatch` sets the suggestion's title to its NFC form, which renders the same, so its highlights line up too.
- **History page.** `searched_label.ts` gets a small fold of its own, with the same rule as D1: NFC with `String.prototype.normalize`, then a character whose NFD form is an ASCII letter followed only by the eight marks becomes that letter, and `đ`/`Đ` become `d`/`D`. The label shows the title in NFC, searches the folded search text in the folded title, and puts the same ranges in bold in the shown title. A unit-style check in the browser tests compares the TypeScript fold with the C++ fold on every marked Vietnamese letter, so the two cannot drift.
- With the feature off, the history page still highlights folded text inside the results Chromium found. This is cosmetic and accepted: passing the feature to the page would need a further patch to the history page's data source.

### D4. Two patches, small hunks
- `0032-l10n-vietnamese-text-matching.patch`: the C++ hunks of D2 and D3, and the `deps` lines in `components/omnibox/browser/BUILD.gn` and `components/history/core/browser/BUILD.gn`. Each hunk is one call into the overlay, or a few lines.
- `0033-l10n-history-page-folded-highlights.patch`: `searched_label.ts`.

The patches touch no file of patches 0001 to 0031; `apply.py --check` confirms each applies on its own. `add-history-site-deletion` (patch 0031, built first) also changes the history page, in `history_list.ts` and `history_list.html.ts`; this change checks that the two do not share context lines.

### D5. Tests
- **Unit tests** (`vietbrowser_unittests`): the fold, on every marked Vietnamese letter in both cases, `đ`/`Đ`, decomposed input, letters with other marks, ASCII and empty strings, length preservation for NFC input, `FoldKeepingOffsets`, and the feature switch.
- **Browser tests** (`vietbrowser_browser_tests`, `VietnameseTextMatchingTest`), one or more per spec scenario:
  - pages are added through the history service with their titles, decomposed ones included, with recent visits so the address bar's index takes them;
  - the address bar is driven through the omnibox controller: the tests read the suggestions, their highlights, the text shown in the address bar and the default match;
  - the history page is opened with `?q=`, and the tests read the result list and the bold ranges of each label;
  - a test turns the feature off and checks Chromium's behaviour.
- **Chromium's own tests** for the patched files, from `components_unittests` (the in-memory URL index, the HistoryQuick provider, scored matches, match classification, the URL database and the history backend's queries) and `browser_tests` (the history page's searched label). A Chromium test that expects marks to count is updated in the patch only when it tests exactly what this change means to change; each such update is listed in fork-gates.md.

### D6. Latency budgets and how they are measured
Roadmap row 7 (`add-performance-baseline`) would set the project's budgets, and it does not exist. Until it does, this change uses the proposed budgets in the spec [P]: at most 1.25 times Chromium's own matching on the same build and data, and at most 50 ms (address bar) and 1,000 ms (history page) at p95. When row 7's budgets exist, they replace these and the benchmark is run against them.

The benchmark is a separate test binary, `vietbrowser_perftests`, which no regular suite runs, so its tests are never counted in a suite's pass count:
- **Data:** 100,000 rows written to a history database in a temporary folder. The data is synthetic and generated from a fixed seed: a quarter of the titles are Vietnamese, built from a list of place names and common words in precomposed form (1 in 20 decomposed); the rest are English-like. URLs use made-up hosts under `.test`. Visit counts and times are spread so that the address bar's index takes every row.
- **Address bar:** `URLIndexPrivateData::RebuildFromHistory` on that database (10 times, median), then `HistoryItemsForTerms` for at least 200 queries: prefixes of the titles' words, with and without marks, one to three words.
- **History page:** `GetTextMatchesWithAlgorithm` for at least 50 two-word queries.
- Each set runs with the feature on and off in the same process, alternating, after one warm-up pass. The binary prints p50, p95 and the maximum of each, and fails a budget it misses.
- It measures the patched functions, not the whole address bar. The work around them (building at most a few suggestions, drawing the popup) does not depend on folding.

## Risks / Trade-offs

- [Hot code paths: index building and every keystroke] → ASCII and NFC quick checks, a table lookup per code unit, and the benchmark against Chromium's own matching before the change is called done.
- [More candidates: `da` now also matches `dạ`, `đá`, `dã`] → the address bar already trims its candidate pool before scoring, and ranking by visits and recency is unchanged. Ranking exact marks higher is left for a later change if users ask for it.
- [Rebase cost: the omnibox files change often upstream] → each hunk is one call or a few lines; the logic stays in the overlay.
- [The TypeScript and C++ folds drift apart] → the browser test that compares them on every marked letter.
- [A Chromium test fails because marks no longer count] → updated in the patch only when the test checks exactly what this change means to change; otherwise the cause is investigated.
- [Spanish `ñ`, French `é` and similar are folded] → accepted (D1); recorded in the capability map.

## Migration Plan

Nothing to migrate: the history database is unchanged and the address bar's index is rebuilt at each start. To roll back, turn the feature off (`--disable-features=VietBrowserVietnameseTextMatching`, or a later server-side switch), or drop the two patches.

## Open Questions

- The budgets [P] and the both-ways folding wait for the owner's review. Neither changes the approach: the budgets are numbers in the benchmark, and one-way folding would change only the fold's comparison step.

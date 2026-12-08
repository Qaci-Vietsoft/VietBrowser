# Spec Delta: omnibox

## Purpose

Owns the unified address and search bar: deciding whether input is a URL or a search query, building search requests for the default search engine, and suggesting completions from local history.

## ADDED Requirements

### Requirement: Input classification
The omnibox SHALL classify submitted input as a URL, an internal page address, or a search query, using scheme detection, a public-suffix-aware host check, IP addresses, `localhost`, and ports. Input containing spaces SHALL be a query unless it has an explicit scheme.

#### Scenario: Bare domain
- **WHEN** the user submits `vnexpress.net`
- **THEN** the tab navigates to `https://vnexpress.net/`

#### Scenario: Search phrase
- **WHEN** the user submits `thời tiết Hà Nội`
- **THEN** the tab navigates to the default search engine's results for that phrase

#### Scenario: Single word without suffix
- **WHEN** the user submits `weather`
- **THEN** the input is treated as a search query

#### Scenario: Unknown suffix
- **WHEN** the user submits `example.notarealtld`
- **THEN** the input is treated as a search query

#### Scenario: Localhost with port
- **WHEN** the user submits `localhost:3000`
- **THEN** the tab navigates to `http://localhost:3000/`

#### Scenario: IPv4 address
- **WHEN** the user submits `192.168.1.1`
- **THEN** the tab navigates to that address

#### Scenario: Explicit scheme with spaces
- **WHEN** the user submits `https://example.com/a b`
- **THEN** the input is treated as a URL with the space percent-encoded

#### Scenario: Internationalized domain
- **WHEN** the user submits `tênmiền.vn`
- **THEN** the tab navigates to the punycode form of the host and the omnibox displays the Unicode form

#### Scenario: Confusable mixed-script domain
- **WHEN** the user navigates to a host that mixes scripts (for example Latin and Cyrillic letters)
- **THEN** the omnibox displays the punycode form of the host

### Requirement: Default scheme is HTTPS
When input is classified as a URL without a scheme, the omnibox SHALL use `https`, except for `localhost` and private-network IP addresses, which SHALL use `http`.

#### Scenario: Scheme-less public host
- **WHEN** the user submits `example.com`
- **THEN** the navigation uses `https://example.com/`

### Requirement: Search engine query construction
The omnibox SHALL build search URLs from the default search engine template in settings, percent-encoding the query as UTF-8, and SHALL NOT send the query to any other service.

#### Scenario: Vietnamese query encoding
- **WHEN** the user searches `phở bò`
- **THEN** the request URL contains the UTF-8 percent-encoded query

#### Scenario: Search engine changed
- **GIVEN** the user changed the default search engine
- **WHEN** they submit a query
- **THEN** the new engine's template is used

### Requirement: History suggestions
While the user types, the omnibox SHALL show up to 8 suggestions drawn from local browsing history (ranked by match quality, visit count, and recency) plus a search-for-input entry, matching Vietnamese text regardless of diacritics and letter case.

#### Scenario: Diacritic-insensitive match
- **GIVEN** history contains a page titled `Đà Nẵng - Wikipedia`
- **WHEN** the user types `da nang`
- **THEN** that page appears among the suggestions

#### Scenario: Inline autocomplete
- **GIVEN** the user often visits `https://vnexpress.net/`
- **WHEN** the user types `vnex`
- **THEN** the omnibox inline-completes to `vnexpress.net` with the completion selected

#### Scenario: Backspace cancels autocomplete
- **GIVEN** an inline completion is shown
- **WHEN** the user presses Backspace
- **THEN** the completion is removed and not reapplied for the same input

#### Scenario: Suggestions stay local
- **WHEN** the user types in the omnibox
- **THEN** no network request containing the typed text is made

#### Scenario: Suggestion latency
- **GIVEN** 100,000 history entries
- **WHEN** the user types a character
- **THEN** suggestions update within the measured suggestion budget recorded in the performance baseline

### Requirement: Omnibox display
When not editing, the omnibox SHALL show the committed URL of the active tab, emphasizing the registrable domain, and SHALL show the full URL when focused.

#### Scenario: Display emphasis
- **GIVEN** the tab is on `https://accounts.example.com.vn/login?x=1`
- **WHEN** the omnibox is not focused
- **THEN** `example.com.vn` is visually emphasized

#### Scenario: Pending navigation does not spoof
- **GIVEN** a page starts navigating to another site but has not committed
- **WHEN** the omnibox is not focused
- **THEN** the omnibox keeps showing the committed URL, not the pending one

### Requirement: Keyboard interaction
The omnibox SHALL support arrow keys to move through suggestions, Enter to submit, Alt+Enter to submit in a new tab, Escape to restore the committed URL, and Shift+Delete to remove a highlighted history suggestion.

#### Scenario: Escape restores
- **GIVEN** the user typed text in the omnibox
- **WHEN** the user presses Escape twice
- **THEN** the omnibox shows the committed URL and focus returns to the page

#### Scenario: Remove suggestion
- **GIVEN** a history suggestion is highlighted
- **WHEN** the user presses Shift+Delete
- **THEN** the corresponding history entry is deleted and the suggestion disappears

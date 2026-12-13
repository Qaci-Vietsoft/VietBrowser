# Spec Delta

## Purpose

Defines how VietBrowser compares Vietnamese text typed by the user with the titles and addresses of visited pages, so that text typed with or without marks finds the same pages, in the address bar's history suggestions and in history search, within set latency budgets.

## ADDED Requirements

### Requirement: Folded comparison of Vietnamese text
When this capability compares typed text with page text, the system SHALL treat as equal two texts that differ only in case, in Unicode normalization form, in Vietnamese tone and vowel marks, or in `đ`/`Đ` against `d`/`D`. Marks that Vietnamese does not use SHALL still count.

#### Scenario: Tone and vowel marks ignored
- **GIVEN** history contains a page titled `Hướng dẫn nấu phở`
- **WHEN** the user searches history for `huong dan nau pho`
- **THEN** that page is found

#### Scenario: Letter đ folded
- **GIVEN** history contains a page titled `Đường sách Đà Lạt`
- **WHEN** the user searches history for `duong sach da lat`
- **THEN** that page is found

#### Scenario: Marked query finds unmarked title
- **GIVEN** history contains a page titled `Ha Noi travel guide`
- **WHEN** the user searches history for `Hà Nội`
- **THEN** that page is found

#### Scenario: Marks that Vietnamese does not use
- **GIVEN** history contains a page titled `Müller Ölçüm` and no other page with these words
- **WHEN** the user searches history for `muller olcum`
- **THEN** no page is found, as in Chromium

### Requirement: Address-bar suggestions from history ignore marks
The address bar's suggestions from browsing history SHALL match page titles and addresses with the folded comparison, and SHALL highlight in each suggestion's title the words that matched, whether or not they carry marks.

#### Scenario: Unmarked typing finds a marked title
- **GIVEN** history contains a recent visit to a page titled `Đà Nẵng – Wikipedia tiếng Việt`
- **WHEN** the user types `da nang` in the address bar
- **THEN** that page is among the suggestions
- **AND** `Đà` and `Nẵng` are highlighted in its title

#### Scenario: Marked typing finds an unmarked title
- **GIVEN** history contains a recent visit to a page titled `Da Nang travel guide`
- **WHEN** the user types `đà nẵng` in the address bar
- **THEN** that page is among the suggestions

#### Scenario: Marked typing finds an unmarked address
- **GIVEN** history contains a recent visit to `https://example.test/du-lich/da-nang` with a title that does not contain `nẵng`
- **WHEN** the user types `nẵng` in the address bar
- **THEN** that page is among the suggestions

### Requirement: Inline completion stays literal
The address bar SHALL complete an address inline only when the typed text, ignoring case, is the start of that address letter for letter, as in Chromium. Folding SHALL NOT cause an inline completion or change the text shown in the address bar.

#### Scenario: Marked typing does not complete an unmarked address
- **GIVEN** the user has typed `da.vn` in the address bar and visited it several times
- **WHEN** the user types `đà`
- **THEN** the address bar shows `đà` with no inline completion
- **AND** pressing Enter does not open `da.vn`

#### Scenario: Literal completion kept
- **GIVEN** the user often visits `https://vnexpress.net/`
- **WHEN** the user types `vnex`
- **THEN** the address bar completes inline to `vnexpress.net`, as in Chromium

### Requirement: History search ignores marks
Searching on the history page SHALL match page titles and addresses with the folded comparison, and SHALL highlight in each result's title the text that matched the search, whether or not it carries marks.

#### Scenario: Unmarked search finds a marked title
- **GIVEN** history contains a page titled `Đà Nẵng – Wikipedia tiếng Việt`
- **WHEN** the user searches the history page for `da nang`
- **THEN** that page is listed
- **AND** `Đà Nẵng` is highlighted in its title

#### Scenario: Marked search finds an unmarked address
- **GIVEN** history contains a page at `https://example.test/du-lich/da-nang` with a title that does not contain `nẵng`
- **WHEN** the user searches the history page for `nẵng`
- **THEN** that page is listed

### Requirement: Decomposed and precomposed text are the same
The system SHALL find, highlight and show a page whose title is stored in decomposed Unicode form (base letters followed by combining marks) exactly as it does a page whose title is stored precomposed, in both the address bar and history search.

#### Scenario: Decomposed title found in the address bar
- **GIVEN** history contains a recent visit to a page whose title is `Đà Nẵng` written in decomposed form
- **WHEN** the user types `đà nẵng` in precomposed form, or `da nang`, in the address bar
- **THEN** that page is among the suggestions, with `Đà` and `Nẵng` highlighted

#### Scenario: Decomposed title found in history search
- **GIVEN** history contains a page whose title is `Hướng dẫn nấu phở` written in decomposed form
- **WHEN** the user searches the history page for `hướng dẫn` in precomposed form
- **THEN** that page is listed, with `Hướng dẫn` highlighted

### Requirement: Latency with 100,000 history entries
With 100,000 history entries on the Linux reference machine, the p95 time of an address-bar history query and of a history-page search SHALL each be at most 1.25 times that of Chromium's own matching on the same data and build, and at most 50 ms and 1,000 ms respectively. Building the address bar's history index SHALL take at most 1.25 times as long as Chromium's own.

#### Scenario: Address-bar history query
- **GIVEN** a profile with 100,000 history entries, a quarter of them with Vietnamese titles
- **WHEN** a fixed set of at least 200 address-bar queries, with and without marks, is run with folding on and with folding off
- **THEN** the p95 query time with folding on is at most 1.25 times the p95 with folding off, and at most 50 ms

#### Scenario: History-page search
- **GIVEN** the same profile
- **WHEN** a fixed set of at least 50 two-word history searches is run with folding on and with folding off
- **THEN** the p95 search time with folding on is at most 1.25 times the p95 with folding off, and at most 1,000 ms

#### Scenario: History index at start-up
- **GIVEN** the same profile
- **WHEN** the address bar's history index is built from the history database, 10 times with folding on and 10 times with folding off
- **THEN** the median build time with folding on is at most 1.25 times the median with folding off

### Requirement: Folding can be turned off
Folding SHALL be controlled by a feature that is on by default. With the feature off, matching in the address bar and on the history page SHALL behave as in Chromium.

#### Scenario: Folding turned off
- **GIVEN** folding is turned off and history contains a page titled `Đà Nẵng`
- **WHEN** the user types `da nang` in the address bar or searches the history page for it
- **THEN** that page is not found through its title, as in Chromium

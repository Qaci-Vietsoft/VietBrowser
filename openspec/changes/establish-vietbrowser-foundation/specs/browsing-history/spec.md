# Spec Delta: browsing-history

## Purpose

Owns the local record of pages the user visited: what is recorded, how it is listed and searched (including Vietnamese diacritic-insensitive search), and how users delete it.

## ADDED Requirements

### Requirement: Record visits
The system SHALL record a history visit for each committed top-level navigation of web content to an `http` or `https` URL, storing URL, title, visit time, and transition type, and SHALL update the title when the page title changes.

#### Scenario: Visit recorded
- **WHEN** a tab commits a navigation to `https://example.com/`
- **THEN** history contains a visit for that URL with the current time

#### Scenario: Title updated after load
- **GIVEN** a page committed with an empty title
- **WHEN** the page sets its title to `Trang chủ`
- **THEN** the history entry's title becomes `Trang chủ`

#### Scenario: Excluded navigations
- **WHEN** a navigation fails, is a subframe navigation, targets an internal page, or is a `data:` or `about:` URL
- **THEN** no history visit is recorded

#### Scenario: Reload does not inflate count
- **WHEN** the user reloads a page
- **THEN** the visit is recorded with a reload transition and does not increase the typed-visit count

### Requirement: Durable local storage
History SHALL be stored only on the local device in the user's application data directory, SHALL survive application restarts and crashes with at most the last two seconds of visits lost, and SHALL NOT be transmitted to any network service.

#### Scenario: Crash durability
- **GIVEN** the user visited a page five seconds ago
- **WHEN** the application process is killed
- **THEN** after restart the visit is present in history

#### Scenario: Corrupted database
- **GIVEN** the history database file is corrupted
- **WHEN** the application starts
- **THEN** the corrupted file is preserved under a backup name, a new empty history database is created, and the user is notified
- **AND** browsing continues to work

### Requirement: History page
The system SHALL provide an internal history page listing visits grouped by day, newest first, with title, URL host, and time, and opening an entry SHALL navigate to it.

#### Scenario: Grouped listing
- **GIVEN** visits from today and yesterday
- **WHEN** the user opens the history page
- **THEN** visits appear under "Today" and "Yesterday" headings in the current UI language

### Requirement: Search history
The history page SHALL support full-text search across titles and URLs that is case-insensitive and Vietnamese diacritic-insensitive, including treating `đ` and `Đ` as equivalent to `d`.

#### Scenario: Diacritics ignored
- **GIVEN** history contains `Hướng dẫn nấu phở`
- **WHEN** the user searches `huong dan nau pho`
- **THEN** that entry is returned

#### Scenario: Letter đ folded
- **GIVEN** history contains `Đường sách Đà Lạt`
- **WHEN** the user searches `duong sach da lat`
- **THEN** that entry is returned

#### Scenario: Accented query matches unaccented title
- **GIVEN** history contains `Ha Noi travel guide`
- **WHEN** the user searches `Hà Nội`
- **THEN** that entry is returned

#### Scenario: Search performance
- **GIVEN** 100,000 history entries
- **WHEN** the user searches a two-word query
- **THEN** results appear within the measured history-search budget recorded in the performance baseline

#### Scenario: Query syntax is not interpreted
- **WHEN** the user searches text containing quotes, asterisks, or operators such as `OR`
- **THEN** the text is matched literally and no error is shown

### Requirement: Delete history
The system SHALL let the user delete individual entries, all visits to a site, or all history within a time range (last hour, last day, last 7 days, last 4 weeks, all time), and deleted entries SHALL no longer appear in the history page, search results, or omnibox suggestions.

#### Scenario: Delete last hour
- **GIVEN** visits from the last 30 minutes and from yesterday
- **WHEN** the user deletes history for the last hour
- **THEN** only yesterday's visits remain

#### Scenario: Deleted entry not suggested
- **GIVEN** the user deleted all visits to `example.com`
- **WHEN** the user types `exam` in the omnibox
- **THEN** no suggestion for `example.com` appears

#### Scenario: Deleted text not recoverable from search index
- **GIVEN** an entry titled with a unique word was deleted
- **WHEN** the user searches that word
- **THEN** no result is returned

### Requirement: Engine browsing data cleared with history
When the user deletes all history for a time range, the system SHALL offer to also clear the engine's cache and cookies for the same range.

#### Scenario: Clear cookies with history
- **WHEN** the user deletes all-time history and selects the cookies option
- **THEN** the content environment's cookies are cleared and previously signed-in sites show the user as signed out

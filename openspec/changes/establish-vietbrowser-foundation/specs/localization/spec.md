# Spec Delta: localization

## Purpose

Makes the browser usable in Vietnamese and English: localized browser UI and internal pages, locale selection, and correct Vietnamese text entry and display in browser-owned UI.

## ADDED Requirements

### Requirement: Supported UI languages
All browser-owned UI text (chrome, menus, dialogs, internal pages, error and warning pages) SHALL be available in Vietnamese and English, and no user-visible string SHALL be hard-coded outside the translation catalog.

#### Scenario: Catalog completeness
- **WHEN** the localization check runs in the local check or in continuous integration
- **THEN** it fails if any message key is missing in either language or any user-visible literal is found outside the catalog

#### Scenario: Error page language
- **GIVEN** the UI language is Vietnamese
- **WHEN** a navigation fails with an unknown host
- **THEN** the error page text is Vietnamese

### Requirement: Initial language selection
On first run the UI language SHALL be Vietnamese if the operating system's preferred UI languages include Vietnamese before English, and English otherwise. The user SHALL be able to change it in settings.

#### Scenario: Vietnamese operating-system language
- **GIVEN** the operating-system display language is Vietnamese (the Windows display language, or the user's locale settings on Linux)
- **WHEN** the browser runs for the first time
- **THEN** the UI is Vietnamese

#### Scenario: Unsupported OS language
- **GIVEN** the operating-system display language is French
- **WHEN** the browser runs for the first time
- **THEN** the UI is English

### Requirement: Content language preference
The system SHALL send an `Accept-Language` preference to websites matching the UI language with the other supported language as fallback, and SHALL let the user change it in settings.

#### Scenario: Vietnamese preference
- **GIVEN** the UI language is Vietnamese
- **WHEN** a page is requested
- **THEN** the request's language preference lists Vietnamese before English

### Requirement: Vietnamese input in browser UI
Text fields in browser-owned UI SHALL accept Vietnamese input from the operating system's input methods (Windows input methods; IBus and Fcitx on Linux) and common Telex/VNI input tools, including composed input, without dropping or duplicating characters.

#### Scenario: Telex in omnibox
- **GIVEN** a Telex input method is active
- **WHEN** the user types `thowfi tieets` in the omnibox
- **THEN** the omnibox contains `thời tiết`

#### Scenario: Composition not submitted early
- **GIVEN** an input method composition is in progress in the omnibox
- **WHEN** the user presses Enter to confirm the composition
- **THEN** the composition is committed and the omnibox is not submitted

### Requirement: Unicode normalization
Text from browser-owned UI used for search, comparison, or storage SHALL be normalized to Unicode NFC, so that precomposed and decomposed Vietnamese text match.

#### Scenario: Decomposed input matches
- **GIVEN** history contains a title written in precomposed characters
- **WHEN** the user searches the same words typed in decomposed form
- **THEN** the entry is found

### Requirement: Locale-aware formatting
Dates, times, and numbers in browser UI SHALL be formatted according to the UI language.

#### Scenario: Vietnamese date
- **GIVEN** the UI language is Vietnamese
- **WHEN** the history page shows a visit date
- **THEN** the date uses Vietnamese formatting

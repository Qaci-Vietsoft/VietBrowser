# Spec Delta: browser-settings

## Purpose

Owns user preferences: their schema, defaults, validation, persistence, and the internal settings page, so that every capability reads and changes preferences in one consistent, safe way.

## ADDED Requirements

### Requirement: Typed settings with defaults
Every setting SHALL have a declared key, type, default value, and validation rule. Reading an unset setting SHALL return its default.

#### Scenario: Default on first run
- **GIVEN** a fresh installation
- **WHEN** the default search engine setting is read
- **THEN** the declared default is returned

### Requirement: Validation on write
The system SHALL reject a setting change that fails its validation rule, leaving the stored value unchanged and returning an error identifying the setting.

#### Scenario: Invalid home page
- **WHEN** the user sets the home page to `javascript:alert(1)`
- **THEN** the change is rejected and the previous home page remains

#### Scenario: Invalid search template
- **WHEN** a custom search engine template lacks the query placeholder or does not use `https`
- **THEN** the change is rejected with an explanation

### Requirement: Persistence and change notification
Accepted setting changes SHALL be persisted immediately, SHALL survive restart, and SHALL be applied to all open windows without restart unless the setting is declared restart-required, in which case the UI SHALL say so.

#### Scenario: Language change applies live
- **WHEN** the user switches the UI language from English to Vietnamese
- **THEN** all open windows show Vietnamese text without restarting

#### Scenario: Survives restart
- **GIVEN** the user changed the home page
- **WHEN** the application restarts
- **THEN** the new home page is in effect

### Requirement: Settings file resilience
If the stored settings cannot be read or contain values that fail validation, the system SHALL fall back to defaults for the affected settings, keep a backup of the unreadable data, and notify the user, without failing to start.

#### Scenario: Corrupted settings
- **GIVEN** the settings storage is corrupted
- **WHEN** the application starts
- **THEN** the browser opens with default settings and shows a notice that settings were reset

#### Scenario: Settings from newer version
- **GIVEN** the stored settings contain an unknown key written by a newer version
- **WHEN** the current version starts
- **THEN** the unknown key is preserved and ignored

### Requirement: Foundation settings
The system SHALL provide at least these settings: default search engine (from a built-in list including Google, Bing, and Cốc Cốc, plus a custom `https` template), home page, new tab page behavior, UI language, startup behavior (new tab page or home page), and reputation checking (SmartScreen) enablement on platforms that provide a reputation service.

#### Scenario: Built-in search engines
- **WHEN** the user opens the search engine setting
- **THEN** Google, Bing, Cốc Cốc, and a custom option are offered

### Requirement: Settings page
The system SHALL provide an internal settings page for all user-visible settings, with search over setting names in both UI languages and a reset-to-default action per section.

#### Scenario: Find setting by Vietnamese name
- **GIVEN** the UI language is Vietnamese
- **WHEN** the user searches `tìm kiếm` on the settings page
- **THEN** the search engine setting is shown

#### Scenario: Reset section
- **WHEN** the user resets the search section
- **THEN** the search settings return to their defaults

### Requirement: Security-sensitive settings require confirmation
Changing a security-sensitive setting to a less safe value (for example disabling SmartScreen) SHALL require explicit confirmation in the settings page and SHALL be possible only from the settings page.

#### Scenario: Disable SmartScreen
- **WHEN** the user turns SmartScreen off
- **THEN** the user must confirm a warning before the change is saved

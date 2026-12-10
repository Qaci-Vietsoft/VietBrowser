# Spec Delta

## Purpose

Gives VietBrowser a complete Vietnamese and English interface. Covers choosing the first-run language from the operating system, the language preference sent to websites, and Vietnamese text input in the browser's own fields.

## ADDED Requirements

### Requirement: Supported UI languages
VietBrowser SHALL offer Vietnamese and English as its interface languages. Every user-visible string, both those from Chromium and those VietBrowser adds, SHALL be translated in both languages. No other interface language is offered.

#### Scenario: Vietnamese interface is complete
- **WHEN** the interface language is Vietnamese and release verification checks the string catalogs
- **THEN** every user-visible string has a Vietnamese translation, and none falls back to English

#### Scenario: Language list in settings
- **WHEN** the user opens the interface-language setting
- **THEN** only Vietnamese and English are offered

### Requirement: First-run language from the operating system
On first run, the interface language SHALL be Vietnamese if the operating system's preferred languages list Vietnamese before English, and English otherwise.

#### Scenario: Vietnamese Windows
- **GIVEN** Windows with the display language set to Vietnamese
- **WHEN** VietBrowser runs for the first time
- **THEN** its interface is in Vietnamese

#### Scenario: macOS with Vietnamese after French
- **GIVEN** macOS with preferred languages French, then Vietnamese, then English
- **WHEN** VietBrowser runs for the first time
- **THEN** its interface is in Vietnamese

#### Scenario: Unsupported operating-system language
- **GIVEN** an operating system whose preferred languages do not include Vietnamese
- **WHEN** VietBrowser runs for the first time
- **THEN** its interface is in English

### Requirement: Changing the interface language
The user SHALL be able to change the interface language from VietBrowser's settings on every platform. Settings SHALL offer to relaunch the browser to apply the change, and the relaunch SHALL restore the open windows and tabs.

#### Scenario: Switch to English
- **GIVEN** the interface is in Vietnamese and two windows are open
- **WHEN** the user chooses English in settings and accepts the relaunch
- **THEN** the browser restarts in English with the same windows and tabs

### Requirement: Content language preference
Until the user changes it, the system SHALL ask websites for content in the interface language first, with the other supported language as the fallback (`Accept-Language`). The user can change this list in settings.

#### Scenario: Vietnamese preference
- **GIVEN** the interface is Vietnamese and the content-language list is unchanged
- **WHEN** a page is requested
- **THEN** the `Accept-Language` header lists Vietnamese first and English second

### Requirement: Vietnamese input in browser fields
Text fields in the browser's own interface, including the address bar while it shows inline autocomplete, SHALL accept Vietnamese typed with the operating system's input methods, and with Telex or VNI tools such as Unikey and EVKey in their default settings. Characters SHALL NOT be dropped or duplicated, and the user SHALL NOT need to change a tool option to make this work.

#### Scenario: Telex in the address bar with matching history
- **GIVEN** history contains a site whose address begins with the letters the user types
- **WHEN** the user types "việt nam" in the address bar with Unikey in Telex mode, default options
- **THEN** the address bar contains exactly "việt nam" plus any autocomplete suggestion shown as selected text, with no duplicated or lost characters

#### Scenario: Composition in settings search
- **WHEN** the user types "tìm kiếm" in the settings search field with the operating system's Vietnamese input method
- **THEN** the field contains exactly "tìm kiếm", and settings that match it are shown

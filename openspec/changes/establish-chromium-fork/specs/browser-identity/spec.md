# Spec Delta

## Purpose

Defines how VietBrowser presents itself to users and to websites: the product name, icons, version information, its own profile location and the identification sent to websites. A Chromium-based browser must be recognizably VietBrowser without breaking web compatibility.

## ADDED Requirements

### Requirement: Product name in the user interface
The system SHALL present itself as "VietBrowser" in every user-visible place: window and menu titles, the about page, settings, notifications, the dock or taskbar entry, and installed shortcuts. It SHALL NOT present itself as Google Chrome or show Google's product logos. Attribution to Chromium is kept on the about page and in the open-source credits.

#### Scenario: About page
- **WHEN** the user opens the about page
- **THEN** it shows the VietBrowser name and logo, the text "based on Chromium", and a link to the open-source credits

#### Scenario: String audit before release
- **WHEN** release verification checks every user-visible string in Vietnamese and English
- **THEN** no string presents the product as Google Chrome or Chrome
- **AND** the only allowed exceptions are listed in the audit file, such as "Chromium" attribution, "Google" as the name of a search engine or website, and "Chrome Web Store" as the name of that store

### Requirement: Version information
The system SHALL show its own VietBrowser version and the Chromium version it is built from, and SHALL say whether the build is a release or a development build.

#### Scenario: Versions on the about page
- **WHEN** the user opens the about page
- **THEN** it shows the VietBrowser version, the full Chromium version (major.minor.build.patch) and the build type

### Requirement: Separate application identity
The system SHALL install and run as its own application, separate from Google Chrome, Microsoft Edge and Chromium. It has its own application identifier, icon, default-browser registration and user-data directory, so that it can be installed beside them without sharing profiles or settings.

#### Scenario: Installed beside Google Chrome
- **GIVEN** Google Chrome is installed and has a profile
- **WHEN** VietBrowser is installed and started
- **THEN** VietBrowser opens with its own new profile in its own user-data directory
- **AND** the operating system shows separate dock or taskbar entries, and separate default-browser choices, for the two browsers

#### Scenario: Default browser registration
- **WHEN** the user makes VietBrowser the default browser
- **THEN** links from other applications open in VietBrowser
- **AND** Google Chrome's registration and profile are unchanged

### Requirement: Identification sent to websites
The system SHALL send a User-Agent string in the same format as Google Chrome's (reduced User-Agent) for the same Chromium major version and platform, with no added product token. Its User-Agent Client Hints brand list SHALL include "VietBrowser" and "Chromium" with the major version.

#### Scenario: Page reads the user agent
- **WHEN** a page reads `navigator.userAgent`
- **THEN** the value matches Chrome's reduced User-Agent format for that platform and major version

#### Scenario: Page reads the client hints brands
- **WHEN** a page reads `navigator.userAgentData.brands`, or receives the `Sec-CH-UA` header
- **THEN** the list contains "VietBrowser" and "Chromium" with the current major version, plus the GREASE entry Chromium adds

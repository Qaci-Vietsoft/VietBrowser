# Spec Delta

## Purpose

Defines what a new tab shows in VietBrowser: VietBrowser's own page, with a search box, the VietSoft app tiles and short cards about the browser. The page states only what is true of the build, works without any network connection of its own, and follows the VietSoft style in Vietnamese and English.

## ADDED Requirements

### Requirement: VietBrowser's page opens in a new tab
The system SHALL open VietBrowser's own new-tab page in every new tab of a regular profile, whatever the default search engine. The address bar SHALL be empty and focused on that page, as on Chromium's new-tab page.

#### Scenario: New tab with Google as the search engine
- **GIVEN** a regular profile whose default search engine is Google
- **WHEN** the user opens a new tab
- **THEN** VietBrowser's new-tab page is shown, not Chromium's
- **AND** the address bar is empty and has the keyboard focus

#### Scenario: New tab with another search engine
- **GIVEN** a regular profile whose default search engine is not Google and has its own new-tab address
- **WHEN** the user opens a new tab
- **THEN** VietBrowser's new-tab page is shown, and no request goes to the search engine's new-tab address

### Requirement: Overrides of the new-tab page are kept
The system SHALL keep the existing overrides of the new-tab page: an administrator's NewTabPageLocation policy, an extension that replaces the new-tab page, and the incognito new-tab page.

#### Scenario: Administrator sets the new-tab location
- **GIVEN** the NewTabPageLocation policy names a page
- **WHEN** the user opens a new tab
- **THEN** the page the policy names is shown

#### Scenario: Incognito window
- **WHEN** the user opens a new tab in an incognito window
- **THEN** the incognito new-tab page is shown, as in Chromium

### Requirement: Search from the new-tab page
The page SHALL offer a search box that searches with the user's default search engine in the same tab. It SHALL send nothing while the user types. When no default search engine is set, the box SHALL NOT be shown.

#### Scenario: Searching
- **WHEN** the user types "phở hà nội" in the page's search box and presses Enter or chooses "Tìm"
- **THEN** the tab opens the default search engine's results for "phở hà nội"

#### Scenario: Typing sends nothing
- **WHEN** the user types in the page's search box without submitting
- **THEN** the browser makes no request

#### Scenario: Search turned off by policy
- **GIVEN** the DefaultSearchProviderEnabled policy is false
- **WHEN** the user opens a new tab
- **THEN** the page shows no search box

### Requirement: VietSoft app tiles
The page SHALL show the VietSoft app tiles in this order: Store, VietMail, VietCalendar, VietWord, VietCell, VietNotion. Each tile SHALL show the logo from the design source and the app's name. A tile whose app has no address SHALL show "Sắp ra mắt" ("Coming soon"), SHALL NOT be a link, and SHALL NOT take keyboard focus.

#### Scenario: Apps not yet launched
- **GIVEN** no app has an address
- **WHEN** the new-tab page is shown
- **THEN** all six tiles show their logo, their name and "Sắp ra mắt", and none is a link

#### Scenario: App with an address
- **GIVEN** an app has an HTTPS address in the app list
- **WHEN** the new-tab page is shown
- **THEN** that app's tile is a link to its address, without "Sắp ra mắt", and the user can reach it with the Tab key

### Requirement: Cards state only what is true
Each card on the page SHALL describe a feature that works in that build, or a fact about it. The page SHALL NOT show a feature that is unavailable in the build, such as tracker blocking or sync, as on or as coming.

#### Scenario: Cards in this build
- **WHEN** the new-tab page is shown in a build without tracker blocking or sync
- **THEN** it shows the incognito card and the device-only data card, and no card or label about tracker blocking or sync

#### Scenario: Opening an incognito window from its card
- **WHEN** the user chooses the incognito card
- **THEN** an incognito window opens

#### Scenario: Shortcut shown for the platform
- **WHEN** the incognito card is shown
- **THEN** it shows Ctrl + Shift + N on Windows and Linux, and ⌘ ⇧ N on macOS

### Requirement: No network request from the new-tab page
The page SHALL load every resource from inside the browser, and SHALL make no network request of its own. Its Content Security Policy SHALL allow scripts, styles, fonts and images from the page itself and Chromium's shared WebUI resources only, with no connections and no inline styles or scripts.

#### Scenario: Opening the page
- **WHEN** the user opens a new tab and the page finishes loading
- **THEN** no network request has been made

#### Scenario: Strict content policy
- **WHEN** the browser serves the new-tab page
- **THEN** its Content Security Policy contains no `unsafe-inline` and no connection source

### Requirement: New-tab page in VietSoft style
The page SHALL use the VietSoft colour tokens and the Be Vietnam Pro font, in light and dark mode following the browser's colour scheme. Its text SHALL meet 4.5:1 contrast, and its focus indicators and control boundaries 3:1. Every control reached with the keyboard SHALL show a visible focus outline.

#### Scenario: Light and dark mode
- **WHEN** the page is shown in light mode and then in dark mode
- **THEN** its colours are the VietSoft light and dark tokens, and its text is set in Be Vietnam Pro

#### Scenario: Keyboard focus
- **WHEN** the user moves through the page with the Tab key
- **THEN** the search box, the "Tìm" button and the incognito card each show a visible focus outline in turn

#### Scenario: Contrast
- **WHEN** verification computes the page's text, boundary and focus colour pairs in light and dark mode
- **THEN** every pair meets its minimum ratio

### Requirement: New-tab page in Vietnamese and English
The page's text SHALL come in Vietnamese and English, following the browser's interface language. It SHALL use the words the browser's menus use for the same things.

#### Scenario: Vietnamese interface
- **GIVEN** the browser's interface language is Vietnamese
- **WHEN** the new-tab page is shown
- **THEN** its tab title is "Thẻ mới", the search button says "Tìm", and the incognito card says "Cửa sổ ẩn danh"

#### Scenario: English interface
- **GIVEN** the browser's interface language is English
- **WHEN** the new-tab page is shown
- **THEN** its tab title is "New Tab", the search button says "Search", and the tiles say "Coming soon"

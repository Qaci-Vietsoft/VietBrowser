# Spec Delta

## Purpose

Defines how the addresses of the browser's own pages appear to users: shown, typed, suggested and copied as `vietbrowser://` addresses, while the pages keep their Chromium `chrome://` addresses inside the browser, and websites still cannot open them.

## ADDED Requirements

### Requirement: VietBrowser address in the address bar
The system SHALL show the address of every built-in page in the address bar with the scheme `vietbrowser://` in place of `chrome://`, keeping the rest of the address (host, path, query and fragment). It SHALL give screen readers the same text. Addresses of other pages SHALL be shown as before.

#### Scenario: Settings
- **WHEN** the user opens Settings from the menu
- **THEN** the address bar shows `vietbrowser://settings`
- **AND** after the user opens Privacy and security, it shows `vietbrowser://settings/privacy`

#### Scenario: What a screen reader is given
- **GIVEN** the Extensions page is open
- **WHEN** a screen reader reads the address bar
- **THEN** its value is `vietbrowser://extensions`

#### Scenario: Other pages
- **WHEN** the user opens `https://vnexpress.net/`, a file on the computer, or `about:blank`
- **THEN** the address bar shows them exactly as before this change

### Requirement: Typing a VietBrowser address
The system SHALL open the built-in page when the user types its `vietbrowser://` address in the address bar. Typed `chrome://` and `about:` addresses SHALL keep working, and the page they open SHALL be shown with its `vietbrowser://` address.

#### Scenario: Typed address
- **WHEN** the user types `vietbrowser://extensions` in the address bar and presses Enter
- **THEN** the Extensions page opens
- **AND** the address bar shows `vietbrowser://extensions`

#### Scenario: Older forms
- **WHEN** the user types `chrome://history`, or `about:history`, and presses Enter
- **THEN** the History page opens
- **AND** the address bar shows `vietbrowser://history`

#### Scenario: Unknown page
- **WHEN** the user types `vietbrowser://no-such-page` and presses Enter
- **THEN** the browser shows the same "page not found" page that `chrome://no-such-page` shows
- **AND** nothing is sent to the search engine

### Requirement: Suggestions with VietBrowser addresses
The system SHALL list built-in pages in the address bar's suggestions with their `vietbrowser://` addresses, and SHALL NOT suggest a `chrome://` address.

#### Scenario: Partial address
- **WHEN** the user types `vietbrowser://sett` in the address bar
- **THEN** `vietbrowser://settings` is among the suggestions
- **AND** no suggestion starts with `chrome://`

### Requirement: Copying a VietBrowser address
The system SHALL copy a built-in page's address from the address bar as its `vietbrowser://` address.

#### Scenario: Copy and paste
- **GIVEN** the Settings page is open
- **WHEN** the user selects the whole address and copies it
- **THEN** the clipboard holds `vietbrowser://settings/`, the whole address, as a web page's address is copied with its last "/" (`https://vnexpress.net/`)
- **AND** pasting it into the address bar of a new tab and pressing Enter opens Settings

### Requirement: Short names for VietBrowser's own pages
The system SHALL give VietBrowser's own built-in pages short addresses without the "vietbrowser-" prefix of their Chromium addresses: the Health page is `vietbrowser://health` and the page summary is `vietbrowser://summary`. These addresses SHALL be shown, typed, suggested and copied as other built-in addresses are.

#### Scenario: Health page
- **WHEN** the user presses "Xem chi tiết" in the Health panel
- **THEN** the Health page opens and the address bar shows `vietbrowser://health`

#### Scenario: Typed short name
- **WHEN** the user types `vietbrowser://health` and presses Enter
- **THEN** the Health page opens

#### Scenario: Chromium address of an own page
- **WHEN** the user types `chrome://vietbrowser-health` and presses Enter
- **THEN** the Health page opens and the address bar shows `vietbrowser://health`

### Requirement: Not opened from websites
The system SHALL treat a `vietbrowser://` address requested by a website as it treats a `chrome://` address: the built-in page SHALL NOT open, and the operating system SHALL NOT be asked to open the address.

#### Scenario: Link on a website
- **GIVEN** a website has a link to `vietbrowser://settings`
- **WHEN** the user clicks it
- **THEN** Settings does not open
- **AND** no dialog asks to open another application

#### Scenario: Script on a website
- **WHEN** a website's script sets `location.href` to `vietbrowser://settings`, or calls `window.open` with it
- **THEN** Settings does not open
- **AND** no dialog asks to open another application

### Requirement: VietBrowser addresses in the interface text
The system SHALL show `vietbrowser://` wherever its interface text, in English and Vietnamese, shows a built-in page's address to the user. Links inside that text SHALL still open the page they open now.

#### Scenario: Text naming an address
- **WHEN** the user reads Chromium's text that tells them to open the Extensions page by its address
- **THEN** it reads "vietbrowser://extensions", in English and in Vietnamese

#### Scenario: Link inside a text
- **WHEN** the user opens a debug page while debug pages are off, and follows the link "vietbrowser://chrome-urls" in the text that says where to turn them on
- **THEN** the page listing the built-in pages opens and the address bar shows an address that starts with `vietbrowser://chrome-urls`

#### Scenario: String audit before release
- **WHEN** release verification checks every user-visible string in Vietnamese and English
- **THEN** no string shows a `chrome://` address outside a link's target

### Requirement: Built-in pages keep their addresses inside the browser
The system SHALL keep the `chrome://` addresses of built-in pages wherever they are not shown to the user, so that extensions, policies and stored data behave as in Chromium.

#### Scenario: Extension reads the address
- **GIVEN** an extension with the "tabs" permission
- **WHEN** it reads the address of a tab showing Settings
- **THEN** the address is `chrome://settings/`

#### Scenario: Policy that blocks a page
- **GIVEN** a policy blocks `chrome://settings`
- **WHEN** the user types `vietbrowser://settings` and presses Enter
- **THEN** the page is blocked as it is for `chrome://settings`

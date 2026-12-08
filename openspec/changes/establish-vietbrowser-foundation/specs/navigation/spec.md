# Spec Delta: navigation

## Purpose

Owns moving a tab between pages: navigating to URLs, back/forward/reload/stop/home, reporting load state, showing error pages, and handling links to external applications.

## ADDED Requirements

### Requirement: Navigate to URL
The system SHALL navigate the active tab to a URL produced by the omnibox or by an internal action, and SHALL only allow web content tabs to navigate to `http`, `https`, `data` (for top-level images and text only), and `about:blank` targets, plus local files opened explicitly by the user.

#### Scenario: Navigate to https URL
- **WHEN** the omnibox submits `https://example.com/`
- **THEN** the active tab loads that URL and the omnibox shows it after commit

#### Scenario: Script URL from omnibox
- **WHEN** the omnibox submits text beginning with `javascript:`
- **THEN** no script runs and the text is treated as a search query

#### Scenario: Top-level data URL with HTML
- **WHEN** a page attempts a top-level navigation to a `data:text/html` URL
- **THEN** the navigation is blocked

### Requirement: History navigation controls
The system SHALL provide back, forward, reload, hard reload (bypassing cache), stop, and home actions for the active tab, and SHALL enable back and forward only when the tab has corresponding session history.

#### Scenario: Back and forward
- **GIVEN** a tab that visited page 1 then page 2
- **WHEN** the user presses back
- **THEN** page 1 is shown and forward becomes enabled

#### Scenario: Fresh tab
- **WHEN** a new tab is opened
- **THEN** back and forward are disabled

#### Scenario: Stop loading
- **GIVEN** a page is loading
- **WHEN** the user presses stop
- **THEN** loading halts and the reload button replaces the stop button

#### Scenario: Home
- **GIVEN** the home page setting is a valid URL
- **WHEN** the user presses home
- **THEN** the active tab navigates to the home page

### Requirement: Load state reporting
The system SHALL report for each tab whether it is idle, loading, or failed, and SHALL display a loading indicator in the tab and a progress indicator for the active tab while loading.

#### Scenario: Loading indicator
- **WHEN** a navigation starts
- **THEN** the tab shows a loading indicator until the navigation completes or fails

#### Scenario: Same-document navigation
- **WHEN** a page changes its URL fragment or uses the history API without a document load
- **THEN** the omnibox URL updates and back becomes enabled without showing a loading indicator

### Requirement: Navigation error pages
When a navigation fails (DNS failure, connection refused, timeout, no network), the system SHALL show a localized browser error page describing the error class and offering retry, while keeping the attempted URL in the omnibox.

#### Scenario: Unknown host
- **WHEN** the user navigates to a host that does not resolve
- **THEN** an error page explains the address could not be found and offers retry

#### Scenario: Offline
- **GIVEN** the device has no network connectivity
- **WHEN** the user navigates to a URL
- **THEN** an offline error page is shown and retry succeeds once connectivity returns

#### Scenario: Error page cannot be spoofed as success
- **WHEN** an error page is shown
- **THEN** the omnibox shows the attempted URL and the security indicator does not show a secure state

### Requirement: External protocol handling
When web content requests a URL with a scheme handled by another application (for example `mailto:`), the system SHALL ask the user for confirmation in browser-owned UI naming the requesting origin and the target application before launching it, and SHALL never launch without a user gesture.

#### Scenario: mailto link clicked
- **WHEN** the user clicks a `mailto:` link
- **THEN** the browser asks whether to open the default mail application and launches it only on confirmation

#### Scenario: Scheme launch without gesture
- **WHEN** a page script redirects to an external scheme without a user gesture
- **THEN** no application is launched and no prompt is shown

#### Scenario: Dangerous scheme
- **WHEN** a page requests a scheme on the project's blocked list (for example `file:` from a web origin or `ms-msdt:`)
- **THEN** the request is blocked without prompting

### Requirement: Downloads before download management
Until download management is specified, the system SHALL let downloads proceed with the engine's default download experience, saving to the user's Downloads folder, and SHALL NOT open or execute downloaded files automatically.

#### Scenario: File download
- **WHEN** a page triggers a file download
- **THEN** the file is saved to the user's Downloads folder and is not opened automatically

### Requirement: Browser-owned script dialogs
JavaScript alert, confirm, and prompt dialogs SHALL be shown as browser-owned UI identifying the requesting origin, scoped to the tab, and SHALL NOT block other tabs or the browser chrome.

#### Scenario: Alert in background tab
- **GIVEN** a background tab calls alert
- **WHEN** the user stays on the active tab
- **THEN** the active tab and chrome remain fully usable and the alert appears when the background tab is activated

#### Scenario: Dialog shows origin
- **WHEN** a page calls confirm
- **THEN** the dialog names the page's origin

# Spec Delta: tab-management

## Purpose

Owns the tab model of each browser window: creating, activating, reordering, and closing tabs, handling pages that open new windows, and reopening recently closed tabs within a session.

## ADDED Requirements

### Requirement: Create tab
The system SHALL create a new tab in the current window, positioned after the active tab, activated, showing the new tab page with focus in the omnibox.

#### Scenario: New tab command
- **GIVEN** a window with tabs A (active) and B
- **WHEN** the user invokes the new tab command
- **THEN** the tab order is A, new tab, B
- **AND** the new tab is active and the omnibox has focus

#### Scenario: New tab creation fails
- **GIVEN** the engine cannot create a web view
- **WHEN** the user invokes the new tab command
- **THEN** no empty or broken tab remains in the tab strip
- **AND** the user sees an error notice

### Requirement: Tab identity and state
Each tab SHALL have a unique identifier for the session and SHALL expose its title, URL, favicon, loading state, back/forward availability, and connection-security state to the browser chrome.

#### Scenario: State updates on navigation
- **WHEN** a tab finishes loading a page
- **THEN** the chrome shows that tab's new title, favicon, URL, and security state

#### Scenario: Missing title
- **GIVEN** a page with no title element
- **WHEN** it loads
- **THEN** the tab shows the page's host as its title

### Requirement: Activate tab
The system SHALL activate a tab when the user selects it, showing its content and updating the omnibox and navigation controls to that tab's state.

#### Scenario: Switch tab preserves omnibox edits
- **GIVEN** the user typed unsubmitted text in the omnibox of tab A
- **WHEN** the user switches to tab B and back to tab A
- **THEN** tab A's omnibox shows the unsubmitted text

### Requirement: Reorder tabs
The system SHALL allow tabs to be reordered within a window by drag and drop and by keyboard commands.

#### Scenario: Drag reorder
- **GIVEN** tabs A, B, C
- **WHEN** the user drags C before A
- **THEN** the order is C, A, B and the active tab is unchanged

### Requirement: Close tab
The system SHALL close a tab on request, release its resources, and activate the tab to its right, or to its left when it was the rightmost.

#### Scenario: Close active middle tab
- **GIVEN** tabs A, B (active), C
- **WHEN** the user closes B
- **THEN** C becomes active

#### Scenario: Close rightmost active tab
- **GIVEN** tabs A, B, C (active)
- **WHEN** the user closes C
- **THEN** B becomes active

#### Scenario: Page blocks unload
- **GIVEN** a page registered a before-unload handler
- **WHEN** the user closes its tab
- **THEN** the browser shows a browser-owned confirmation, and the tab closes only if the user confirms

### Requirement: New window requests from pages
When a page requests a new window (link with a new-window target or a script window-open), the system SHALL open it as a new tab adjacent to the opener while preserving the opener relationship required by the page. Script-initiated requests without a user gesture SHALL be blocked and indicated.

#### Scenario: Link with new-window target
- **WHEN** the user clicks a link targeting a new window
- **THEN** a new tab opens to the right of the current tab and loads the link

#### Scenario: Opener relationship preserved
- **GIVEN** a page opens a sign-in popup via script in response to a click
- **WHEN** the popup posts a message to its opener
- **THEN** the opener receives the message

#### Scenario: Popup without user gesture
- **WHEN** a page calls window-open without a user gesture
- **THEN** no tab opens and the chrome shows a blocked-popup indicator for that tab

### Requirement: Reopen closed tab
The system SHALL keep a list of at least the 25 most recently closed tabs per session with their URL and title, and SHALL reopen the most recent one on the reopen command at its previous position when possible.

#### Scenario: Reopen
- **GIVEN** the user closed a tab showing page P
- **WHEN** the user invokes reopen closed tab
- **THEN** a tab opens at P in the same window

#### Scenario: Nothing to reopen
- **GIVEN** no tab was closed in this session
- **WHEN** the user invokes reopen closed tab
- **THEN** nothing happens and no error is shown

#### Scenario: Internal page in closed list
- **GIVEN** the user closed a tab showing the internal settings page
- **WHEN** it is reopened
- **THEN** it opens in the privileged environment, not the web content environment

### Requirement: Responsiveness with many tabs
The system SHALL keep the browser chrome responsive with at least 50 open tabs across windows, measured by the tab switch and input latency markers.

#### Scenario: Fifty tabs open
- **GIVEN** 50 tabs with typical pages are open across two windows
- **WHEN** the automated test switches between tabs
- **THEN** every tab switch completes and the chrome accepts input within the measured tab-switch budget recorded in the performance baseline

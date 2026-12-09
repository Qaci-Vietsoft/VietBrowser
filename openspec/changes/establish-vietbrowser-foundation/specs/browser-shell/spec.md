# Spec Delta: browser-shell

## Purpose

Owns the application lifecycle, browser windows, the layout of the browser chrome around web content, keyboard shortcuts, and the instrumentation used to measure start-up and responsiveness.

## ADDED Requirements

### Requirement: Single application instance
The system SHALL run at most one application instance per operating-system user session. Launching the application again, or opening a URL through the operating system while it runs, SHALL be forwarded to the running instance.

#### Scenario: Second launch
- **GIVEN** the browser is running with one window
- **WHEN** the user launches the application again
- **THEN** the running instance opens a new window and no second process tree is created

#### Scenario: URL passed on launch while running
- **GIVEN** the browser is running
- **WHEN** the operating system launches the application with an `https` URL argument
- **THEN** the running instance opens the URL in a new tab of the most recently focused window

#### Scenario: Unsafe launch argument
- **WHEN** the application is launched with an argument using a scheme other than `http`, `https`, or a local file path
- **THEN** the argument is ignored and recorded in the diagnostics log

### Requirement: Browser windows
The system SHALL support multiple browser windows, each with its own tab strip and at least one tab. Closing the last tab of a window SHALL close the window.

#### Scenario: Open new window
- **WHEN** the user invokes the new window command
- **THEN** a new window opens with one tab showing the new tab page

#### Scenario: Close last tab
- **GIVEN** a window with one tab
- **WHEN** the user closes that tab
- **THEN** the window closes

### Requirement: Browser chrome layout
Each window SHALL display a tab strip, navigation controls (back, forward, reload/stop, home), the omnibox, a connection-security indicator, and a menu, laid out so that web content never overlaps or covers them.

#### Scenario: Content cannot cover chrome
- **GIVEN** a page that requests fullscreen-like layout through CSS positioning
- **WHEN** the page renders
- **THEN** the page is confined to the content area and the browser chrome remains visible

#### Scenario: Overlay UI above content
- **WHEN** the omnibox suggestion list or the browser menu opens
- **THEN** it is drawn above the web content area and is fully visible and clickable

#### Scenario: Window resize
- **WHEN** the user resizes a window
- **THEN** the content area resizes to fill the space below the chrome with no gaps or overlaps

### Requirement: Fullscreen exit affordance
When web content enters fullscreen, the system SHALL display a browser-owned notice naming the page's origin and how to exit, and SHALL exit fullscreen on the Escape key.

#### Scenario: Page enters fullscreen
- **WHEN** a page requests fullscreen
- **THEN** a browser notice shows the origin and the exit key for at least three seconds

#### Scenario: Exit with Escape
- **GIVEN** a page is fullscreen
- **WHEN** the user presses Escape
- **THEN** the window leaves fullscreen and the chrome is visible again

### Requirement: Keyboard shortcuts
The system SHALL provide keyboard shortcuts for new tab, close tab, reopen closed tab, next/previous tab, select tab 1-8 and last tab, new window, focus omnibox, reload, hard reload, back, forward, and stop, consistent with common desktop browser conventions on Windows and Linux.

#### Scenario: Focus omnibox
- **GIVEN** focus is inside a web page
- **WHEN** the user presses Ctrl+L
- **THEN** focus moves to the omnibox with its text selected

#### Scenario: Shortcut while page captures keys
- **GIVEN** a page that handles all keydown events
- **WHEN** the user presses Ctrl+T
- **THEN** a new tab opens

### Requirement: Graceful shutdown
When the last window closes or the user exits, the system SHALL persist pending history and settings writes, release web views, and terminate engine processes before the application exits.

#### Scenario: Exit with pending writes
- **GIVEN** a history entry was recorded less than one second before exit
- **WHEN** the user exits the application
- **THEN** after the next launch that entry is present in history

#### Scenario: Engine processes terminated
- **WHEN** the application exits normally
- **THEN** no engine processes started by the application remain running ten seconds later

### Requirement: Performance instrumentation
The system SHALL record timing markers for process start, first window shown, omnibox ready for input, tab creation, and first content paint per navigation, and SHALL make them available in the diagnostics log and to automated tests.

#### Scenario: Start-up markers recorded
- **WHEN** the application starts and the user can type in the omnibox
- **THEN** the diagnostics log contains process-start, window-shown, and omnibox-ready markers with monotonic timestamps

#### Scenario: Markers disabled from network
- **WHEN** timing markers are recorded
- **THEN** they are stored locally only and are not transmitted to any network service

### Requirement: Diagnostics without personal data
The diagnostics log SHALL be stored locally, rotated by size, and SHALL NOT contain full URLs with query strings, page content, form data, or credentials.

#### Scenario: URL redaction
- **GIVEN** a navigation to a URL containing a query string
- **WHEN** a diagnostics entry about that navigation is written
- **THEN** the entry contains at most the scheme and host

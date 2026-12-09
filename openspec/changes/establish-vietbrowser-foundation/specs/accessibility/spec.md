# Spec Delta: accessibility

## Purpose

Ensures the browser chrome and internal pages are fully operable by keyboard and exposed correctly to screen readers and other assistive technology.

## ADDED Requirements

### Requirement: Keyboard operability
Every control in the browser chrome and internal pages SHALL be reachable and operable with the keyboard alone, with a visible focus indicator and a logical focus order. A shortcut SHALL move focus between the chrome and web content.

#### Scenario: Tab strip by keyboard
- **WHEN** the user moves focus to the tab strip with the keyboard
- **THEN** arrow keys move between tabs, Enter activates a tab, and the close action is reachable

#### Scenario: Focus to content and back
- **GIVEN** focus is in the omnibox
- **WHEN** the user presses F6 repeatedly
- **THEN** focus cycles between the toolbar, the tab strip, and the web content

### Requirement: Assistive technology exposure
Browser chrome controls SHALL expose an accessible name, role, and state (for example selected tab, loading, disabled) to the platform accessibility API (UI Automation on Windows, AT-SPI on Linux) in the current UI language, and web content accessibility SHALL remain exposed by the engine.

#### Scenario: Screen reader announces tab
- **GIVEN** a screen reader is running
- **WHEN** focus moves to a loading tab titled "Tin tức"
- **THEN** the screen reader announces the tab's title, its selected state, and that it is loading

#### Scenario: Web content readable
- **GIVEN** a screen reader is running
- **WHEN** focus moves into a web page
- **THEN** the page's content is read by the screen reader

### Requirement: Visual accessibility
Browser chrome SHALL meet WCAG 2.2 AA contrast for text and controls, SHALL follow the operating system's high-contrast and text-scaling settings (on Windows, contrast themes and text size), and SHALL remain usable at 200% text scaling.

#### Scenario: High contrast mode
- **GIVEN** Windows high contrast mode is on
- **WHEN** the browser is open
- **THEN** the chrome uses system high-contrast colors

#### Scenario: Large text
- **GIVEN** Windows text scaling is 200%
- **WHEN** the browser is open
- **THEN** chrome text is enlarged and no control is clipped or unreachable

### Requirement: Automated accessibility checks
The local check, and continuous integration when available, SHALL run automated accessibility checks on the browser chrome and internal pages and SHALL fail on violations of critical or serious severity.

#### Scenario: Missing label fails build
- **GIVEN** a chrome button without an accessible name
- **WHEN** the accessibility check runs
- **THEN** the check fails and names the control

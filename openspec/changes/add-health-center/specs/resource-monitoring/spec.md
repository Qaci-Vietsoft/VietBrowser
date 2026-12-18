# Spec Delta

## Purpose

Defines which resource values the Health panel and page show for the computer, the browser, its tabs and extensions, how fresh they are, and the limits on the feature's own cost and on what it keeps or sends.

## ADDED Requirements

### Requirement: Values for the computer
The system SHALL show, for the whole computer: CPU use in percent; memory in use and total; free space on the disk that holds the profile; and, when the computer has a battery, its level, whether it is charging, and the time left when the operating system reports it. It SHALL NOT list other applications or their processes.

#### Scenario: Laptop on battery
- **GIVEN** a Windows or macOS laptop running on battery
- **WHEN** the user opens the panel
- **THEN** it shows CPU, memory, free disk space and the battery level with "không sạc" ("not charging")

#### Scenario: Desktop without a battery
- **GIVEN** a computer without a battery
- **WHEN** the user opens the panel
- **THEN** no battery value and no Energy Saver switch is shown

### Requirement: Values for the browser
The system SHALL show, for VietBrowser as a whole: CPU use, memory, graphics memory and current network speed (download and upload). Each process SHALL be counted once in the totals.

#### Scenario: Download in progress
- **GIVEN** a large file is downloading in a background tab
- **WHEN** the user opens the panel
- **THEN** the browser's download speed shows a non-zero value that changes at the next update

### Requirement: Heaviest tabs and extensions
The panel SHALL list the five tabs or extensions of the current profile that use the most memory, or the most CPU when the user chooses that order, each with its memory and CPU use. The page SHALL list all of them, sortable by memory, CPU and network use.

#### Scenario: A CPU-heavy page
- **GIVEN** a test page that keeps one CPU core busy is open in a background tab
- **WHEN** the user sorts the panel's list by CPU
- **THEN** that tab is listed first

#### Scenario: An extension with a background page
- **GIVEN** an extension that keeps a background worker running
- **WHEN** the user opens the page
- **THEN** the extension appears in the extensions list with its memory and CPU use

### Requirement: Fresh values while open, none while closed
The system SHALL update the shown values at least every 3 seconds while the panel is open or the page is visible. It SHALL start measuring only when the panel opens or the page becomes visible, and SHALL stop measuring within 2 seconds of the panel closing or the page being hidden.

#### Scenario: Panel closed
- **GIVEN** the panel was open
- **WHEN** the user closes it and 2 seconds pass
- **THEN** the feature performs no further measurement until the panel or the page is shown again

### Requirement: Measured cost within budget
The feature's own cost SHALL stay within the budgets recorded in the design: added browser CPU while the panel is open, the time for the panel to appear, and the panel's memory. Each budget SHALL be measured and recorded with its machine and date before the change is archived.

#### Scenario: CPU cost while open
- **WHEN** the panel stays open for 60 seconds on the reference Windows machine
- **THEN** the browser's added CPU use, compared with 60 seconds with the panel closed, is within the recorded budget

### Requirement: Nothing kept, nothing sent
The system SHALL NOT write resource values, tab titles or addresses to disk, and SHALL NOT send them anywhere. Values shown as a trend SHALL be kept only in memory while the page is open.

#### Scenario: Reopening after a restart
- **GIVEN** the user viewed the page, then restarted the browser
- **WHEN** the user opens the page again
- **THEN** no earlier values or trend lines are shown

### Requirement: Platform support
The system SHALL show every value listed in this spec on Windows 10 and 11 and on macOS. Values that a platform cannot provide SHALL be hidden, not shown as zero.

#### Scenario: A value the platform cannot provide
- **GIVEN** the platform reports no battery information
- **WHEN** the panel opens
- **THEN** the battery value is absent, not "0%"

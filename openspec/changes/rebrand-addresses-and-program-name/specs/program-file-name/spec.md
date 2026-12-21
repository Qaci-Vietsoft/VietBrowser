# Spec Delta

## Purpose

Defines the name of the browser's program file and of its processes on Windows and Linux, so that the operating system's own tools, the installer and the shortcuts show VietBrowser and not Chrome.

## ADDED Requirements

### Requirement: Program file on Windows
The system SHALL install and run its browser program on Windows as `vietbrowser.exe`. A new installation SHALL contain no `chrome.exe`. The program's version information SHALL give `vietbrowser.exe` as its original file name, and VietBrowser as its description and product.

#### Scenario: New installation
- **WHEN** VietBrowser is installed on a Windows computer that has never had it
- **THEN** its installation folder contains `vietbrowser.exe` and no `chrome.exe`
- **AND** the file's properties give `vietbrowser.exe` as its original file name, and "VietBrowser" as its description and product name

#### Scenario: Task Manager
- **GIVEN** VietBrowser is open with three tabs
- **WHEN** the user opens the Windows Task Manager's Details tab
- **THEN** every process of VietBrowser's browser, tabs, graphics and utilities is listed as `vietbrowser.exe`
- **AND** none is listed as `chrome.exe`

### Requirement: Windows shortcuts and registrations use the program file
The system SHALL point every shortcut and registration its installer creates at `vietbrowser.exe`: the desktop and Start menu shortcuts, the default-browser registration, the program's registered path, and the uninstall entry.

#### Scenario: Shortcuts
- **WHEN** the user opens the properties of the desktop shortcut and of the Start menu entry
- **THEN** both target `vietbrowser.exe` in the installation folder

#### Scenario: Default browser
- **GIVEN** VietBrowser is the default browser
- **WHEN** the user opens a link from another application
- **THEN** the link opens in VietBrowser, started as `vietbrowser.exe`

#### Scenario: Run dialog
- **WHEN** the user types `vietbrowser` in the Windows Run dialog (Win+R) and presses Enter
- **THEN** VietBrowser opens

#### Scenario: Uninstall entry
- **WHEN** the user opens Settings > Apps > Installed apps
- **THEN** VietBrowser's entry shows VietBrowser's icon, taken from `vietbrowser.exe`
- **AND** uninstalling it removes `vietbrowser.exe` and the shortcuts

### Requirement: Program file on Linux
The system SHALL run its browser program on Linux as a file named `vietbrowser`. In the desktop image and in the staged Linux files, the program SHALL be `/opt/vietbrowser/vietbrowser`, and no file there SHALL be named `chrome`.

#### Scenario: Process list
- **GIVEN** VietBrowser is open with three tabs
- **WHEN** the user lists processes with `ps` or the system monitor
- **THEN** VietBrowser's browser and tab processes are shown with the name `vietbrowser`
- **AND** none is shown with the name `chrome`

#### Scenario: Desktop image
- **WHEN** the desktop image starts
- **THEN** it runs `/opt/vietbrowser/vietbrowser`
- **AND** `/opt/vietbrowser` contains no file named `chrome`

### Requirement: The profile survives the new program name
The system SHALL keep using the same user-data directory after the program file is renamed, so that a user's profile, settings and extensions are kept.

#### Scenario: Windows development build installed before the rename
- **GIVEN** a development build that ran as `chrome.exe` was installed, and its profile has bookmarks and an extension
- **WHEN** the user uninstalls it without deleting browsing data, then installs a build that runs as `vietbrowser.exe`
- **THEN** VietBrowser opens with the same bookmarks and extension

#### Scenario: Desktop image with a kept profile
- **GIVEN** a desktop image container that ran `/opt/vietbrowser/chrome` kept its profile in a volume
- **WHEN** a container of the new image starts with the same volume
- **THEN** VietBrowser opens with the same profile

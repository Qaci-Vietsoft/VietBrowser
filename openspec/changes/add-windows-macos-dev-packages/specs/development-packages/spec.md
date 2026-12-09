# Spec Delta

## Purpose

Defines the unsigned packages that let a named group of testers install VietBrowser on Windows and macOS before signed releases exist: what a package contains and how it identifies itself, which builds may be packaged, and how packages are checked, distributed and retired.

## ADDED Requirements

### Requirement: Development packages for Windows and macOS
The system SHALL produce an installable development package for each of `win-x64`, `win-arm64`, `mac-arm64` and `mac-x64` from a build of that target:
- on Windows, an installer and a zip of the application folder;
- on macOS, a disk image that holds the application.

A package SHALL install and start on its platform without a developer tool, and on Apple Silicon without the tester changing system security settings beyond opening an unsigned application.

#### Scenario: Windows tester installs
- **GIVEN** a Windows 11 x64 machine without VietBrowser
- **WHEN** a tester runs the `win-x64` installer and confirms the unsigned-software prompt as the instructions describe
- **THEN** VietBrowser is installed for that user, has a Start menu entry, starts, and opens a website over HTTPS

#### Scenario: Windows tester without install rights
- **WHEN** a tester unpacks the `win-x64` zip into a folder they own and starts the browser from it
- **THEN** VietBrowser starts and opens a website over HTTPS, and nothing is written outside that folder and the user's own profile folders

#### Scenario: macOS tester on Apple Silicon
- **GIVEN** a Mac with Apple Silicon and the default security settings
- **WHEN** a tester opens the `mac-arm64` disk image, copies the app to Applications and opens it as the instructions describe
- **THEN** VietBrowser starts and opens a website over HTTPS, and macOS does not report the app as damaged

### Requirement: Development identity
A development package SHALL install and run under a development identity that differs from the release identity:
- application name;
- application identifier: the macOS bundle identifier and the Windows AppUserModelID;
- install location;
- user-data directory.

A development package and a later release SHALL install side by side without sharing a profile. A development package SHALL NOT register itself as the default browser unless the tester chooses it.

#### Scenario: Development package beside a release
- **GIVEN** a machine where a VietBrowser release and a VietBrowser development package are both installed
- **WHEN** the tester starts each of them
- **THEN** each opens its own window with its own profile, bookmarks and settings, and the taskbar or dock shows them as two applications

#### Scenario: Development name is visible
- **WHEN** the tester looks at the installed application's name, its window title bar, and its about page
- **THEN** each shows the development name, and the about page also shows the version, the Chromium version and the commit

### Requirement: Only verified builds are packaged
A package SHALL be made only from a build whose smoke test and release checks passed on the build machine:
- the string audit;
- the key check;
- the catalog check;
- the version-currency check.

A check that cannot run for that platform SHALL be named in the package's manifest as not run, with the reason. Packaging SHALL fail, and produce nothing, when a check that ran has failed.

#### Scenario: Failed check stops packaging
- **WHEN** packaging is started for a build whose catalog check failed
- **THEN** no package is produced, and the output names the failed check

#### Scenario: Check that cannot run is recorded
- **WHEN** a Windows package is made from a build cross-compiled on Linux, where the smoke test cannot run
- **THEN** the manifest lists the smoke test as not run on the build machine, and why

### Requirement: Package manifest and checksums
Every package SHALL be published with a manifest and a SHA-256 checksum of each file. The manifest holds:
- the VietBrowser version;
- the Chromium version;
- the VietBrowser commit;
- the target;
- the build arguments;
- the build date;
- the result of each check from "Only verified builds are packaged".

The manifest SHALL contain no secrets: keys, tokens, signing material or personal data.

#### Scenario: Tester checks a download
- **WHEN** a tester computes the SHA-256 of a downloaded package file
- **THEN** it matches the checksum published with that package

#### Scenario: Manifest audit
- **WHEN** the manifest of any package is searched for Google API keys, OAuth client secrets, access tokens and e-mail addresses
- **THEN** none is found

### Requirement: Tester instructions
Each package SHALL come with instructions in Vietnamese and English that cover:
- installing it, and opening it despite the unsigned-software prompt of its system (Windows SmartScreen; macOS Gatekeeper and quarantine);
- checking the checksum;
- uninstalling it, including where its profile is kept;
- reporting a problem, with the information to include.

The instructions SHALL say that the package is unsigned, is for testing only, and must not be passed on.

#### Scenario: Instructions in both languages
- **WHEN** a tester opens the instructions that come with a package
- **THEN** every step is given in Vietnamese and in English, for that package's platform

### Requirement: Restricted distribution and retention
Development packages SHALL be distributed only to the testers the owner has named, from a location that is not publicly reachable. Packages older than the retention period the owner sets SHALL be removed from that location. A package SHALL NOT be published as a release.

#### Scenario: Not public
- **WHEN** someone who is not a named tester opens the package location or a package link without signing in
- **THEN** they cannot see or download any package

#### Scenario: Old packages removed
- **WHEN** the retention period of a package has passed
- **THEN** the package and its manifest are no longer available from the package location

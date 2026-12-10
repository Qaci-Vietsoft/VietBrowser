# Spec Delta

## Purpose

Chrome turns on many security features through Google's field trials, which a Chromium fork does not receive. This capability makes sure VietBrowser decides each one on purpose, records why, and checks that the decision holds in every release build.

## ADDED Requirements

### Requirement: Reviewed list of security features
The repository SHALL keep a reviewed list of security-related features and field-trial studies. Each entry SHALL record the feature's name and Chromium's default. It SHALL also record Chrome's setting where public, VietBrowser's setting (on or off), the reason, who reviewed it, and the date. A feature that would send browsing data to Google SHALL NOT be listed as on.

#### Scenario: List entries complete
- **WHEN** release verification reads the list
- **THEN** every entry has a name, Chromium's default, VietBrowser's setting, a reason, a reviewer and a review date, and verification fails otherwise

#### Scenario: Feature that would contact Google
- **GIVEN** a feature whose use sends page addresses or page content to a Google server
- **WHEN** the list is reviewed
- **THEN** the feature is listed as off, with that reason, unless a VietBrowser-run replacement is configured

### Requirement: Listed features hold in the release build
Every feature the list marks as on SHALL be on in the release build without a command-line switch or a downloaded field-trial configuration. Every feature marked as off SHALL be off. Release verification SHALL start the built browser, read the state of each listed feature, and fail on any difference.

#### Scenario: Feature marked on but off in the build
- **GIVEN** a test build in which a feature listed as on is disabled
- **WHEN** release verification runs
- **THEN** verification fails and names the feature

#### Scenario: Matching build
- **GIVEN** a build in which every listed feature matches the list
- **WHEN** release verification runs
- **THEN** the feature check passes and records the number of features checked

### Requirement: New security studies classified on each Chromium update
When the fork moves to a new Chromium version, a check SHALL compare that version's field-trial studies and feature defaults with the list. It SHALL fail when a security-related study or feature is new or changed and the list does not cover it. The rules that mark a study as security-related SHALL be kept in the repository and reviewed with the list.

#### Scenario: Unclassified study after an update
- **GIVEN** a new Chromium version with a security-related study that the list does not mention
- **WHEN** the update check runs
- **THEN** it fails and names the study

#### Scenario: Default changed upstream
- **GIVEN** a listed feature whose Chromium default changed in the new version
- **WHEN** the update check runs
- **THEN** it fails and names the feature, until the list entry is reviewed again

### Requirement: HTTPS by default
The browser SHALL try HTTPS first for addresses typed or opened without a scheme, and for links to HTTP pages. It SHALL warn before loading a page that is only available over HTTP, unless the user has allowed that site. Pages on local network addresses SHALL be exempt from the warning, following Chromium's balanced mode.

#### Scenario: Site available over HTTPS
- **GIVEN** a test site that serves both HTTP and HTTPS
- **WHEN** the user opens its HTTP address
- **THEN** the browser loads the HTTPS version

#### Scenario: Site only on HTTP
- **GIVEN** a public test address that serves only HTTP
- **WHEN** the user opens it in a new profile
- **THEN** a warning in the interface language appears before the page loads, and the user can continue

#### Scenario: Local network address
- **WHEN** the user opens an HTTP address on the local network
- **THEN** the page loads without the warning

### Requirement: Network service sandbox on Windows
On Windows, the network service SHALL run in a sandbox, so that a flaw in network code cannot directly read the user's files.

#### Scenario: Sandbox state
- **GIVEN** a Windows release-candidate build
- **WHEN** the test reads the sandbox state of the network service process
- **THEN** the network service is reported as sandboxed

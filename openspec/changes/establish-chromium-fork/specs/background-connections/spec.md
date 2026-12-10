# Spec Delta

## Purpose

Controls the network connections VietBrowser makes on its own, meaning those not requested by a page or by the user. The browser must not depend on Google's private services, must not send data without consent, and must be honest about the services it has turned off.

## ADDED Requirements

### Requirement: Listed background connections only
The system SHALL make background connections only to hosts on the connection list published with each release. Each entry gives its purpose and the feature that uses it. A background connection is any request the browser starts on its own, not one made by a page the user loads or by an action the user takes.

#### Scenario: First run and idle
- **GIVEN** a fresh profile
- **WHEN** VietBrowser starts, shows the new-tab page and is left idle for 10 minutes with traffic recorded
- **THEN** every recorded connection goes to a host on the release's connection list

#### Scenario: Password submission
- **GIVEN** a fresh profile
- **WHEN** the traffic test submits synthetic credentials on a local test page, with traffic recorded
- **THEN** every recorded connection other than those to the test page's own server goes to a host on the release's connection list

#### Scenario: Unlisted connection added by a code change
- **WHEN** a build makes a background connection to a host not on the list
- **THEN** release verification fails and names the host

### Requirement: No Google private APIs
The system SHALL NOT call Google services that require Google's API keys or are reserved for Google Chrome, such as Chrome Sync, the Google Translate API, Safe Browsing lookups, Google's password leak check and the Google spelling service. The only exception is a service the owner has an agreement or own key for, listed on the connection list.

#### Scenario: Build without Google API keys
- **WHEN** release verification inspects a release build
- **THEN** the build contains no Google API key, OAuth client ID or client secret
- **AND** browser features that need such keys are hidden or shown as unavailable, never shown as working

#### Scenario: Signing in to Google on a website
- **WHEN** the user signs in to a Google account on a Google website in a tab
- **THEN** the website signs the user in as in any browser
- **AND** the browser does not offer to sign in to the browser, turn on sync, or link the profile to the Google account

### Requirement: Unavailable services shown as unavailable
When a feature depends on a service that is off in this release, such as phishing protection without a configured provider, translation, sync or password breach warnings, the system SHALL show the feature as unavailable, with a short reason, wherever the feature appears in settings or the browser UI. It SHALL NOT show it as on.

#### Scenario: Phishing protection without a provider
- **GIVEN** no phishing-protection provider is configured in the build
- **WHEN** the user opens the privacy and security settings
- **THEN** phishing and malware protection is shown as unavailable in this version, with no switch that appears to turn it on

#### Scenario: Translation without a provider
- **GIVEN** no translation provider is configured
- **WHEN** the user opens a page in a language different from the UI language
- **THEN** the browser does not offer to translate it, and the translation settings say translation is unavailable

#### Scenario: Password breach warnings without a provider
- **GIVEN** no password breach-check provider is configured
- **WHEN** the user opens the security settings, or submits a password on a website
- **THEN** password breach warnings are shown as unavailable in this version, with no switch that appears to turn them on
- **AND** the browser sends no request to a password breach-check service

### Requirement: No usage statistics or crash reports without consent
The system SHALL NOT send usage statistics, crash reports or other diagnostic data unless the user has turned the matching setting on. These settings are off on first run, and the first-run screens do not pre-select them.

#### Scenario: Fresh install
- **WHEN** VietBrowser is installed and run with default settings, including after a renderer crash
- **THEN** the usage-statistics and crash-report settings are off
- **AND** no usage or crash data is sent

### Requirement: Security data kept current from a listed source
The system SHALL keep security-relevant data current, such as certificate revocation sets and pinned-certificate lists, from a source on the connection list. Release verification SHALL fail a release build that has no source configured for this data.

#### Scenario: Security data source configured
- **WHEN** release verification inspects a release build
- **THEN** the source of security data updates is set and is on the connection list

#### Scenario: Security data source missing
- **WHEN** a release build has no source configured for security data updates
- **THEN** release verification fails and says which data would go stale

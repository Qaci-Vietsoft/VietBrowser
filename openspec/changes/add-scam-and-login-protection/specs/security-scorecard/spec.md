# Spec Delta

## Purpose

Measures VietBrowser's security on every release candidate, with the same method each time, so that claims like "safer than Chrome for Vietnamese users" rest on numbers. A public release is blocked when the numbers are below agreed thresholds.

## ADDED Requirements

### Requirement: Scorecard for every release candidate
Every release candidate SHALL get a scorecard. It covers the engine patch gap, scam and phishing protection, the breach check, stored-login protection, feature parity, certificate-transparency data and background connections. Each measure SHALL record its method, data, date and duration.

#### Scenario: Scorecard produced
- **WHEN** the scorecard command runs for a release candidate
- **THEN** it writes a scorecard file with these measures, each with a value, or with "not measured" and the reason:
  - the engine patch gap, as defined by the engine-security-currency spec;
  - phishing detection and false positives, on a Vietnamese and a global test set;
  - time to block newly reported Vietnamese scam sites;
  - lookalike detection for listed Vietnamese sites;
  - the breach-check privacy result;
  - the stored-login tests on each release platform;
  - the feature-parity difference count;
  - the age of the built-in certificate-transparency data;
  - whether every connection is on the connection list

#### Scenario: Scorecard kept
- **WHEN** a scorecard is produced
- **THEN** it is stored with the release candidate's verification results, and compared with the previous release candidate's scorecard

### Requirement: Unmeasured is never passed
A measure that was not run, was skipped, or ran against a mock instead of the real service SHALL be recorded as "not measured", or as measured against a mock. It SHALL NOT count as passing a threshold. A measure needs a platform that is not available, such as the stored-login tests on Windows or macOS. Such a measure SHALL be recorded as not measured on that platform.

#### Scenario: Windows machine unavailable
- **GIVEN** no Windows test machine
- **WHEN** the scorecard is produced
- **THEN** the Windows stored-login measure reads "not measured: no Windows machine", and the public-release check treats it as failing

#### Scenario: Mock provider
- **GIVEN** phishing tests run against a local test list server instead of the configured provider
- **WHEN** the scorecard is produced
- **THEN** the phishing measures are labelled as measured against a test server, and they do not satisfy the public-release thresholds

### Requirement: Independent phishing test sets
Phishing test sets SHALL NOT be drawn only from the feeds that the list server uses. Each set SHALL record its sources, the date gathered, its size, and how many addresses were still live at test time. Each set SHALL include at least 250 clean addresses, among them Vietnamese banks, e-wallets, government portals and shopping sites. Results SHALL be reported for the Vietnamese and the global set separately.

#### Scenario: Set built from the feeds only
- **GIVEN** a test set whose dangerous addresses all come from a feed that the list server uses
- **WHEN** the scorecard is produced
- **THEN** the phishing measure is marked as not independent, and it does not satisfy the public-release thresholds

#### Scenario: Dead addresses
- **WHEN** a dangerous address in the set no longer answers at test time
- **THEN** it is left out of the detection rate, and the count of addresses left out is recorded

### Requirement: Time to block
The scorecard SHALL measure the time from a scam address appearing in a Vietnamese source until a browser with default settings warns about it. It SHALL report the median and the slowest case over the addresses reported during the measuring period.

#### Scenario: Time to block recorded
- **GIVEN** scam addresses reported to a Vietnamese source during the measuring period
- **WHEN** the scorecard is produced
- **THEN** it records, for each address, when it was reported and when a default browser first warned, and reports the median and the slowest

### Requirement: Comparison with other browsers
The phishing test sets SHALL also be run, at the same time, on the current stable Chrome. They SHALL also be run on Cốc Cốc and Brave where they run on the test machine. The results SHALL appear next to VietBrowser's, with each browser's version.

#### Scenario: Comparison recorded
- **WHEN** the phishing measure runs on a machine where Chrome and Cốc Cốc are installed
- **THEN** the scorecard shows detection and false positives for VietBrowser, Chrome and Cốc Cốc on the same sets, with their versions and the test time

### Requirement: Public release blocked below thresholds
The public-release check SHALL fail if a provider is missing, if any measure misses its threshold, or if a measure a threshold needs was not measured against the real services. The thresholds SHALL be recorded in the repository with the date they were agreed and by whom.

#### Scenario: Conditions checked
- **WHEN** the public-release check runs
- **THEN** it fails in any of these cases:
  - no phishing provider or breach-check provider is configured;
  - phishing detection on either test set is below the agreed threshold;
  - any clean address in the sets gets a warning;
  - the feature-parity difference count is above 0;
  - the breach-check privacy test fails;
  - a stored-login test fails or was not measured on a release platform;
  - the built-in certificate-transparency data is older than the agreed limit, and no update source for it is configured

#### Scenario: Detection below threshold
- **GIVEN** an agreed detection threshold of 85% and a measured detection of 80% on the Vietnamese set
- **WHEN** the public-release check runs
- **THEN** it fails and names the measure and both values

#### Scenario: All thresholds met
- **GIVEN** a scorecard that meets every threshold, with every measure measured against the real services
- **WHEN** the public-release check runs
- **THEN** it passes, and records the scorecard it checked

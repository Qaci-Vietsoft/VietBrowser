# Spec Delta

## Purpose

Tells users when a password they use has appeared in a known data breach, so they change it before it is reused against them. Neither the password nor the username leaves the device.

## ADDED Requirements

### Requirement: Warning for a breached password
When the user submits a password on a website, or saves one, and that password appears in the breach data, the system SHALL show a warning in the interface language. The warning SHALL suggest changing the password on that site and wherever it is reused, and SHALL offer to open the password settings.

#### Scenario: Submitted password found in the breach data
- **GIVEN** breach warnings are on, and a synthetic password is in the test breach data
- **WHEN** the user submits it on a local test login page
- **THEN** a warning appears in the interface language, suggesting a change

#### Scenario: Password not in the breach data
- **WHEN** the user submits a password that is not in the test breach data
- **THEN** no breach warning appears

### Requirement: Only a hash prefix leaves the device
A breach check SHALL send only the first 5 hexadecimal characters of the password's SHA-1 hash, and SHALL ask for an answer padded so that its size does not reveal the prefix. It SHALL NOT send the password, its full hash, the username or the site's address. Checks SHALL go only to a host on the connection list. The final comparison SHALL happen on the device.

#### Scenario: Traffic during a check
- **GIVEN** traffic recorded, with the check's connection readable by the test
- **WHEN** the user submits a synthetic username and password on a local test page
- **THEN** the only breach-check request carries a 5-character hash prefix and the padding request
- **AND** neither the password, its full hash, the username nor the page's address appears in any recorded request

#### Scenario: Connection list
- **WHEN** release verification runs the traffic test with a password submission
- **THEN** the breach-check host is on the connection list, with the data sent

### Requirement: Wording about the password, not the account
The warning and the settings SHALL say that the password has appeared in a data breach somewhere. They SHALL NOT say or imply that the user's account on the current site was breached, because the check does not involve the username.

#### Scenario: Warning text
- **WHEN** the Vietnamese and English texts of the warning and of the settings results are reviewed
- **THEN** each says that the password appeared in a data breach, and none says that the account or the site was breached

### Requirement: Check of all saved passwords
The password settings SHALL offer a check of every saved password, done in the same way as a single check. They SHALL show how many saved passwords appeared in the breach data and which sites they are saved for, with a way to change each one.

#### Scenario: Saved passwords checked
- **GIVEN** 5 saved passwords, 2 of them in the test breach data
- **WHEN** the user runs the check from the password settings
- **THEN** the settings report 2 passwords found, naming their sites
- **AND** the recorded traffic shows only 5-character hash prefixes sent

### Requirement: Service unreachable
When the breach-check service cannot be reached, submitting a password SHALL NOT be delayed or blocked, and no warning SHALL be shown for that password. A check started from the settings SHALL say that it could not be completed. The browser SHALL NOT retry a failed check more than once.

#### Scenario: Offline submission
- **GIVEN** the breach-check host is unreachable
- **WHEN** the user submits a password on a test page
- **THEN** the page submits as usual, no breach warning appears, and at most two check requests are attempted

#### Scenario: Offline check from the settings
- **GIVEN** the breach-check host is unreachable
- **WHEN** the user runs the check of saved passwords
- **THEN** the settings say that the check could not be completed, and report no passwords as safe

### Requirement: On by default when a provider is configured
When the build has a breach-check provider configured, breach warnings SHALL be on in a new profile, and the user SHALL be able to turn them off. While they are off, no breach-check request SHALL be sent. Without a configured provider, the "unavailable" state of the background-connections spec applies.

#### Scenario: Fresh profile
- **GIVEN** a build with a provider configured
- **WHEN** a new profile opens the security settings
- **THEN** password breach warnings are shown as on

#### Scenario: Turned off
- **GIVEN** the user has turned breach warnings off
- **WHEN** the user submits a password that is in the test breach data
- **THEN** no warning appears and no breach-check request is sent

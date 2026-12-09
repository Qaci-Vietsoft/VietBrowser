# Spec Delta: safe-browsing

## Purpose

Protects users from known phishing and malware sites and downloads by using the reputation service available through the rendering engine, with clear warnings and safe defaults, and states plainly when a platform offers no such service.

## ADDED Requirements

### Requirement: Reputation checking enabled by default
On platforms whose engine provides a reputation service (Microsoft SmartScreen on Windows), reputation checking of visited pages and downloads SHALL be enabled by default for web content and SHALL remain enabled unless the user disables it in settings.

#### Scenario: Fresh install
- **GIVEN** a fresh installation
- **WHEN** the user visits a URL listed by the reputation service as phishing
- **THEN** a warning page is shown instead of the site

#### Scenario: Operating system disables the service
- **GIVEN** the reputation service is disabled at the operating system level
- **WHEN** the user opens the security section of settings
- **THEN** the settings page states that protection is turned off by the operating system

### Requirement: Warning page
When a page is flagged, the system SHALL show a warning page naming the host and threat category, with a primary action to go back to safety. Continuing to the site SHALL require a secondary action.

#### Scenario: Back to safety
- **GIVEN** a reputation warning is shown
- **WHEN** the user chooses the primary action
- **THEN** the tab returns to the previous page, or to the new tab page if there is none

#### Scenario: Flagged page in subframe
- **WHEN** a subframe loads a flagged URL
- **THEN** the subframe content is blocked

### Requirement: Reputation setting change applies to all tabs
Changing the reputation-checking setting SHALL apply to all web content tabs no later than their next navigation.

#### Scenario: Re-enable protection
- **GIVEN** protection was disabled
- **WHEN** the user enables it
- **THEN** the next navigation in any open tab to a flagged URL shows the warning

### Requirement: Privacy disclosure
On platforms with a reputation service, the settings page SHALL disclose that reputation checking sends URL information to the provider (Microsoft SmartScreen on Windows), in the current UI language.

#### Scenario: Disclosure shown
- **WHEN** the user opens the security section of settings
- **THEN** the disclosure text and a link to the provider's privacy statement are shown

### Requirement: Platforms without a reputation service
On a platform whose engine provides no reputation service, the system SHALL NOT claim phishing or malware protection. The security section of settings SHALL state that protection is unavailable on this platform and SHALL NOT offer the reputation setting as enabled. Builds for such a platform SHALL NOT be accepted as release builds until a reputation provider is specified.

#### Scenario: Protection unavailable notice
- **GIVEN** the platform's engine provides no reputation service
- **WHEN** the user opens the security section of settings
- **THEN** the page states that phishing and malware protection is unavailable on this platform
- **AND** no reputation-checking control is shown as enabled

#### Scenario: No check is implied
- **GIVEN** the platform's engine provides no reputation service
- **WHEN** the user opens the security indicator for any page
- **THEN** it does not state or imply that the page was checked for phishing or malware

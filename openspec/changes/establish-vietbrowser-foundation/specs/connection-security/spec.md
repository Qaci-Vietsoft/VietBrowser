# Spec Delta: connection-security

## Purpose

Tells users whether their connection to a site is secure, protects them from certificate errors, and upgrades navigations to HTTPS where possible.

## ADDED Requirements

### Requirement: Security state indicator
The browser chrome SHALL show, for the active tab, one of these connection states: secure (valid HTTPS), not secure (HTTP or broken HTTPS), internal page, or local file. The state SHALL reflect the committed top-level document only.

#### Scenario: Valid HTTPS
- **WHEN** a page is loaded over HTTPS with a valid certificate
- **THEN** the indicator shows the secure state

#### Scenario: Plain HTTP
- **WHEN** a page is loaded over HTTP
- **THEN** the indicator shows "Not secure"

#### Scenario: Mixed content downgrade
- **GIVEN** an HTTPS page that loads passive mixed content
- **WHEN** the page finishes loading
- **THEN** the indicator does not show the secure state

#### Scenario: Pending navigation
- **GIVEN** a secure page starts navigating to an HTTP URL
- **WHEN** the new page has not yet committed
- **THEN** the indicator still reflects the committed secure page and updates only on commit

### Requirement: Certificate details
Activating the security indicator SHALL show the connection state, and for HTTPS pages the certificate subject, issuer, validity period, and SHA-256 fingerprint, where the engine provides them.

#### Scenario: View certificate
- **GIVEN** a page loaded over valid HTTPS
- **WHEN** the user opens the security indicator
- **THEN** subject, issuer, validity dates, and fingerprint are shown

#### Scenario: Details unavailable
- **GIVEN** the engine does not provide certificate details for the page
- **WHEN** the user opens the security indicator
- **THEN** the connection state is shown with a note that details are unavailable, and no placeholder certificate data is displayed

### Requirement: Certificate error interstitial
When a top-level navigation encounters a certificate error, the system SHALL block the page and show a browser-owned interstitial naming the host and error type. Proceeding SHALL require an explicit secondary action and SHALL apply only to that host for the current session.

#### Scenario: Expired certificate
- **WHEN** the user navigates to a site with an expired certificate
- **THEN** an interstitial is shown and no page content from the site is rendered

#### Scenario: Proceed anyway
- **GIVEN** the interstitial for host H
- **WHEN** the user opens advanced details and chooses to proceed
- **THEN** the page loads with the indicator showing "Not secure"
- **AND** after an application restart the interstitial is shown again for H

#### Scenario: Subresource certificate error
- **WHEN** a subresource has an invalid certificate
- **THEN** the subresource is blocked without an interstitial

#### Scenario: HSTS host
- **GIVEN** a host that sent an HSTS policy
- **WHEN** its certificate is invalid
- **THEN** the interstitial offers no proceed option

### Requirement: HTTPS-first upgrade
For top-level navigations to `http` URLs of public hosts, the system SHALL first attempt `https`. If the HTTPS attempt fails with a connection or certificate error, the system SHALL show a browser-owned warning offering to continue over HTTP.

#### Scenario: Upgrade succeeds
- **WHEN** the user navigates to `http://example.com/`
- **AND** the site serves HTTPS
- **THEN** the tab loads `https://example.com/`

#### Scenario: Upgrade fails
- **GIVEN** a site that only serves HTTP
- **WHEN** the user navigates to its `http` URL
- **THEN** a warning explains the site does not support a secure connection and offers to continue
- **AND** if the user continues, the site is not upgraded again for the rest of the session

#### Scenario: Local network exempt
- **WHEN** the user navigates to `http://192.168.1.1/`
- **THEN** no upgrade is attempted

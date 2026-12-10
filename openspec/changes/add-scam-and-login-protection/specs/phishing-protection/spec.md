# Spec Delta

## Purpose

Warns users before they open phishing, scam or malware sites, including Vietnamese scam sites and lookalikes of Vietnamese banks, e-wallets and government services. It must do so without revealing which pages the user visits.

## ADDED Requirements

### Requirement: Warning before a known dangerous site
When the user opens a page whose address is on the phishing, scam or malware lists, the system SHALL show a full-page warning in the interface language before any of the page loads. The warning SHALL offer a way back as its main action. Downloads from addresses on the malware list SHALL be blocked with a warning.

#### Scenario: Listed scam page
- **GIVEN** phishing protection is on, and a test address is on the scam list
- **WHEN** the user opens that address
- **THEN** a full-page warning is shown in Vietnamese with a Vietnamese interface, or English with an English one, and nothing from the page is shown behind it
- **AND** its main button leaves the site

#### Scenario: Download from a listed malware address
- **GIVEN** phishing protection is on, and a test download address is on the malware list
- **WHEN** the user starts that download
- **THEN** the download is blocked and the download list says why

#### Scenario: Address not on any list
- **WHEN** the user opens a page that is on no list
- **THEN** the page loads with no warning and no delay from a network lookup

### Requirement: Checks reveal no visited address
The system SHALL check addresses against lists kept on the device. A network lookup SHALL happen only when part of an address matches the on-device list, and SHALL send only a hash prefix of at most 4 bytes. Lookups and list updates SHALL go only to VietBrowser's security server, which is on the connection list. No full address, page content or user identifier SHALL be sent.

#### Scenario: Browsing pages on no list
- **GIVEN** a fresh profile with phishing protection on, and traffic recorded
- **WHEN** the user opens 50 test pages that are on no list
- **THEN** the only requests to the security server are scheduled list updates, and none contains a visited address or its full hash

#### Scenario: Page whose hash prefix matches
- **GIVEN** traffic recorded
- **WHEN** the user opens a test address whose hash prefix is on the on-device list
- **THEN** the lookup request sent carries prefixes of at most 4 bytes and no address

#### Scenario: Connection list
- **WHEN** release verification runs the traffic test
- **THEN** the security server's host is on the connection list, with its purpose and the data sent

### Requirement: Lists kept current
While the browser runs and is online with phishing protection on, the system SHALL fetch list updates at least every 60 minutes. When the on-device lists are more than 24 hours old, the security settings SHALL say that protection is out of date, and when they were last updated.

#### Scenario: Regular update
- **GIVEN** the browser has run online for 2 hours with protection on
- **WHEN** the update times are read from the browser's records
- **THEN** no two consecutive list updates are more than 60 minutes apart

#### Scenario: Server unreachable for a day
- **GIVEN** the security server cannot be reached for more than 24 hours
- **WHEN** the user opens the security settings
- **THEN** they say that phishing protection is out of date and give the time of the last update
- **AND** the on-device lists are still used

### Requirement: Vietnamese scam sites covered
The lists SHALL include the scam and phishing sites published by the Vietnamese sources the owner has approved. A site added to one of those sources SHALL be warned about within 2 hours of the security server first receiving it.

#### Scenario: Site only on a Vietnamese source
- **GIVEN** a test site is added to an approved Vietnamese source and to no global feed
- **WHEN** 2 hours have passed since the security server received it
- **THEN** a browser with up-to-date lists shows the warning for that site

### Requirement: Lookalikes of Vietnamese sites warned about
The system SHALL warn, using only data inside the browser, when the user opens a site whose name imitates a site on the Vietnamese protected list. The warning SHALL name the real site. The list SHALL cover the banks and e-wallets licensed in Vietnam, major government service portals and large shops, and SHALL be published with its sources.

#### Scenario: Imitation of a bank's address
- **GIVEN** a fresh profile, with network requests other than to the test server blocked
- **WHEN** the user opens a test site at `vietcornbank.com.vn`
- **THEN** a warning names `vietcombank.com.vn` as the site the user may have meant

#### Scenario: Genuine site
- **WHEN** the user opens a site that is itself on the protected list, or a page on it
- **THEN** no lookalike warning is shown

#### Scenario: List coverage
- **WHEN** release verification checks the protected list
- **THEN** every bank and e-wallet in its recorded source lists is present, and the list names its sources and review date

### Requirement: Warning pages link to VietBrowser and the data provider
Warning pages SHALL NOT link to Google's Safe Browsing pages. A "report a mistake" link SHALL open the responsible provider's report page in a new tab, as an ordinary page visit, only when the user clicks it. Nothing about the warning SHALL be sent in the background.

#### Scenario: Reporting a wrong warning
- **GIVEN** a warning page is shown
- **WHEN** the user clicks "report a mistake"
- **THEN** a new tab opens the provider's report page for that address
- **AND** traffic recorded before the click shows no report sent

#### Scenario: Links on the warning page
- **WHEN** the links on each kind of warning page are listed
- **THEN** none points to a Google host

### Requirement: Protection on by default when a provider is configured
When the build has a phishing-protection provider configured, phishing protection SHALL be on in a new profile. The user SHALL be able to turn it off in the security settings, with a short statement of what they lose. While it is off, the system SHALL make no lookups or list updates. Without a configured provider, the "unavailable" state of the background-connections spec applies.

#### Scenario: Fresh profile
- **GIVEN** a build with a provider configured
- **WHEN** a new profile opens the security settings
- **THEN** phishing protection is shown as on

#### Scenario: Turned off
- **GIVEN** the user has turned phishing protection off
- **WHEN** traffic is recorded for 2 hours of browsing
- **THEN** no request goes to the security server for lists or lookups

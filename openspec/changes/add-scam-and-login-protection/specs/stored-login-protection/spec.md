# Spec Delta

## Purpose

Makes saved passwords and sign-in cookies hard for malware on the user's computer to steal, and makes stolen sign-in cookies hard to reuse on another device, on the release platforms (Windows and macOS).

## ADDED Requirements

### Requirement: App-bound encryption on Windows
On Windows, when VietBrowser is installed in a protected location such as Program Files, saved passwords and cookies SHALL be encrypted with a key that only VietBrowser's own executable at its installed path can unlock, through VietBrowser's elevation service. Another program running as the same user SHALL NOT be able to recover the key through the user's Windows data protection alone.

#### Scenario: Same-user program tries the user's data protection
- **GIVEN** a Windows test machine with VietBrowser installed system-wide, a profile with a saved synthetic password and a cookie
- **WHEN** a test program running as the same user reads the profile's stored key and calls the Windows data-protection function on it
- **THEN** the result does not decrypt the saved password or the cookie

#### Scenario: VietBrowser reads its own data
- **GIVEN** the same profile
- **WHEN** VietBrowser restarts
- **THEN** the saved password and the cookie are available as before

#### Scenario: Elevation service under VietBrowser's name
- **WHEN** the system-wide installer has run
- **THEN** the elevation service is registered under VietBrowser's name and identifiers, not Google's or Chromium's

### Requirement: Weaker protection is reported
When app-bound encryption is unavailable, the browser SHALL keep working with the user's Windows data protection instead, and SHALL NOT lose saved data. Examples are a per-user install, or a missing or failed elevation service. Release verification and the security scorecard SHALL record which protection level each release installer gives.

#### Scenario: Elevation service missing
- **GIVEN** a Windows test install with the elevation service removed
- **WHEN** the user saves a password and restarts the browser
- **THEN** the password is still available, and the test's check of the profile's stored keys reports app-bound encryption as not active

#### Scenario: Per-user installer
- **WHEN** the scorecard is produced for a release candidate that has a per-user installer
- **THEN** the scorecard records that per-user installs use user-bound protection only

### Requirement: Keychain item under VietBrowser's name on macOS
On macOS, the key that encrypts saved passwords and cookies SHALL be kept in a Keychain item under VietBrowser's own name, separate from Chromium's and Chrome's items. Another application SHALL need the user's approval to read it.

#### Scenario: Keychain item name
- **GIVEN** a macOS test machine
- **WHEN** VietBrowser first saves a password in a new profile
- **THEN** the Keychain holds an item named for VietBrowser, and VietBrowser does not create, read or change the "Chromium Safe Storage" or "Chrome Safe Storage" item

#### Scenario: Another application asks for the key
- **WHEN** a test program that is not VietBrowser asks the Keychain for VietBrowser's item
- **THEN** macOS asks the user for permission before giving the key

### Requirement: No unencrypted saved passwords on release platforms
On Windows and macOS, saved passwords and cookies SHALL NOT be stored unencrypted or with a key built into the browser, in any profile and in any release configuration. A key built into the browser is one that is the same on every computer.

#### Scenario: Profile files inspected
- **GIVEN** a Windows or macOS test profile with a saved synthetic password
- **WHEN** the profile's files are searched for the password text
- **THEN** the password text is not found in any file

### Requirement: Stolen sign-in cookies stop working on another device
On Windows and macOS, the browser SHALL support device-bound sessions. A website that asks for one gets a sign-in session tied to a key kept in the computer's security hardware. Such a session cookie, copied to another computer, SHALL stop working when the website next asks for proof. Device-bound sessions SHALL be on by default.

#### Scenario: Session registered with a test site
- **GIVEN** a Windows or macOS test machine with security hardware, and a local test site that asks for a device-bound session
- **WHEN** the user signs in to the test site
- **THEN** the browser registers the session with a key from the security hardware, and the test site records a valid proof

#### Scenario: Copied cookie used elsewhere
- **GIVEN** the session cookie from that sign-in copied to a different profile on another machine
- **WHEN** the test site asks that profile for proof
- **THEN** the proof fails and the test site ends the session

#### Scenario: No security hardware
- **GIVEN** a test machine without usable security hardware
- **WHEN** the user signs in to the test site
- **THEN** the sign-in works as an ordinary session, without an error shown to the user

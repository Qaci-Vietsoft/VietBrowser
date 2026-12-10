# Spec Delta

## Purpose

Defines the operating systems and processors VietBrowser releases run on, how release builds are signed, and the role of Linux builds, which exist for development and testing only.

## ADDED Requirements

### Requirement: Release platforms
VietBrowser releases SHALL run on Windows 10 and Windows 11 on x64 and ARM64 processors, and on macOS on Apple Silicon and Intel processors. The oldest supported version of each operating system is the oldest one the tracked Chromium version supports, and is stated in the release notes.

#### Scenario: Smoke test on each release platform
- **WHEN** a release candidate is installed on each release platform and processor (Windows x64, Windows ARM64, macOS Apple Silicon, macOS Intel)
- **THEN** it starts, opens a website over HTTPS, opens a second tab and a second window, and quits without a crash

#### Scenario: Operating system too old
- **WHEN** the user starts VietBrowser on an operating system version older than the supported minimum
- **THEN** the installer or application says the version is not supported, and does not install or start silently broken

### Requirement: Signed release builds
Every release build SHALL be code-signed with the owner's publisher identity: Authenticode on Windows, and a Developer ID signature plus Apple notarization on macOS. Unsigned builds are development builds and SHALL say so on their about page.

#### Scenario: macOS download opens normally
- **WHEN** a user downloads a macOS release and opens it for the first time
- **THEN** macOS opens it without an "unidentified developer" or "damaged" warning

#### Scenario: Windows signature
- **WHEN** the user views the properties of the Windows installer or the browser executable
- **THEN** a valid digital signature with the VietBrowser publisher name is shown

### Requirement: Linux development builds
The system SHALL build on Linux for development and automated testing. Linux builds SHALL identify themselves as development builds and SHALL NOT be published as releases.

#### Scenario: Linux build identifies itself
- **WHEN** the user opens the about page of a Linux build
- **THEN** it says this is a development build that is not for general use

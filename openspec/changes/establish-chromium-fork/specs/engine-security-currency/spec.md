# Spec Delta

## Purpose

Makes sure Chromium security fixes reach VietBrowser releases quickly. Unlike a browser built on WebView2, a Chromium fork must ship engine fixes itself, so release builds are checked against the security releases of the Chromium branch they track.

## ADDED Requirements

### Requirement: Built from a tracked Chromium branch
Each VietBrowser release SHALL be built from a released version of a Chromium branch on the Chrome channel the project tracks. Its release record SHALL name that Chromium version and branch.

#### Scenario: Release record
- **WHEN** a release build is produced
- **THEN** its release record names the Chromium version, the branch and the Chrome channel it follows
- **AND** the about page shows the same Chromium version

### Requirement: Security fixes within the target time
When Chrome publishes a release of the tracked branch that fixes security issues rated Critical or High, a VietBrowser release containing those fixes SHALL be published within 7 days. Fixes rated Medium or Low SHALL be in a release within 14 days.

#### Scenario: Critical fix published by Chrome
- **GIVEN** Chrome publishes a security release of the tracked branch on day 0, with a fix rated Critical
- **WHEN** day 7 ends
- **THEN** a VietBrowser release built from that Chromium version, or a later one on a supported branch, has been published

#### Scenario: Target missed
- **WHEN** a security fix is not in a published release within its target time
- **THEN** the miss is recorded with its cause and the date the fix shipped, in the security release log

### Requirement: Release blocked when security fixes are missing
Release verification SHALL fail a release build whose Chromium version is missing a security release of its branch that was published more than 7 days before the build.

#### Scenario: Out-of-date Chromium version
- **GIVEN** Chrome published a security release of the tracked branch 10 days ago
- **WHEN** release verification checks a build made from an earlier Chromium version of that branch
- **THEN** verification fails and names the missing Chromium version

#### Scenario: Current Chromium version
- **WHEN** release verification checks a build made from the latest security release of the tracked branch
- **THEN** this check passes

### Requirement: Supported branch only
Release verification SHALL fail a release build made from a Chromium branch that no longer receives security fixes on the tracked channel. Rebasing onto a supported branch is completed before the old branch stops receiving fixes.

#### Scenario: Branch out of support
- **WHEN** release verification checks a build made from a branch that the tracked channel has stopped updating
- **THEN** verification fails and names the oldest supported branch

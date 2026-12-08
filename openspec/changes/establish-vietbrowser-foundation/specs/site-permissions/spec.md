# Spec Delta: site-permissions

## Purpose

Defines how website requests for powerful features (camera, microphone, location, notifications, clipboard, and similar) are handled, starting with a safe deny-by-default baseline before full permission management exists.

## ADDED Requirements

### Requirement: Deny sensitive permissions by default
Until per-site permission prompts are specified, the system SHALL deny web content requests for camera, microphone, geolocation, notifications, clipboard read, MIDI with system-exclusive messages, window management, local fonts, and any permission kind the system does not recognize.

#### Scenario: Camera request
- **WHEN** a page requests camera access
- **THEN** the request is denied and the page receives the standard permission-denied result

#### Scenario: Unknown permission kind
- **WHEN** the engine reports a permission request of a kind the system does not recognize
- **THEN** the request is denied

#### Scenario: No engine-default prompt
- **WHEN** any permission is requested
- **THEN** no engine-provided permission prompt is shown

### Requirement: Denied permission indicator
When a permission request is denied, the browser chrome SHALL show an indicator for that tab naming the blocked permission and requesting origin, for the remainder of the page's lifetime.

#### Scenario: Indicator after denial
- **WHEN** a page's geolocation request is denied
- **THEN** the omnibox area shows a blocked-location indicator for that tab

#### Scenario: Indicator cleared on navigation
- **GIVEN** a blocked-permission indicator is shown
- **WHEN** the tab navigates to another site
- **THEN** the indicator is removed

### Requirement: Permissions never granted by web content
No web content action, including user activation inside the page, SHALL grant a denied permission; only browser-owned UI may grant permissions.

#### Scenario: Page simulates click on prompt
- **WHEN** a page dispatches synthetic events while requesting a permission
- **THEN** the permission remains denied

### Requirement: Permission decisions are origin-scoped
Any permission state SHALL be associated with the requesting top-level origin and the embedding origin, never with a host pattern broader than one origin.

#### Scenario: Embedded iframe request
- **GIVEN** `https://a.example` embeds `https://b.example`
- **WHEN** the iframe requests microphone access
- **THEN** the indicator names `https://b.example` embedded in `https://a.example` and the request is denied

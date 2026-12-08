# Spec Delta: trust-boundaries

## Purpose

Defines the security boundaries between the native core, the trusted browser chrome, privileged internal pages, and untrusted web content, so that no web page can reach native or privileged functionality.

## ADDED Requirements

### Requirement: Trust zones
The system SHALL classify every executable surface into exactly one trust zone: native core (trusted), browser chrome (trusted UI), internal pages (privileged, scoped), or web content (untrusted). Every privileged operation SHALL be authorized by the native core based on the caller's zone, never by data supplied by the caller.

#### Scenario: Operation authorized by caller zone
- **GIVEN** a request to change a setting arrives at the native core
- **WHEN** the request originates from a web content view
- **THEN** the native core rejects it
- **AND** the rejection is recorded in the security diagnostics log with the caller's zone and origin

#### Scenario: Caller-supplied identity is ignored
- **GIVEN** a message from web content claims to originate from the browser chrome
- **WHEN** the native core receives it
- **THEN** the native core determines the zone from the view that delivered the message and rejects the request

### Requirement: Web content has no native bridge
Web content views SHALL NOT expose any script-accessible bridge, host object, or message channel to the native core or to the browser chrome.

#### Scenario: Content page probes for IPC
- **GIVEN** an untrusted page is loaded in a tab
- **WHEN** the page script enumerates global objects and attempts to post messages to the host
- **THEN** no native command handler receives any message
- **AND** no application-defined global object is present in the page

#### Scenario: Content iframe probes for IPC
- **GIVEN** a trusted-looking page embeds a cross-origin iframe
- **WHEN** script in either frame attempts to invoke a native command
- **THEN** the attempt has no effect and no native command handler is invoked

### Requirement: Browser chrome isolation
The browser chrome SHALL load only resources bundled with the application, SHALL enforce a restrictive content security policy that forbids remote scripts and inline script evaluation, and SHALL NOT navigate to any remote URL.

#### Scenario: Chrome navigation to remote URL is blocked
- **GIVEN** the browser chrome view is running
- **WHEN** any navigation of the chrome view to an `http` or `https` URL is attempted
- **THEN** the navigation is cancelled
- **AND** a security diagnostics event is recorded

#### Scenario: Web page text cannot inject into chrome
- **GIVEN** a page whose title contains HTML and script markup
- **WHEN** the title is displayed in the tab strip
- **THEN** the title is rendered as plain text and no script executes

### Requirement: Separate engine environments
Browser chrome and web content SHALL run in separate rendering engine environments with separate on-disk data directories, so that content cannot share storage, cookies, or service workers with the chrome or internal pages.

#### Scenario: Storage is not shared
- **GIVEN** the browser chrome stores a value in its local storage
- **WHEN** a web page in a tab reads local storage for any origin
- **THEN** the chrome's value is not observable

### Requirement: Internal pages are scoped
Internal pages (for example settings and history) SHALL be served only from the application's internal scheme, SHALL be granted only the commands their page is registered for, and SHALL NOT be loadable or frameable by web content.

#### Scenario: Web content navigates to internal scheme
- **GIVEN** a web page in a tab
- **WHEN** the page attempts to navigate, open a popup, or embed an iframe targeting the internal scheme
- **THEN** the request is blocked and the tab stays on its current page

#### Scenario: Internal page exceeds its grant
- **GIVEN** the history internal page is registered for history commands only
- **WHEN** it invokes a settings-write command
- **THEN** the native core rejects the command with an authorization error

#### Scenario: User opens an internal page
- **WHEN** the user enters the internal settings address in the omnibox
- **THEN** the settings page opens in a tab hosted in the privileged environment, not in the web content environment

### Requirement: Validated command protocol
Every command crossing from the browser chrome or an internal page to the native core SHALL conform to a versioned schema. The native core SHALL reject commands with an unknown type, unsupported protocol version, missing fields, or out-of-range values without partially applying them.

#### Scenario: Malformed command
- **WHEN** the chrome sends a tab command with a missing tab identifier
- **THEN** the native core returns a validation error and no tab state changes

#### Scenario: Unknown protocol version
- **WHEN** a command declares a protocol version the native core does not support
- **THEN** the native core returns an unsupported-version error

### Requirement: Forbidden engine configuration
Release builds, and every build other than the dedicated end-to-end test build, SHALL NOT enable remote debugging or remote inspector endpoints, disable web security, disable the renderer sandbox, disable site isolation where the engine provides it, ignore certificate errors, or enable any engine setting on the project's per-engine forbidden list. The build SHALL fail if such a configuration is present.

#### Scenario: Forbidden switch in release configuration
- **GIVEN** a release build whose engine arguments include a remote debugging port
- **WHEN** the build or its release verification step runs
- **THEN** the build fails and names the forbidden switch

#### Scenario: Remote debugging port probe
- **GIVEN** a release build is running with tabs open
- **WHEN** a local process attempts to connect to the engine's debugging or remote inspector endpoints
- **THEN** no debugging or remote inspector endpoint is listening

#### Scenario: Engine debugging enabled through the environment
- **GIVEN** a build other than the end-to-end test build
- **WHEN** it is started with an environment variable that would enable an engine inspector or disable the engine sandbox
- **THEN** the variable has no effect on the engine
- **AND** a security diagnostics event names the ignored variable

### Requirement: In-process protocol access is core-only
Access to the engine's developer protocol SHALL be available only to native core modules. Neither the browser chrome nor web content SHALL be able to send developer protocol commands directly.

#### Scenario: Chrome requests raw protocol access
- **WHEN** the browser chrome sends a command containing a raw developer protocol method
- **THEN** the native core rejects it because no such command exists in the protocol schema

### Requirement: Security event logging
The system SHALL record security-relevant events (rejected commands, blocked navigations, forbidden configuration detections, certificate errors, reputation warnings) in a local diagnostics log that excludes page content, form data, and credentials.

#### Scenario: Log contains no page content
- **GIVEN** a rejected command carried a payload containing form text
- **WHEN** the event is logged
- **THEN** the log entry contains the event type, zone, and origin but not the payload text

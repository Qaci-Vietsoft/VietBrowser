# Spec Delta: engine-host

## Purpose

Owns the lifecycle of rendering engine environments and the per-tab web views hosted in them, the platform engine adapters and their conformance, and recovers from engine and renderer failures without taking down the browser.

## ADDED Requirements

### Requirement: Runtime availability check
On start-up the system SHALL verify that a supported rendering engine runtime is installed and meets the minimum version of the platform's engine adapter. If it is missing or too old, the system SHALL show a native message explaining how to install or update it and SHALL NOT open browser windows. Where the engine is a declared package dependency (Linux), the package prevents the missing case and only the version check applies.

#### Scenario: Runtime present
- **GIVEN** a supported runtime version is installed
- **WHEN** the application starts
- **THEN** the browser window opens normally

#### Scenario: Runtime missing
- **GIVEN** no rendering engine runtime is installed
- **WHEN** the application starts
- **THEN** a native dialog states that the runtime is required and links to the official installer
- **AND** no browser window is created and the application exits with a non-zero code after the dialog is closed

#### Scenario: Runtime below minimum version
- **GIVEN** an installed runtime older than the documented minimum
- **WHEN** the application starts
- **THEN** the user is told the installed and required versions

### Requirement: Engine environments
The system SHALL create one engine environment for the browser chrome and internal pages and one for web content, each with its own data directory under the application's per-user data location, created on first use and reused across launches.

#### Scenario: First launch creates data directories
- **GIVEN** the application has never run for this operating-system user
- **WHEN** it starts
- **THEN** separate data directories for the chrome environment and the content environment exist under the per-user application data location

#### Scenario: Data directory not writable
- **GIVEN** the content data directory cannot be created or written
- **WHEN** the application starts
- **THEN** a native error explains the problem and names the path
- **AND** the application does not fall back to a shared or temporary directory silently

### Requirement: Web view per tab
Each tab hosting web content SHALL own exactly one web view in the content environment. The web view SHALL be created when the tab is created and released when the tab is closed.

#### Scenario: View released on close
- **GIVEN** a tab with a loaded page
- **WHEN** the tab is closed
- **THEN** its web view is released and no further engine events are delivered for that tab

#### Scenario: Only active tab is visible
- **GIVEN** a window with three tabs
- **WHEN** the second tab is activated
- **THEN** only the second tab's web view is visible and receives input

### Requirement: Engine events are normalized
The engine host SHALL translate engine-specific events into engine-independent browser events (navigation started, committed, completed, failed; title, favicon, and URL changed; history availability changed; new window requested; process failed) tagged with the owning tab identifier.

#### Scenario: Title change reaches the tab model
- **WHEN** a page changes its document title
- **THEN** a title-changed browser event with the tab identifier and new title is emitted

#### Scenario: Event after tab closure is dropped
- **GIVEN** a tab is closed while its page is still loading
- **WHEN** the engine delivers a late navigation event for that view
- **THEN** the event is discarded and does not create or modify any tab

### Requirement: Renderer failure recovery
When the renderer process of a tab terminates unexpectedly or becomes unresponsive, the system SHALL keep the browser and other tabs running and SHALL show a tab-level failure page offering to reload.

#### Scenario: Renderer crash
- **GIVEN** two tabs from different sites are open
- **WHEN** the renderer process of the first tab is terminated
- **THEN** the first tab shows a failure page with a reload action
- **AND** the second tab keeps working without reloading

#### Scenario: Reload after crash
- **GIVEN** a tab showing the renderer failure page
- **WHEN** the user chooses reload
- **THEN** the tab navigates again to its last committed URL

#### Scenario: Unresponsive renderer
- **GIVEN** a page runs an infinite script loop
- **WHEN** the engine reports the renderer as unresponsive
- **THEN** the user is offered to wait or to reload the tab

### Requirement: Browser process failure recovery
When a shared engine process of the content environment (for example the browser or network process) exits unexpectedly, the system SHALL recreate the environment and the affected web views and SHALL reload each affected tab's last committed URL, without restarting the application.

#### Scenario: Content browser process exits
- **GIVEN** a window with three open web content tabs
- **WHEN** the content environment's shared engine process terminates
- **THEN** within the measured recovery time all three tabs are re-created and reloaded at their last committed URLs
- **AND** the browser chrome remains responsive throughout

#### Scenario: Repeated failure
- **GIVEN** the content environment has failed three times within five minutes
- **WHEN** it fails again
- **THEN** the system stops automatic recovery and shows a message offering to restart the browser

### Requirement: Engine abstraction for testing
All browser behavior above the engine host SHALL depend only on the engine-independent interface, so that the same behavior can be exercised against a simulated engine on any development machine. Results obtained with the simulated engine or other fakes SHALL be reported as simulated evidence and SHALL NOT count as verification of real engine behavior on any platform.

#### Scenario: Tab behavior tested without the real engine
- **GIVEN** the simulated engine
- **WHEN** the tab-management behavior test suite runs on a machine without a real engine adapter
- **THEN** the suite runs without requiring the real rendering engine

#### Scenario: Simulated evidence is labelled
- **GIVEN** a scenario whose behavior depends on the engine is covered only by simulated-engine tests
- **WHEN** the traceability report is generated
- **THEN** the scenario is reported as simulated-only and not as verified on any platform

### Requirement: Platform engine adapters
Each platform the browser runs on SHALL use a real engine adapter that implements the engine-independent interface and passes the shared engine conformance suite on that platform. Windows is the release platform and Linux is a development and integration platform. A platform's acceptance SHALL NOT be reported as passed until its validation gates and real-engine tests have passed on that platform.

#### Scenario: Conformance on each real adapter
- **GIVEN** a real engine adapter for a platform
- **WHEN** the shared conformance suite runs on that platform
- **THEN** every conformance case passes on that platform
- **AND** any case that cannot pass is reported as a failure with a recorded engine limitation, never as passed

#### Scenario: Deferred platform not reported as passed
- **GIVEN** the Windows validation gates have not run
- **WHEN** acceptance status is reported
- **THEN** Windows acceptance is reported as deferred, not as passed

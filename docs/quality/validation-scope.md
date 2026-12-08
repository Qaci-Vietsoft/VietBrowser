# Validation scope

Every scenario of the change has one validation scope (design D12, D17, D18). `tools/trace` reads
this file; `engine-dependent` is the default and is not listed.

| Scope | Meaning | Verified on a platform by |
|---|---|---|
| `platform-independent` | The scenario's outcome is decided by engine-independent logic: protocol, policy, storage, classification, reducers, catalogs, or the UI on the mock protocol | A passing L1/L2 test on that platform, or real-engine/manual evidence |
| `engine-dependent` | The outcome depends on the real engine, native windows, the operating system or the built app | Only L3/L4 or manual evidence from that platform. L1/L2 alone gives `simulated-only` |
| `windows-only` | The scenario exists only on Windows (SmartScreen, Windows high contrast and text scaling, WebView2 runtime) | Windows evidence; `deferred` until then, `n/a` on Linux |

Rules for this list:

- A policy that D17 places in the platform-independent column is listed here only when the
  scenario's THEN is the core's decision, given inputs the engine reports (for example the popup
  policy, the scheme policy, origin-scoped permission decisions).
- When the THEN depends on engine fidelity, a native window, or the built app, the scenario stays
  engine-dependent, even if parts of it are tested at L1/L2. Examples: real navigation, the
  internal scheme from web content, window open and close, start-up markers.
- A requirement key applies to all of its scenarios.

## platform-independent

### trust-boundaries

- `trust-boundaries/trust-zones`: grant matrix and caller-context derivation in the core
- `trust-boundaries/validated-command-protocol`: protocol validation
- `trust-boundaries/internal-pages-are-scoped#internal-page-exceeds-its-grant`: grant matrix
- `trust-boundaries/forbidden-engine-configuration#forbidden-switch-in-release-configuration`: build-time scan
- `trust-boundaries/in-process-protocol-access-is-core-only`: the protocol has no raw developer-protocol method
- `trust-boundaries/security-event-logging`: log redaction

### engine-host

- `engine-host/engine-events-are-normalized`: normalization and late events (simulator)
- `engine-host/engine-abstraction-for-testing`: simulator and trace labelling
- `engine-host/platform-engine-adapters#deferred-platform-not-reported-as-passed`: reporting logic (xtask, trace)
- `engine-host/browser-process-failure-recovery#repeated-failure`: recovery policy (three failures in five minutes)

### browser-shell

- `browser-shell/diagnostics-without-personal-data`: redaction
- `browser-shell/performance-instrumentation#markers-disabled-from-network`: markers API has no network sink

### tab-management

- `tab-management/create-tab`: tab reducer; the UI focus on the mock protocol
- `tab-management/tab-identity-and-state#missing-title`: title fallback
- `tab-management/activate-tab`: UI state on the mock protocol
- `tab-management/close-tab#close-active-middle-tab`: activation rule
- `tab-management/close-tab#close-rightmost-active-tab`: activation rule
- `tab-management/new-window-requests-from-pages#popup-without-user-gesture`: popup policy
- `tab-management/reopen-closed-tab`: ring buffer

### navigation

- `navigation/navigate-to-url#script-url-from-omnibox`: omnibox classification
- `navigation/navigate-to-url#top-level-data-url-with-html`: scheme policy
- `navigation/history-navigation-controls#fresh-tab`: button state
- `navigation/history-navigation-controls#home`: home command resolves the home-page setting
- `navigation/external-protocol-handling#dangerous-scheme`: scheme blocklist

### omnibox

- `omnibox/input-classification`: classification and the host display policy
- `omnibox/default-scheme-is-https`: classification
- `omnibox/search-engine-query-construction`: search URL construction
- `omnibox/history-suggestions#diacritic-insensitive-match`: suggestion ranking
- `omnibox/history-suggestions#inline-autocomplete`: autocomplete logic and the UI on the mock protocol
- `omnibox/history-suggestions#backspace-cancels-autocomplete`: autocomplete logic and the UI on the mock protocol
- `omnibox/history-suggestions#suggestion-latency`: benchmark on the history store

### browsing-history

- `browsing-history/durable-local-storage#corrupted-database`: storage
- `browsing-history/search-history`: folding, search and the 100k benchmark
- `browsing-history/delete-history`: deletion and index cleanup

### browser-settings

- `browser-settings/typed-settings-with-defaults`: schema and defaults
- `browser-settings/validation-on-write`: validators
- `browser-settings/persistence-and-change-notification#survives-restart`: persistence
- `browser-settings/settings-file-resilience`: resilience
- `browser-settings/foundation-settings`: declared settings

### connection-security

- `connection-security/https-first-upgrade#local-network-exempt`: HTTPS-first policy

### site-permissions

- `site-permissions/deny-sensitive-permissions-by-default#unknown-permission-kind`: deny policy
- `site-permissions/denied-permission-indicator`: indicator lifecycle
- `site-permissions/permission-decisions-are-origin-scoped`: origin scoping

### localization

- `localization/supported-ui-languages#catalog-completeness`: catalog parity
- `localization/unicode-normalization`: NFC and folding

### accessibility

- `accessibility/automated-accessibility-checks`: axe in the local gate

## windows-only

- `engine-host/runtime-availability-check#runtime-missing`: the WebView2 runtime; the engine is a package dependency on Linux (D18)
- `browser-settings/security-sensitive-settings-require-confirmation`: SmartScreen toggle (D18)
- `safe-browsing/reputation-checking-enabled-by-default`: SmartScreen (C15, D18)
- `safe-browsing/warning-page`: SmartScreen (D18)
- `safe-browsing/reputation-setting-change-applies-to-all-tabs`: SmartScreen (D18)
- `safe-browsing/privacy-disclosure`: SmartScreen (D18)
- `accessibility/visual-accessibility`: Windows high contrast and text scaling (D18)

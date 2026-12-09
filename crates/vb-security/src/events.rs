//! Security events for the local security log (`trust-boundaries/security-event-logging`).
//!
//! Events are typed and have no field for payloads, page text, form data or credentials, so such
//! data cannot reach the log by construction. Origins are logged as scheme and host only.

use std::sync::{Arc, Mutex};

/// A security-relevant event.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum SecurityEvent {
    /// The router rejected a command.
    CommandRejected {
        /// Caller zone (`chrome`, `overlay`, `internal`, `content`, or `unknown`).
        zone: &'static str,
        /// Caller origin (see [`crate::CallerContext::origin`]).
        origin: String,
        /// The command type, when the envelope named a known one.
        command: Option<&'static str>,
        /// The error code returned (`UNAUTHORIZED`, `VALIDATION`, ...).
        code: &'static str,
    },
    /// A navigation was blocked by the URL policy or the chrome navigation lock.
    NavigationBlocked {
        /// The zone whose view tried to navigate.
        zone: &'static str,
        /// Redacted target (scheme and host).
        target: String,
        /// Why it was blocked (a fixed reason string).
        reason: &'static str,
    },
    /// A forbidden engine configuration was detected (build scan or runtime check).
    ForbiddenConfiguration {
        /// The engine adapter (`webkitgtk`, `webview2`).
        engine: &'static str,
        /// The forbidden setting, switch or variable name.
        item: String,
    },
    /// An engine-related environment variable was removed at startup.
    EnvironmentVariableIgnored {
        /// The variable name (never its value).
        name: String,
    },
    /// A certificate error on a top-level navigation.
    CertificateError {
        /// The host.
        host: String,
        /// The error kind name.
        error: &'static str,
    },
    /// A launch argument was ignored.
    LaunchArgumentIgnored {
        /// Its scheme, or `other`.
        scheme: String,
    },
}

impl SecurityEvent {
    /// A stable event type name for the log.
    pub fn kind(&self) -> &'static str {
        match self {
            SecurityEvent::CommandRejected { .. } => "command_rejected",
            SecurityEvent::NavigationBlocked { .. } => "navigation_blocked",
            SecurityEvent::ForbiddenConfiguration { .. } => "forbidden_configuration",
            SecurityEvent::EnvironmentVariableIgnored { .. } => "environment_variable_ignored",
            SecurityEvent::CertificateError { .. } => "certificate_error",
            SecurityEvent::LaunchArgumentIgnored { .. } => "launch_argument_ignored",
        }
    }

    /// One log line: `security <kind> key=value ...`. Values are quoted and escaped.
    pub fn to_log_line(&self) -> String {
        let q = |s: &str| format!("{s:?}");
        match self {
            SecurityEvent::CommandRejected {
                zone,
                origin,
                command,
                code,
            } => format!(
                "security {} zone={zone} origin={} command={} code={code}",
                self.kind(),
                q(origin),
                command.unwrap_or("-")
            ),
            SecurityEvent::NavigationBlocked {
                zone,
                target,
                reason,
            } => {
                format!(
                    "security {} zone={zone} target={} reason={reason}",
                    self.kind(),
                    q(target)
                )
            }
            SecurityEvent::ForbiddenConfiguration { engine, item } => {
                format!("security {} engine={engine} item={}", self.kind(), q(item))
            }
            SecurityEvent::EnvironmentVariableIgnored { name } => {
                format!("security {} name={}", self.kind(), q(name))
            }
            SecurityEvent::CertificateError { host, error } => {
                format!("security {} host={} error={error}", self.kind(), q(host))
            }
            SecurityEvent::LaunchArgumentIgnored { scheme } => {
                format!("security {} scheme={}", self.kind(), q(scheme))
            }
        }
    }
}

/// Destination of security events.
pub trait SecuritySink: Send + Sync {
    /// Records an event.
    fn record(&self, event: SecurityEvent);
}

/// An in-memory sink for tests and for buffering before the diagnostics log is open.
#[derive(Debug, Clone, Default)]
pub struct MemorySink {
    events: Arc<Mutex<Vec<SecurityEvent>>>,
}

impl MemorySink {
    /// An empty sink.
    pub fn new() -> Self {
        Self::default()
    }

    /// The events recorded so far.
    pub fn events(&self) -> Vec<SecurityEvent> {
        self.events.lock().map(|e| e.clone()).unwrap_or_default()
    }
}

impl SecuritySink for MemorySink {
    fn record(&self, event: SecurityEvent) {
        if let Ok(mut e) = self.events.lock() {
            e.push(event);
        }
    }
}

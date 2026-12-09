//! End-to-end test build only (feature `e2e`, never released; design D5). `config-scan` skips
//! files named `e2e.rs`.

/// Engine variables the e2e build keeps: WebKitWebDriver drives the chrome context through the
/// inspector server it announces in this variable.
pub(crate) const KEPT_ENGINE_VARIABLES: &[&str] = &["WEBKIT_INSPECTOR_SERVER"];

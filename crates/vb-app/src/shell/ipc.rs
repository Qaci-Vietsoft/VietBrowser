//! The chrome's command entry (design D7): one Tauri command into the core's router.
//!
//! The caller context is the calling webview: Tauri passes the [`tauri::Webview`] that delivered
//! the IPC request, and the core maps its label (`chrome-<windowId>`) to the chrome zone of that
//! window. Nothing in the envelope says who sent it (design D5). The chrome capability
//! (`capabilities/chrome.json`) allows this command to `chrome-*` webviews only; views the shell
//! did not create through Tauri (internal pages, overlays and content, which the adapter creates)
//! have no Tauri label, and Tauri refuses their IPC requests before any command runs.

use super::{not_ready, schedule_pump, with_shell};
use serde_json::Value;
use vb_core::router::Input;
use vb_protocol::Response;
use vb_security::views::ViewKey;

/// Routes one command envelope from a chrome webview to the core and returns its response.
///
/// Synchronous, so Tauri runs it on the main thread, which is the browser thread.
#[tauri::command]
pub fn vb_dispatch(webview: tauri::Webview, envelope: Value) -> Response {
    let key = ViewKey::Webview(webview.label().to_owned());
    let response = with_shell(|s| s.browser.handle(&key, Input::Value(&envelope)))
        .unwrap_or_else(|| not_ready(&envelope));
    // Deliver the events and shell requests the command caused.
    schedule_pump();
    response
}

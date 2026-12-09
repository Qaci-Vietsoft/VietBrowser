//! The per-view channel of internal pages and overlay views (design D2, D7), as the Linux shell
//! defines it (`crates/vb-app/src/shell/engine.rs`, module documentation):
//!
//! - the adapter registers the script message handler [`VIEW_CHANNEL_HANDLER`] on the user
//!   content manager of chrome-environment views only (internal pages and overlays), never on a
//!   content view; each string a page posts with
//!   `window.webkit.messageHandlers.vbView.postMessage(text)` is queued, unchanged, as a
//!   [`ViewMessage`] of the view that delivered it;
//! - the shell hands a page one string at a time: the adapter calls
//!   `call_async_javascript_function` with the body [`VIEW_CHANNEL_RECEIVE`] and the argument `m`
//!   set to the string, in the page's main world.
//!
//! The constants must equal the shell's (`VIEW_CHANNEL_HANDLER`, `VIEW_CHANNEL_RECEIVE` in
//! `vb-app`); the shell's glue checks that they do.

use vb_engine::ViewId;

/// Name of the script message handler of the per-view channel.
pub const VIEW_CHANNEL_HANDLER: &str = "vbView";

/// Body of the page function called, with the argument `m`, to hand a page one message.
pub const VIEW_CHANNEL_RECEIVE: &str = "if (window.__vbView) { window.__vbView.receive(m); }";

/// A message an internal page or overlay posted on its channel. Who sent it is the view, never
/// anything in the text.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ViewMessage {
    /// The view that delivered it.
    pub view: ViewId,
    /// The message text, unchanged.
    pub text: String,
}

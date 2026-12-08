//! The seam between the Linux shell and the engine adapter (design D1, D2, D4, D6).
//!
//! The core drives the engine only through [`vb_engine::EngineHost`]. The shell needs a few more
//! things from the adapter, all on the browser thread (the GTK main thread):
//!
//! - **Pre-flight** ([`EngineProvider::preflight`]): runs after the environment scrub and before
//!   GTK, Tauri or any engine context exists. The adapter checks the runtime version and the
//!   sandbox prerequisites (user namespaces, `bwrap`, the runtime-directory path length;
//!   feasibility finding S4). Since the shell forces the sandbox on every context of the process
//!   (finding S1), these prerequisites now hold for the chrome too. A failure stops the start with
//!   the browser's own message; there is never an unsandboxed fallback.
//! - **Creation** ([`EngineProvider::create`]): once GTK runs, before the first window.
//! - **Windows** ([`ShellEngine::attach_window`]): when the native window of a browser window
//!   exists, the shell hands the adapter its [`WindowSurface`]. The core creates a window's first
//!   views *before* the shell has created that window (`Browser::start` and `window.new` create
//!   the first tab at once), so the adapter must accept [`vb_engine::EngineHost::create_view`] for
//!   a [`HostId`] that is not attached yet, and place those views when it is.
//! - **Per-view channel** of internal pages and overlays ([`ShellEngine::take_view_messages`],
//!   [`ShellEngine::post_to_view`], [`ShellEngine::deliver_event`]): the adapter registers the
//!   script message handler on those views only (never on content views), queues what they post,
//!   and the shell routes it through the core with the caller context of the delivering view.
//! - **Waking** ([`ShellEngine::set_waker`]): after queueing engine events or channel messages, the
//!   adapter calls the waker; the shell then drains them. The adapter never calls the core.
//!
//! ## The per-view channel, page side
//!
//! The UI's engine-channel transport (`ui/src/lib/protocol/engine-channel.ts`) and the adapter
//! agree on this, and on nothing else:
//!
//! - The adapter registers the script message handler [`VIEW_CHANNEL_HANDLER`] on the user content
//!   manager of internal-page and overlay views. The page posts strings with
//!   `window.webkit.messageHandlers.vbView.postMessage(text)`; the adapter queues each string,
//!   unchanged, as a [`ViewMessage`] of the view that delivered it.
//! - [`ShellEngine::post_to_view`] and [`ShellEngine::deliver_event`] hand the page one string each:
//!   the adapter calls `call_async_javascript_function` with the body [`VIEW_CHANNEL_RECEIVE`] and
//!   the argument `m` set to the string, in the page's main world.
//! - The strings are the shell's business: the page first posts `{"vbChannel":"hello"}` and gets
//!   `{"kind":"context","context":{"windowId":..,"tabId":..}}` (or `"context":null` for a view the
//!   core does not know); then each command envelope gets `{"kind":"response","response":..}`, and
//!   each event of the window arrives as `{"kind":"event","event":..}`.

use crate::paths::DataDirs;
use std::rc::Rc;
use vb_engine::{EngineError, EngineHost, HostId, ViewId};

/// The native surfaces of one browser window, handed to the adapter once the window exists.
#[derive(Debug, Clone)]
pub struct WindowSurface {
    /// The native window (Tauri's `GtkApplicationWindow`). Browser shortcuts typed in a web view
    /// are taken from its `key-press-event` before the focused view sees them (design D2).
    pub window: gtk::ApplicationWindow,
    /// The `GtkOverlay` the shell put where the chrome webview was. Its main child is the chrome
    /// webview, at full size. The adapter adds its content container and its overlay views as
    /// overlay children and positions them from its own `get-child-position` handler, which must
    /// return `false` for children it does not own.
    pub overlay: gtk::Overlay,
    /// The chrome webview. Its `WebKitWebContext` is the chrome environment
    /// ([`vb_engine::EnvKind::Chrome`]): internal pages and overlay views belong in it. The shell
    /// has registered the `vietbrowser:` internal scheme on that context, and only on it.
    pub chrome: webkit2gtk::WebView,
}

/// What the adapter created for a window when it was attached.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct AttachedWindow {
    /// Overlay views (zone Z1 overlay, design D2). The shell registers each one with the core
    /// (`Browser::attach_overlay`), so that what it posts on its channel gets the overlay grant.
    pub overlays: Vec<ViewId>,
}

/// A message an internal page or an overlay posted on its per-view channel: one command envelope
/// (design D7), as JSON text. Who sent it is the view, never anything in the text.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ViewMessage {
    /// The view that delivered it.
    pub view: ViewId,
    /// The message text.
    pub text: String,
}

/// Name of the per-view channel's script message handler (see the module documentation).
pub const VIEW_CHANNEL_HANDLER: &str = "vbView";

/// Body of the page function the adapter calls, with the argument `m`, to hand a page one message
/// of the per-view channel (see the module documentation).
pub const VIEW_CHANNEL_RECEIVE: &str = "if (window.__vbView) { window.__vbView.receive(m); }";

/// Wakes the shell on the browser thread to drain engine events and channel messages. Calling it
/// is cheap and may happen any number of times; it never runs the core re-entrantly.
pub type Waker = Rc<dyn Fn()>;

/// The engine adapter as the Linux shell drives it. Every method runs on the browser thread.
pub trait ShellEngine: EngineHost {
    /// Stores the waker to call after queueing events or channel messages.
    fn set_waker(&mut self, waker: Waker);

    /// The native window of `host` exists: place its views (including any created before) and
    /// create its overlay views.
    fn attach_window(
        &mut self,
        host: HostId,
        surface: &WindowSurface,
    ) -> Result<AttachedWindow, EngineError>;

    /// The native window of `host` is about to be destroyed; its views are already closed.
    fn detach_window(&mut self, host: HostId);

    /// Messages posted on per-view channels since the last call, in order.
    fn take_view_messages(&mut self) -> Vec<ViewMessage>;

    /// Delivers a response (JSON text) to the internal page or overlay view that sent a command.
    fn post_to_view(&mut self, view: ViewId, json: &str);

    /// Delivers an event envelope (JSON text) of window `host` to its internal pages and overlays.
    fn deliver_event(&mut self, host: HostId, json: &str);

    /// Test command channel (`e2e` build only): runs an adapter command on content views, such as
    /// evaluating script in a tab's view or reading its geometry. Returns the reply unused when
    /// the adapter does not know the command; the shell then reports it as unknown.
    #[cfg(feature = "e2e")]
    fn e2e_command(
        &mut self,
        command: &str,
        args: &serde_json::Value,
        reply: crate::e2e::Reply,
    ) -> Option<crate::e2e::Reply> {
        let _ = (command, args);
        Some(reply)
    }
}

/// A start-up check failure: the browser shows `message` (with its `.description` attribute) from
/// the localization catalogs and does not start.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct PreflightFailure {
    /// Fluent message id in `locales/*/errors.ftl` (for example `runtime-update-required`).
    pub message: &'static str,
    /// Arguments of the message.
    pub args: Vec<(&'static str, String)>,
    /// Fixed reason text for the diagnostics log (never user or page data).
    pub reason: &'static str,
}

/// Creates the engine adapter.
pub trait EngineProvider {
    /// Short name for the diagnostics log.
    fn name(&self) -> &'static str;

    /// Start-up checks, after the environment scrub and before GTK or any engine context exists.
    fn preflight(&self, dirs: &DataDirs) -> Result<(), PreflightFailure>;

    /// Creates the engine on the browser thread once GTK runs, before the first window.
    fn create(&self, dirs: &DataDirs) -> Result<Box<dyn ShellEngine>, EngineError>;
}

// The core is generic over its engine; the shell gives it the adapter as a trait object.
impl EngineHost for Box<dyn ShellEngine> {
    fn create_view(&mut self, req: vb_engine::CreateView) -> Result<ViewId, EngineError> {
        (**self).create_view(req)
    }
    fn close_view(&mut self, view: ViewId) {
        (**self).close_view(view)
    }
    fn request_close(&mut self, view: ViewId) {
        (**self).request_close(view)
    }
    fn navigate(&mut self, view: ViewId, url: &vb_engine::Url) -> Result<(), EngineError> {
        (**self).navigate(view, url)
    }
    fn decide_navigation(
        &mut self,
        view: ViewId,
        nav: vb_engine::NavId,
        decision: vb_engine::NavDecision,
    ) {
        (**self).decide_navigation(view, nav, decision)
    }
    fn go_back(&mut self, view: ViewId) {
        (**self).go_back(view)
    }
    fn go_forward(&mut self, view: ViewId) {
        (**self).go_forward(view)
    }
    fn reload(&mut self, view: ViewId, bypass_cache: bool) {
        (**self).reload(view, bypass_cache)
    }
    fn stop(&mut self, view: ViewId) {
        (**self).stop(view)
    }
    fn set_visible(&mut self, view: ViewId, visible: bool) {
        (**self).set_visible(view, visible)
    }
    fn focus_view(&mut self, view: ViewId) {
        (**self).focus_view(view)
    }
    fn set_bounds(&mut self, host: HostId, rect: vb_engine::Rect) {
        (**self).set_bounds(host, rect)
    }
    fn respond_new_window(
        &mut self,
        request: vb_engine::RequestId,
        response: vb_engine::NewWindowResponse,
    ) {
        (**self).respond_new_window(request, response)
    }
    fn respond_permission(
        &mut self,
        request: vb_engine::RequestId,
        decision: vb_engine::PermissionDecision,
    ) {
        (**self).respond_permission(request, decision)
    }
    fn respond_dialog(
        &mut self,
        request: vb_engine::RequestId,
        response: vb_engine::DialogResponse,
    ) {
        (**self).respond_dialog(request, response)
    }
    fn respond_external_scheme(&mut self, request: vb_engine::RequestId, launch: bool) {
        (**self).respond_external_scheme(request, launch)
    }
    fn allow_certificate(&mut self, host: &str) {
        (**self).allow_certificate(host)
    }
    fn terminate_renderer(&mut self, view: ViewId) {
        (**self).terminate_renderer(view)
    }
    fn recreate_environment(&mut self, env: vb_engine::EnvKind) -> Result<(), EngineError> {
        (**self).recreate_environment(env)
    }
    fn exit_fullscreen(&mut self, view: ViewId) {
        (**self).exit_fullscreen(view)
    }
    fn set_content_languages(&mut self, tags: &[String]) {
        (**self).set_content_languages(tags)
    }
    fn set_reputation_checking(&mut self, enabled: bool) {
        (**self).set_reputation_checking(enabled)
    }
    fn clear_browsing_data(
        &mut self,
        kinds: vb_engine::DataKinds,
        since_unix_ms: Option<i64>,
    ) -> vb_engine::RequestId {
        (**self).clear_browsing_data(kinds, since_unix_ms)
    }
    fn take_events(&mut self) -> Vec<vb_engine::EngineEvent> {
        (**self).take_events()
    }
}

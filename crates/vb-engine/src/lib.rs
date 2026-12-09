//! Engine-independent interface, engine events and the shared conformance suite (design D4).
//!
//! The core (`vb-core`) drives a rendering engine only through [`EngineHost`] and learns what the
//! engine did only from [`EngineEvent`]s. Three crates implement the interface: the WebKitGTK
//! adapter on Linux, the WebView2 adapter on Windows, and the deterministic simulated engine
//! (`vb-engine-sim`) used by behavior tests on any OS.
//!
//! # Threading
//!
//! Nothing here requires `Send` or `Sync`. Engine objects live on the browser thread (on Linux the
//! GTK main thread, which WebKitGTK requires; on Windows the STA UI thread of WebView2), and so
//! does the core (design D6). An adapter queues the events its engine reports; the platform glue
//! calls the core, which drains them with [`EngineHost::take_events`]. No callback ever re-enters
//! the core.
//!
//! # Events
//!
//! Every event that concerns a view carries its [`ViewId`] ([`EngineEvent::view`]). The core drops
//! events for views it does not know or has closed, so a late event can never create or change a
//! tab (`engine-host/engine-events-are-normalized`).
//!
//! # Deferrals
//!
//! Some events are requests the engine waits on: a navigation about to start
//! ([`EngineEvent::NavigationStarting`], answered with [`EngineHost::decide_navigation`]), a new
//! window ([`EngineHost::respond_new_window`]), a permission ([`EngineHost::respond_permission`]),
//! a script dialog or before-unload confirmation ([`EngineHost::respond_dialog`]) and an external
//! application ([`EngineHost::respond_external_scheme`]). Each carries an id; the core may answer
//! at any later time, after any number of [`EngineHost::take_events`] calls (a dialog waits for
//! the user). An adapter keeps the engine's deferral object (WebView2 `GetDeferral`, a referenced
//! WebKitGTK policy decision or permission request) until the answer arrives. An answer for an
//! unknown or already answered id is ignored.
//!
//! An engine that must answer a new-window request synchronously (WebKitGTK's `create` signal
//! returns the new view) creates the related view before it reports the request and hands that
//! view out when the core calls [`EngineHost::create_view`] with [`CreateView::popup_for`] set; a
//! denial destroys it unshown.
//!
//! # Evidence
//!
//! Results obtained with the simulated engine prove engine-independent logic only. A behavior
//! that depends on the engine is verified on a platform only by the conformance suite
//! (`conformance`, feature `conformance`) or end-to-end tests run against that platform's real
//! adapter (design D4, D12).
#![forbid(unsafe_code)]

use std::fmt;

pub use url::Url;
pub use vb_protocol::{CertErrorKind, CertificateInfo, DataKinds, PermissionKind};

#[cfg(feature = "conformance")]
pub mod conformance;

macro_rules! id_type {
    ($(#[$m:meta])* $name:ident($inner:ty)) => {
        $(#[$m])*
        #[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
        pub struct $name(pub $inner);

        impl fmt::Display for $name {
            fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
                write!(f, "{}", self.0)
            }
        }
    };
}

id_type!(
    /// A web view created by [`EngineHost::create_view`]. Never reused within one host.
    ViewId(u64)
);
id_type!(
    /// A native browser window that hosts views; the core uses its window id.
    HostId(u32)
);
id_type!(
    /// One navigation of one view, assigned by the engine when it reports
    /// [`EngineEvent::NavigationStarting`] (or a same-document commit). Unique within one host.
    NavId(u64)
);
id_type!(
    /// A request the engine waits on (a deferral): new window, permission, dialog, external
    /// application, browsing-data clearing. Unique within one host.
    RequestId(u64)
);

/// The two engine environments (engine-host/engine-environments): each has its own data
/// directory, and web content never shares one with the browser's own pages.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum EnvKind {
    /// The privileged environment of the browser chrome, overlays and internal pages (zones Z1,
    /// Z2). The internal scheme is registered only here.
    Chrome,
    /// The environment of web content (zone Z3): no script bridge, no internal scheme.
    Content,
}

/// A rectangle in device-independent pixels, relative to the host window's client area.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Rect {
    /// Left edge.
    pub x: f64,
    /// Top edge.
    pub y: f64,
    /// Width (never negative).
    pub width: f64,
    /// Height (never negative).
    pub height: f64,
}

/// What [`EngineHost::create_view`] creates.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct CreateView {
    /// The environment the view belongs to.
    pub env: EnvKind,
    /// The window that hosts it.
    pub host: HostId,
    /// Set when the view answers a [`EngineEvent::NewWindowRequested`]: the view is related to
    /// the requesting page (opener relationship) and loads the requested URL by itself once
    /// passed to [`EngineHost::respond_new_window`].
    pub popup_for: Option<RequestId>,
}

/// Which frame a navigation belongs to.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Frame {
    /// The view's main frame (a top-level navigation).
    Main,
    /// An iframe.
    Sub,
}

/// Why a navigation started, as far as the engine knows.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum NavCause {
    /// The browser asked for it ([`EngineHost::navigate`], [`EngineHost::reload`] and the
    /// history moves). The core knows which.
    Browser,
    /// The user followed a link.
    Link,
    /// The user submitted a form.
    Form,
    /// The page reloaded itself, or the user reloaded through the engine.
    Reload,
    /// Session history traversal started by the page (`history.back()`).
    BackForward,
    /// Script set the location or opened the URL without a link.
    Script,
    /// Anything else (server or meta redirects report `is_redirect`).
    Other,
}

/// The core's answer to [`EngineEvent::NavigationStarting`].
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum NavDecision {
    /// Let the navigation proceed.
    Allow,
    /// Cancel it: nothing is loaded, no commit follows, and the navigation completes as
    /// [`NavOutcome::Cancelled`].
    Cancel,
}

/// Network-level failure classes an engine reports.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum NetError {
    /// The host name did not resolve.
    NameNotResolved,
    /// The server refused the connection.
    ConnectionRefused,
    /// The connection or response timed out.
    TimedOut,
    /// The device has no network connectivity.
    InternetDisconnected,
    /// Another connection failure (reset, closed, unreachable).
    ConnectionFailed,
    /// The server's certificate was rejected; a [`EngineEvent::CertificateError`] precedes it.
    Certificate,
    /// Any other failure.
    Other,
}

/// How a navigation ended.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum NavOutcome {
    /// The document loaded.
    Succeeded,
    /// The navigation failed. The engine shows nothing for it: error pages are the browser's.
    Failed(NetError),
    /// Stopped, cancelled by the core, or replaced by another navigation.
    Cancelled,
}

/// Mixed content on an HTTPS document.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum MixedContent {
    /// None.
    None,
    /// Insecure passive content (images, media) was displayed.
    Displayed,
    /// Insecure active content (script, frames) ran.
    Ran,
}

/// What the engine knows about the connection of a committed document.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SecurityInfo {
    /// The server certificate's details, when the engine provides them (never invented).
    pub certificate: Option<CertificateInfo>,
    /// The connection has certificate errors that were allowed ([`EngineHost::allow_certificate`]).
    pub certificate_errors: bool,
    /// Mixed content seen so far.
    pub mixed_content: MixedContent,
}

/// Kind of a script dialog.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum ScriptDialogKind {
    /// `alert()`
    Alert,
    /// `confirm()`
    Confirm,
    /// `prompt()`, with its default text.
    Prompt {
        /// The default text.
        default_text: String,
    },
}

/// The answer to a script dialog or a before-unload confirmation.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DialogResponse {
    /// OK / Leave (true) or Cancel / Stay (false).
    pub accept: bool,
    /// Text entered in a `prompt()` dialog.
    pub text: Option<String>,
}

/// The answer to a new-window request.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum NewWindowResponse {
    /// No window: the page's `window.open` returns `null`.
    Deny,
    /// Use this view, created with [`CreateView::popup_for`] set to the request.
    Allow(ViewId),
}

/// The answer to a permission request. The foundation grants nothing (site-permissions): there
/// is deliberately no way to allow.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum PermissionDecision {
    /// Deny with the engine's standard denied result, without any engine prompt.
    Deny,
}

/// A renderer process problem.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum RendererFailure {
    /// The renderer process ended unexpectedly.
    Crashed,
    /// The renderer stopped responding (for example an endless script loop).
    Unresponsive,
}

/// A key, as an adapter describes a native key press for [`Shortcut::for_key`]: the named keys
/// that browser shortcuts use, or the character a key produces.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Key {
    /// A key that produces a character: a letter (either case) or a digit. Adapters report the
    /// key's Latin character when the keyboard layout has one.
    Char(char),
    /// F4.
    F4,
    /// F5.
    F5,
    /// F6.
    F6,
    /// Tab (including Shift+Tab, which some platforms report as a separate key).
    Tab,
    /// Page Up.
    PageUp,
    /// Page Down.
    PageDown,
    /// Left arrow.
    ArrowLeft,
    /// Right arrow.
    ArrowRight,
    /// Escape.
    Escape,
    /// Any other key.
    Other,
}

/// A key press with its modifier state.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub struct KeyPress {
    /// The key.
    pub key: Key,
    /// Control is held.
    pub ctrl: bool,
    /// Shift is held.
    pub shift: bool,
    /// Alt is held.
    pub alt: bool,
    /// The Super (Windows) key is held.
    pub meta: bool,
}

impl KeyPress {
    /// The key without modifiers.
    pub fn plain(key: Key) -> Self {
        KeyPress {
            key,
            ctrl: false,
            shift: false,
            alt: false,
            meta: false,
        }
    }

    /// The key with Control.
    pub fn ctrl(key: Key) -> Self {
        KeyPress {
            ctrl: true,
            ..Self::plain(key)
        }
    }

    /// The key with Alt.
    pub fn alt(key: Key) -> Self {
        KeyPress {
            alt: true,
            ..Self::plain(key)
        }
    }

    /// The same press with Shift held as well.
    pub fn with_shift(self) -> Self {
        KeyPress {
            shift: true,
            ..self
        }
    }
}

/// A browser keyboard shortcut that engine adapters reserve in web views (browser-shell
/// "Keyboard shortcuts", design D2): pressed while a view has keyboard focus, the key is taken
/// before the page receives it and reported as [`EngineEvent::ShortcutPressed`]. The core
/// carries out the same action as the chrome does for the same key while the chrome has focus.
///
/// Escape (stop loading in the chrome) is not reserved: pages rely on it, and leaving fullscreen
/// with Escape is the engine's own behavior.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Shortcut {
    /// Ctrl+T.
    NewTab,
    /// Ctrl+W, Ctrl+F4.
    CloseTab,
    /// Ctrl+Shift+T.
    ReopenClosedTab,
    /// Ctrl+Tab, Ctrl+Page Down.
    NextTab,
    /// Ctrl+Shift+Tab, Ctrl+Page Up.
    PreviousTab,
    /// Ctrl+1 to Ctrl+8: the tab at this index (0 to 7), if there is one.
    SelectTab(u8),
    /// Ctrl+9.
    LastTab,
    /// Ctrl+N.
    NewWindow,
    /// Ctrl+L, Alt+D: the omnibox takes focus with its text selected.
    FocusOmnibox,
    /// F5, Ctrl+R.
    Reload,
    /// Ctrl+F5, Shift+F5, Ctrl+Shift+R.
    HardReload,
    /// Alt+Left.
    Back,
    /// Alt+Right.
    Forward,
    /// F6: focus moves to the chrome's toolbar.
    NextRegion,
    /// Shift+F6: focus moves to the chrome's tab strip.
    PreviousRegion,
}

impl Shortcut {
    /// The reserved shortcut bound to a key press, if any. The bindings are those of the chrome
    /// (`ui/src/chrome/shortcuts.ts`), except that Escape is not reserved.
    pub fn for_key(press: &KeyPress) -> Option<Shortcut> {
        use Shortcut as S;
        if press.meta {
            return None;
        }
        let key = match press.key {
            Key::Char(c) => Key::Char(c.to_ascii_lowercase()),
            k => k,
        };
        let ctrl = press.ctrl && !press.alt;
        let plain_ctrl = ctrl && !press.shift;
        let ctrl_shift = ctrl && press.shift;
        let none = !press.ctrl && !press.alt && !press.shift;
        let alt_only = press.alt && !press.ctrl && !press.shift;
        let shift_only = press.shift && !press.ctrl && !press.alt;
        Some(match key {
            Key::F6 if !press.ctrl && !press.alt => {
                if press.shift {
                    S::PreviousRegion
                } else {
                    S::NextRegion
                }
            }
            Key::Char('t') if plain_ctrl => S::NewTab,
            Key::Char('t') if ctrl_shift => S::ReopenClosedTab,
            Key::Char('w') | Key::F4 if plain_ctrl => S::CloseTab,
            Key::Char('n') if plain_ctrl => S::NewWindow,
            Key::Tab | Key::PageDown if plain_ctrl => S::NextTab,
            Key::Tab if ctrl_shift => S::PreviousTab,
            Key::PageUp if plain_ctrl => S::PreviousTab,
            Key::Char(c @ '1'..='8') if plain_ctrl => S::SelectTab(c as u8 - b'1'),
            Key::Char('9') if plain_ctrl => S::LastTab,
            Key::Char('l') if plain_ctrl => S::FocusOmnibox,
            Key::Char('d') if alt_only => S::FocusOmnibox,
            Key::F5 if plain_ctrl || shift_only => S::HardReload,
            Key::Char('r') if ctrl_shift => S::HardReload,
            Key::F5 if none => S::Reload,
            Key::Char('r') if plain_ctrl => S::Reload,
            Key::ArrowLeft if alt_only => S::Back,
            Key::ArrowRight if alt_only => S::Forward,
            _ => return None,
        })
    }
}

/// Why an engine call failed.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum EngineError {
    /// The engine could not create a view.
    CreateFailed(String),
    /// The view does not exist (closed, or never created by this host).
    UnknownView(ViewId),
    /// The environment has failed and was not recreated yet.
    EnvironmentFailed(EnvKind),
    /// The engine cannot do this.
    Unsupported(&'static str),
}

impl fmt::Display for EngineError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            EngineError::CreateFailed(m) => write!(f, "cannot create view: {m}"),
            EngineError::UnknownView(v) => write!(f, "unknown view {v}"),
            EngineError::EnvironmentFailed(e) => write!(f, "{e:?} environment has failed"),
            EngineError::Unsupported(what) => write!(f, "unsupported: {what}"),
        }
    }
}

impl std::error::Error for EngineError {}

/// Something the engine reports. Ordering within one view is preserved.
#[derive(Debug, Clone, PartialEq)]
pub enum EngineEvent {
    /// A navigation is about to start. The engine waits for [`EngineHost::decide_navigation`]
    /// before loading anything. Redirects report a new `NavigationStarting` with the same `nav`
    /// and `is_redirect` set, and wait for a decision again. URLs whose scheme the engine does not
    /// load itself are reported as [`EngineEvent::ExternalSchemeRequested`] instead.
    NavigationStarting {
        /// The view.
        view: ViewId,
        /// The navigation.
        nav: NavId,
        /// The target.
        url: Url,
        /// Main frame or iframe.
        frame: Frame,
        /// Why it started.
        cause: NavCause,
        /// Whether a user gesture (click, key press) started it.
        user_gesture: bool,
        /// Whether this is a redirect of an earlier start of `nav`.
        is_redirect: bool,
    },
    /// A navigation committed: the view now shows a document from `url`. Same-document
    /// navigations (fragment, history API) commit with `is_same_document` and a fresh `nav`, and
    /// are not preceded by `NavigationStarting` or followed by `NavigationCompleted`.
    NavigationCommitted {
        /// The view.
        view: ViewId,
        /// The navigation.
        nav: NavId,
        /// The committed URL.
        url: Url,
        /// Main frame or iframe (engines may not report iframe commits).
        frame: Frame,
        /// Whether the document stayed the same.
        is_same_document: bool,
    },
    /// A main-frame navigation ended.
    NavigationCompleted {
        /// The view.
        view: ViewId,
        /// The navigation.
        nav: NavId,
        /// How it ended.
        outcome: NavOutcome,
    },
    /// Load progress of the current main-frame navigation, between 0 and 1.
    LoadProgress {
        /// The view.
        view: ViewId,
        /// The estimate.
        progress: f64,
    },
    /// The document's own title changed; empty when the document has none.
    TitleChanged {
        /// The view.
        view: ViewId,
        /// The title, as the page set it.
        title: String,
    },
    /// The favicon changed.
    FaviconChanged {
        /// The view.
        view: ViewId,
        /// The favicon URL, if any.
        url: Option<Url>,
    },
    /// Back/forward availability changed.
    HistoryAvailability {
        /// The view.
        view: ViewId,
        /// Whether there is an entry to go back to.
        can_back: bool,
        /// Whether there is an entry to go forward to.
        can_forward: bool,
    },
    /// The connection security of the document committed from `url` changed (reported after
    /// its commit, and again when mixed content appears).
    SecurityStateChanged {
        /// The view.
        view: ViewId,
        /// The document the information describes.
        url: Url,
        /// The information.
        info: SecurityInfo,
    },
    /// A certificate error. For a main-frame navigation nothing from the site is rendered and
    /// the navigation then completes as `Failed(NetError::Certificate)`. Subresources with an
    /// invalid certificate are blocked by the engine; adapters that can tell report them with
    /// `top_level: false`.
    CertificateError {
        /// The view.
        view: ViewId,
        /// The navigation, for main-frame errors.
        nav: Option<NavId>,
        /// The URL whose certificate was rejected.
        url: Url,
        /// Its host.
        host: String,
        /// The error.
        error: CertErrorKind,
        /// Whether the host has an HSTS policy; `None` when the engine cannot tell.
        is_hsts: Option<bool>,
        /// Whether it is the main frame's document.
        top_level: bool,
    },
    /// The page asked for a new window (a link with a new-window target, `window.open`).
    /// Answer with [`EngineHost::respond_new_window`].
    NewWindowRequested {
        /// The opener view.
        view: ViewId,
        /// The deferral.
        request: RequestId,
        /// The requested URL.
        url: Url,
        /// Whether a user gesture started it.
        user_gesture: bool,
    },
    /// The page asked for a permission. Answer with [`EngineHost::respond_permission`]; the
    /// engine shows no prompt of its own.
    PermissionRequested {
        /// The view.
        view: ViewId,
        /// The deferral.
        request: RequestId,
        /// The requesting origin (an iframe's origin when an iframe asks).
        origin: String,
        /// The top-level origin when it differs from `origin`.
        embedding_origin: Option<String>,
        /// The permission; kinds the adapter does not recognize are [`PermissionKind::Other`].
        kind: PermissionKind,
    },
    /// The page navigated to a URL whose scheme the engine does not load (`mailto:`, other
    /// applications' schemes). Nothing is loaded or launched until
    /// [`EngineHost::respond_external_scheme`] allows it.
    ExternalSchemeRequested {
        /// The view.
        view: ViewId,
        /// The deferral.
        request: RequestId,
        /// The requested URI.
        uri: String,
        /// The requesting page's origin (`null` when opaque).
        origin: String,
        /// Whether a user gesture started it. Browser-initiated navigations count as gestures.
        user_gesture: bool,
    },
    /// The page opened a script dialog; its script waits for [`EngineHost::respond_dialog`]. The
    /// engine shows no dialog of its own.
    ScriptDialog {
        /// The view.
        view: ViewId,
        /// The deferral.
        request: RequestId,
        /// Alert, confirm or prompt.
        kind: ScriptDialogKind,
        /// The page's origin.
        origin: String,
        /// The page's message.
        message: String,
    },
    /// The page's before-unload handler asks to confirm leaving (on
    /// [`EngineHost::request_close`] or a navigation away). Answer with
    /// [`EngineHost::respond_dialog`]: accept leaves.
    BeforeUnloadDialog {
        /// The view.
        view: ViewId,
        /// The deferral.
        request: RequestId,
    },
    /// The view may be closed: its before-unload handlers allowed it (or it had none). Sent
    /// after [`EngineHost::request_close`]. The view stays alive until
    /// [`EngineHost::close_view`].
    CloseApproved {
        /// The view.
        view: ViewId,
    },
    /// The page entered or left fullscreen.
    FullscreenChanged {
        /// The view.
        view: ViewId,
        /// Whether it is now fullscreen.
        fullscreen: bool,
    },
    /// A download started (the engine's default download handling applies).
    DownloadStarting {
        /// The view.
        view: ViewId,
        /// The suggested file name.
        file_name: String,
    },
    /// The view's renderer failed. Not reported for [`EngineHost::terminate_renderer`].
    RendererFailed {
        /// The view.
        view: ViewId,
        /// Crash or hang.
        kind: RendererFailure,
    },
    /// An unresponsive renderer responds again.
    RendererResponsive {
        /// The view.
        view: ViewId,
    },
    /// A reserved browser shortcut ([`Shortcut::for_key`]) was pressed while `view` had keyboard
    /// focus. The adapter takes the key before the page receives it, so the page sees no key
    /// event for it and cannot prevent the shortcut; every other key reaches the page.
    ShortcutPressed {
        /// The focused view.
        view: ViewId,
        /// The shortcut.
        shortcut: Shortcut,
    },
    /// A shared process of an environment (browser or network process) failed. Every view of
    /// that environment is gone; no further events are reported for them. Use
    /// [`EngineHost::recreate_environment`] before creating views in it again.
    EnvironmentFailed {
        /// The environment.
        env: EnvKind,
    },
    /// A [`EngineHost::clear_browsing_data`] request finished.
    BrowsingDataCleared {
        /// The request.
        request: RequestId,
    },
}

impl EngineEvent {
    /// The view the event concerns; `None` for environment-wide events.
    pub fn view(&self) -> Option<ViewId> {
        use EngineEvent as E;
        match self {
            E::NavigationStarting { view, .. }
            | E::NavigationCommitted { view, .. }
            | E::NavigationCompleted { view, .. }
            | E::LoadProgress { view, .. }
            | E::TitleChanged { view, .. }
            | E::FaviconChanged { view, .. }
            | E::HistoryAvailability { view, .. }
            | E::SecurityStateChanged { view, .. }
            | E::CertificateError { view, .. }
            | E::NewWindowRequested { view, .. }
            | E::PermissionRequested { view, .. }
            | E::ExternalSchemeRequested { view, .. }
            | E::ScriptDialog { view, .. }
            | E::BeforeUnloadDialog { view, .. }
            | E::CloseApproved { view }
            | E::FullscreenChanged { view, .. }
            | E::DownloadStarting { view, .. }
            | E::RendererFailed { view, .. }
            | E::RendererResponsive { view }
            | E::ShortcutPressed { view, .. } => Some(*view),
            E::EnvironmentFailed { .. } | E::BrowsingDataCleared { .. } => None,
        }
    }

    /// The deferral the event carries, if the engine waits for an answer.
    pub fn request(&self) -> Option<RequestId> {
        use EngineEvent as E;
        match self {
            E::NewWindowRequested { request, .. }
            | E::PermissionRequested { request, .. }
            | E::ExternalSchemeRequested { request, .. }
            | E::ScriptDialog { request, .. }
            | E::BeforeUnloadDialog { request, .. } => Some(*request),
            _ => None,
        }
    }
}

/// The engine as the core sees it (design D4). Implemented by each platform adapter and by the
/// simulated engine. All methods are called on the browser thread.
pub trait EngineHost {
    /// Creates a view in `req.env`, hosted by `req.host`, initially hidden and showing nothing.
    fn create_view(&mut self, req: CreateView) -> Result<ViewId, EngineError>;

    /// Releases a view at once, without running before-unload handlers. Pending requests of the
    /// view are dropped (the page sees them cancelled) and no event for it is reported afterwards.
    fn close_view(&mut self, view: ViewId);

    /// Asks to close a view the way the user closes a tab: the page's before-unload handler may
    /// ask for confirmation ([`EngineEvent::BeforeUnloadDialog`]). Reports
    /// [`EngineEvent::CloseApproved`] when the view may close; nothing when the user stays.
    fn request_close(&mut self, view: ViewId);

    /// Starts a browser-initiated navigation of the main frame. The URL has passed the core's URL
    /// policy. The navigation is reported like any other ([`EngineEvent::NavigationStarting`] with
    /// [`NavCause::Browser`]).
    fn navigate(&mut self, view: ViewId, url: &Url) -> Result<(), EngineError>;

    /// Answers a [`EngineEvent::NavigationStarting`].
    fn decide_navigation(&mut self, view: ViewId, nav: NavId, decision: NavDecision);

    /// Goes back one session-history entry, if any.
    fn go_back(&mut self, view: ViewId);

    /// Goes forward one session-history entry, if any.
    fn go_forward(&mut self, view: ViewId);

    /// Reloads the current entry, bypassing caches when `bypass_cache` is set.
    fn reload(&mut self, view: ViewId, bypass_cache: bool);

    /// Stops the current navigation; it completes as [`NavOutcome::Cancelled`].
    fn stop(&mut self, view: ViewId);

    /// Shows or hides a view. Only a visible view receives input; a hidden view loses keyboard
    /// focus.
    fn set_visible(&mut self, view: ViewId, visible: bool);

    /// Moves keyboard focus in the view's window into a visible view (F6 from the chrome into web
    /// content). Does nothing for a hidden, closed or unknown view. While a view has focus,
    /// reserved shortcuts are reported as [`EngineEvent::ShortcutPressed`].
    fn focus_view(&mut self, view: ViewId);

    /// Sets the content area of a host window; visible views fill it.
    fn set_bounds(&mut self, host: HostId, rect: Rect);

    /// Answers a [`EngineEvent::NewWindowRequested`].
    fn respond_new_window(&mut self, request: RequestId, response: NewWindowResponse);

    /// Answers a [`EngineEvent::PermissionRequested`].
    fn respond_permission(&mut self, request: RequestId, decision: PermissionDecision);

    /// Answers a [`EngineEvent::ScriptDialog`] or [`EngineEvent::BeforeUnloadDialog`].
    fn respond_dialog(&mut self, request: RequestId, response: DialogResponse);

    /// Answers a [`EngineEvent::ExternalSchemeRequested`]: launch the application or not.
    fn respond_external_scheme(&mut self, request: RequestId, launch: bool);

    /// Accepts certificate errors of `host` for the rest of the session (never persisted). The
    /// core then navigates again.
    fn allow_certificate(&mut self, host: &str);

    /// Ends the view's renderer without reporting [`EngineEvent::RendererFailed`] (used to reload
    /// an unresponsive page). The next navigation starts a new renderer.
    fn terminate_renderer(&mut self, view: ViewId);

    /// Recreates a failed environment; views can be created in it again.
    fn recreate_environment(&mut self, env: EnvKind) -> Result<(), EngineError>;

    /// Makes the page leave fullscreen.
    fn exit_fullscreen(&mut self, view: ViewId);

    /// Sets the content languages, most preferred first (BCP 47 tags such as `vi`, `en`). Engines
    /// derive the `Accept-Language` header from them ([`accept_language`]); later requests use
    /// the new list.
    fn set_content_languages(&mut self, tags: &[String]);

    /// Turns the engine's reputation service (SmartScreen) on or off. Engines without one ignore
    /// it.
    fn set_reputation_checking(&mut self, enabled: bool);

    /// Clears the content environment's browsing data modified since `since_unix_ms` (all of it
    /// when `None`); [`EngineEvent::BrowsingDataCleared`] reports completion.
    fn clear_browsing_data(&mut self, kinds: DataKinds, since_unix_ms: Option<i64>) -> RequestId;

    /// The events reported since the last call, in order.
    fn take_events(&mut self) -> Vec<EngineEvent>;
}

/// The `Accept-Language` header value for content languages in preference order:
/// `["vi", "en"]` gives `vi,en;q=0.9`. Duplicates and blank tags are skipped; q-values decrease by
/// 0.1 and never fall below 0.1.
pub fn accept_language(tags: &[String]) -> String {
    let mut seen: Vec<String> = Vec::new();
    for t in tags {
        let t = t.trim();
        if !t.is_empty() && !seen.iter().any(|s| s.eq_ignore_ascii_case(t)) {
            seen.push(t.to_owned());
        }
    }
    seen.iter()
        .enumerate()
        .map(|(i, t)| {
            if i == 0 {
                t.clone()
            } else {
                let q = (10usize.saturating_sub(i)).max(1);
                format!("{t};q=0.{q}")
            }
        })
        .collect::<Vec<_>>()
        .join(",")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn accept_language_lists_tags_in_order_with_decreasing_quality() {
        let tags = |v: &[&str]| v.iter().map(|s| s.to_string()).collect::<Vec<_>>();
        assert_eq!(accept_language(&tags(&["vi", "en"])), "vi,en;q=0.9");
        assert_eq!(accept_language(&tags(&["en", "vi"])), "en,vi;q=0.9");
        assert_eq!(
            accept_language(&tags(&["vi-VN", "vi", "en-US", "en"])),
            "vi-VN,vi;q=0.9,en-US;q=0.8,en;q=0.7"
        );
        assert_eq!(
            accept_language(&tags(&["vi", " ", "VI", "en"])),
            "vi,en;q=0.9"
        );
        assert_eq!(accept_language(&[]), "");
        let many: Vec<String> = (0..12).map(|i| format!("x{i}")).collect();
        assert!(accept_language(&many).ends_with("x11;q=0.1"));
    }

    /// The reserved bindings are the chrome's (`ui/src/chrome/shortcuts.test.ts`), except Escape.
    #[test]
    fn reserved_shortcuts_follow_the_chrome_bindings() {
        use Key::{ArrowLeft, ArrowRight, Char, F4, F5, F6, PageDown, PageUp, Tab};
        use Shortcut as S;
        let table = [
            (KeyPress::ctrl(Char('t')), S::NewTab),
            (KeyPress::ctrl(Char('T')).with_shift(), S::ReopenClosedTab),
            (KeyPress::ctrl(Char('w')), S::CloseTab),
            (KeyPress::ctrl(F4), S::CloseTab),
            (KeyPress::ctrl(Char('n')), S::NewWindow),
            (KeyPress::ctrl(Tab), S::NextTab),
            (KeyPress::ctrl(PageDown), S::NextTab),
            (KeyPress::ctrl(Tab).with_shift(), S::PreviousTab),
            (KeyPress::ctrl(PageUp), S::PreviousTab),
            (KeyPress::ctrl(Char('1')), S::SelectTab(0)),
            (KeyPress::ctrl(Char('8')), S::SelectTab(7)),
            (KeyPress::ctrl(Char('9')), S::LastTab),
            (KeyPress::ctrl(Char('l')), S::FocusOmnibox),
            (KeyPress::alt(Char('d')), S::FocusOmnibox),
            (KeyPress::plain(F5), S::Reload),
            (KeyPress::ctrl(Char('r')), S::Reload),
            (KeyPress::ctrl(F5), S::HardReload),
            (KeyPress::plain(F5).with_shift(), S::HardReload),
            (KeyPress::ctrl(Char('R')).with_shift(), S::HardReload),
            (KeyPress::alt(ArrowLeft), S::Back),
            (KeyPress::alt(ArrowRight), S::Forward),
            (KeyPress::plain(F6), S::NextRegion),
            (KeyPress::plain(F6).with_shift(), S::PreviousRegion),
        ];
        for (press, want) in table {
            assert_eq!(Shortcut::for_key(&press), Some(want), "{press:?}");
        }
    }

    #[test]
    fn typing_and_other_combinations_reach_the_page() {
        use Key::{ArrowLeft, Char, Escape, F6, Other};
        for press in [
            KeyPress::plain(Char('t')),
            KeyPress::plain(Char('l')),
            KeyPress::plain(Char('T')).with_shift(),
            KeyPress::plain(ArrowLeft),
            KeyPress::alt(Char('t')),
            KeyPress::ctrl(Char('a')),
            KeyPress::ctrl(Char('c')),
            KeyPress::ctrl(Char('v')),
            KeyPress::plain(Other),
            // Escape stops loading only from the chrome; in a page it belongs to the page.
            KeyPress::plain(Escape),
            KeyPress::ctrl(F6),
            KeyPress::alt(F6),
            KeyPress {
                ctrl: true,
                alt: true,
                ..KeyPress::plain(Char('t'))
            },
            KeyPress {
                meta: true,
                ..KeyPress::ctrl(Char('t'))
            },
        ] {
            assert_eq!(Shortcut::for_key(&press), None, "{press:?}");
        }
    }

    #[test]
    fn events_name_their_view_and_deferral() {
        let view = ViewId(3);
        let e = EngineEvent::TitleChanged {
            view,
            title: "t".into(),
        };
        assert_eq!(e.view(), Some(view));
        assert_eq!(e.request(), None);
        let e = EngineEvent::PermissionRequested {
            view,
            request: RequestId(9),
            origin: "https://a.example".into(),
            embedding_origin: None,
            kind: PermissionKind::Camera,
        };
        assert_eq!((e.view(), e.request()), (Some(view), Some(RequestId(9))));
        let e = EngineEvent::ShortcutPressed {
            view,
            shortcut: Shortcut::NewTab,
        };
        assert_eq!((e.view(), e.request()), (Some(view), None));
        assert_eq!(
            EngineEvent::EnvironmentFailed {
                env: EnvKind::Content
            }
            .view(),
            None
        );
    }
}

//! Deterministic simulated engine for behavior tests on any OS (design D4).
//!
//! [`SimEngine`] implements [`EngineHost`] with scripted pages ([`SimPage`]): navigation outcomes
//! (load, network failure, certificate error, redirect, stalls), titles, favicons, certificate and
//! mixed-content information, before-unload handlers, and the `Accept-Language` a page would see.
//! Tests make pages act ([`SimEngine::click_link`], [`SimEngine::window_open`],
//! [`SimEngine::request_permission`], [`SimEngine::confirm`], ...), press keys
//! ([`SimEngine::press_key`]), make processes fail
//! ([`SimEngine::crash`], [`SimEngine::hang`], [`SimEngine::fail_environment`]), inject raw
//! events ([`SimEngine::emit`]), and inspect what the core asked for ([`SimEngine::calls`],
//! [`SimEngine::view`]).
//!
//! Everything happens synchronously: an engine call queues the events it causes, and
//! [`EngineHost::take_events`] returns them. There are no threads, timers or real network.
//!
//! The simulator follows the [`EngineHost`] contract (checked by the conformance suite on it) but
//! is not a browser engine: results obtained with it are simulated evidence and never verify real
//! engine behavior (design D4, D12).
#![forbid(unsafe_code)]

use std::collections::{BTreeMap, HashMap, HashSet, VecDeque};
use vb_engine::{
    CertErrorKind, CertificateInfo, CreateView, DataKinds, DialogResponse, EngineError,
    EngineEvent, EngineHost, EnvKind, Frame, HostId, Key, KeyPress, MixedContent, NavCause,
    NavDecision, NavId, NavOutcome, NetError, NewWindowResponse, PermissionDecision,
    PermissionKind, Rect, RendererFailure, RequestId, ScriptDialogKind, SecurityInfo, Shortcut,
    Url, ViewId, accept_language,
};

/// Page state key written after `window.open` (`opened` / `blocked`).
pub const STATE_POPUP: &str = "popup";
/// Page state key written when a confirm or prompt dialog returns.
pub const STATE_DIALOG_RESULT: &str = "dialog.result";
/// Page state key written when a popup posts a message to its opener.
pub const STATE_MESSAGE: &str = "message";
/// Page state key with the `Accept-Language` of the page's request.
pub const STATE_ACCEPT_LANGUAGE: &str = "acceptLanguage";
/// Page state key with the keys the page received, comma-separated ([`SimEngine::press_key`]).
pub const STATE_KEYS: &str = "keys";

/// Page state key for a permission request's result (`denied`).
pub fn state_permission(kind: PermissionKind) -> String {
    format!("permission.{kind:?}").to_ascii_lowercase()
}

/// What happens when a scripted URL is loaded.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum SimOutcome {
    /// The page loads.
    Load,
    /// The navigation fails with this network error.
    Fail(NetError),
    /// The server's certificate is rejected.
    CertificateError {
        /// The error.
        error: CertErrorKind,
        /// What the engine knows about HSTS for the host.
        hsts: Option<bool>,
    },
    /// The server redirects to another URL.
    Redirect(Url),
}

/// Where a navigation pauses until [`SimEngine::resume`].
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Stall {
    /// No pause.
    None,
    /// After the core allowed it, before the commit (a slow server).
    BeforeCommit,
    /// After the commit, before completion (a slow subresource).
    AfterCommit,
}

/// A scripted page.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SimPage {
    /// The document title (empty: no title element).
    pub title: String,
    /// What loading it does.
    pub outcome: SimOutcome,
    /// Where loading pauses.
    pub stall: Stall,
    /// The favicon.
    pub favicon: Option<Url>,
    /// Certificate details the engine reports for HTTPS (none: details unavailable).
    pub certificate: Option<CertificateInfo>,
    /// Mixed content on load.
    pub mixed_content: MixedContent,
    /// Whether the page has a before-unload handler that asks for confirmation.
    pub before_unload: bool,
    /// Whether the page records its request's `Accept-Language` ([`STATE_ACCEPT_LANGUAGE`]).
    pub echo_accept_language: bool,
}

impl SimPage {
    /// A page that loads with this title.
    pub fn titled(title: &str) -> Self {
        SimPage {
            title: title.into(),
            outcome: SimOutcome::Load,
            stall: Stall::None,
            favicon: None,
            certificate: None,
            mixed_content: MixedContent::None,
            before_unload: false,
            echo_accept_language: false,
        }
    }

    /// A page without a title element.
    pub fn untitled() -> Self {
        SimPage::titled("")
    }

    /// A URL whose navigation fails.
    pub fn failing(error: NetError) -> Self {
        SimPage {
            outcome: SimOutcome::Fail(error),
            ..SimPage::untitled()
        }
    }

    /// An HTTPS URL whose certificate is rejected.
    pub fn certificate_error(error: CertErrorKind, hsts: Option<bool>) -> Self {
        SimPage {
            outcome: SimOutcome::CertificateError { error, hsts },
            ..SimPage::titled("certificate error page")
        }
    }

    /// A URL that redirects.
    pub fn redirect(to: Url) -> Self {
        SimPage {
            outcome: SimOutcome::Redirect(to),
            ..SimPage::untitled()
        }
    }

    /// Pauses loading at `stall`.
    pub fn stalled(mut self, stall: Stall) -> Self {
        self.stall = stall;
        self
    }

    /// Adds a before-unload handler.
    pub fn with_before_unload(mut self) -> Self {
        self.before_unload = true;
        self
    }

    /// Reports these certificate details.
    pub fn with_certificate(mut self, certificate: CertificateInfo) -> Self {
        self.certificate = Some(certificate);
        self
    }

    /// Loads mixed content.
    pub fn with_mixed_content(mut self, mixed: MixedContent) -> Self {
        self.mixed_content = mixed;
        self
    }

    /// Has a favicon.
    pub fn with_favicon(mut self, favicon: Url) -> Self {
        self.favicon = Some(favicon);
        self
    }

    /// Records its `Accept-Language`.
    pub fn echoing_accept_language(mut self) -> Self {
        self.echo_accept_language = true;
        self
    }
}

/// The state of a simulated renderer.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Renderer {
    /// Running.
    Alive,
    /// Crashed (reported).
    Crashed,
    /// Hung (reported as unresponsive).
    Hung,
    /// Ended by [`EngineHost::terminate_renderer`] (not reported).
    Terminated,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Stage {
    AwaitingDecision,
    Stalled,
    Committed,
}

#[derive(Debug, Clone, PartialEq, Eq)]
struct PendingNav {
    id: NavId,
    url: Url,
    cause: NavCause,
    gesture: bool,
    stage: Stage,
    history_index: Option<usize>,
    reload: bool,
    stall: Stall,
}

/// A simulated view.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SimView {
    /// Its environment.
    pub env: EnvKind,
    /// Its host window.
    pub host: HostId,
    /// Whether it is visible (and receives input).
    pub visible: bool,
    /// Whether it is the keyboard focus of its host window.
    pub focused: bool,
    /// Released by [`EngineHost::close_view`].
    pub closed: bool,
    /// Lost with its environment ([`SimEngine::fail_environment`]).
    pub dead: bool,
    /// The view that opened it.
    pub opener: Option<ViewId>,
    /// Session history.
    pub entries: Vec<Url>,
    /// The current entry.
    pub index: Option<usize>,
    /// The renderer.
    pub renderer: Renderer,
    /// Values the page recorded (see the `STATE_*` keys).
    pub page_state: BTreeMap<String, String>,
    /// Whether the page is fullscreen.
    pub fullscreen: bool,
    /// The `Accept-Language` of the last document request.
    pub last_accept_language: Option<String>,
    nav: Option<PendingNav>,
    sub_navs: HashMap<NavId, Url>,
    before_unload: bool,
}

impl SimView {
    /// The URL of the current session-history entry.
    pub fn url(&self) -> Option<&Url> {
        self.index.and_then(|i| self.entries.get(i))
    }

    /// The URL of a navigation in progress (started, not yet completed).
    pub fn pending_url(&self) -> Option<&Url> {
        self.nav.as_ref().map(|n| &n.url)
    }

    fn origin(&self) -> String {
        self.url()
            .map_or_else(|| "null".into(), |u| u.origin().ascii_serialization())
    }

    fn alive(&self) -> bool {
        !self.closed && !self.dead
    }
}

/// An engine call, recorded in order for assertions.
#[derive(Debug, Clone, PartialEq)]
pub enum Call {
    /// `create_view`.
    CreateView {
        /// The created view (or `None` when creation failed).
        view: Option<ViewId>,
        /// The request.
        req: CreateView,
    },
    /// `close_view`.
    CloseView(ViewId),
    /// `request_close`.
    RequestClose(ViewId),
    /// `navigate`.
    Navigate(ViewId, Url),
    /// `decide_navigation`.
    Decide(ViewId, NavId, NavDecision),
    /// `go_back`.
    GoBack(ViewId),
    /// `go_forward`.
    GoForward(ViewId),
    /// `reload`.
    Reload(ViewId, bool),
    /// `stop`.
    Stop(ViewId),
    /// `set_visible`.
    SetVisible(ViewId, bool),
    /// `focus_view`.
    FocusView(ViewId),
    /// `set_bounds`.
    SetBounds(HostId, Rect),
    /// `respond_new_window`.
    RespondNewWindow(RequestId, NewWindowResponse),
    /// `respond_permission`.
    RespondPermission(RequestId, PermissionDecision),
    /// `respond_dialog`.
    RespondDialog(RequestId, DialogResponse),
    /// `respond_external_scheme`.
    RespondExternalScheme(RequestId, bool),
    /// `allow_certificate`.
    AllowCertificate(String),
    /// `terminate_renderer`.
    TerminateRenderer(ViewId),
    /// `recreate_environment`.
    RecreateEnvironment(EnvKind),
    /// `exit_fullscreen`.
    ExitFullscreen(ViewId),
    /// `set_content_languages`.
    SetContentLanguages(Vec<String>),
    /// `set_reputation_checking`.
    SetReputationChecking(bool),
    /// `clear_browsing_data`.
    ClearBrowsingData(DataKinds, Option<i64>),
}

#[derive(Debug, Clone, PartialEq, Eq)]
enum DialogPurpose {
    Script(ScriptDialogKind),
    BeforeUnloadClose,
}

#[derive(Debug, Clone, PartialEq, Eq)]
enum PendingRequest {
    NewWindow {
        opener: ViewId,
        url: Url,
        gesture: bool,
    },
    Permission {
        view: ViewId,
        kind: PermissionKind,
    },
    Dialog {
        view: ViewId,
        purpose: DialogPurpose,
    },
    External {
        view: ViewId,
        uri: String,
    },
}

impl PendingRequest {
    fn view(&self) -> ViewId {
        match self {
            PendingRequest::NewWindow { opener, .. } => *opener,
            PendingRequest::Permission { view, .. }
            | PendingRequest::Dialog { view, .. }
            | PendingRequest::External { view, .. } => *view,
        }
    }
}

/// Counts of requests waiting for the core's answer.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct PendingCounts {
    /// New-window requests.
    pub new_windows: usize,
    /// Permission requests.
    pub permissions: usize,
    /// Script dialogs and before-unload confirmations.
    pub dialogs: usize,
    /// External-application requests.
    pub external: usize,
}

/// The simulated engine.
#[derive(Debug)]
pub struct SimEngine {
    next_view: u64,
    next_nav: u64,
    next_request: u64,
    views: BTreeMap<ViewId, SimView>,
    pages: HashMap<String, SimPage>,
    events: VecDeque<EngineEvent>,
    requests: HashMap<RequestId, PendingRequest>,
    popup_views: HashMap<RequestId, ViewId>,
    calls: Vec<Call>,
    allowed_cert_hosts: HashSet<String>,
    failed_envs: HashSet<EnvKind>,
    fail_next_create: bool,
    online: bool,
    content_languages: Vec<String>,
    reputation_checking: bool,
    launched: Vec<String>,
    violations: Vec<String>,
    bounds: HashMap<HostId, Rect>,
}

impl Default for SimEngine {
    fn default() -> Self {
        Self::new()
    }
}

/// Schemes the simulated engine loads itself (as the real engines do); any other scheme is
/// reported as [`EngineEvent::ExternalSchemeRequested`]. The internal scheme loads only in the
/// chrome environment.
const LOADABLE_SCHEMES: &[&str] = &[
    "http",
    "https",
    "data",
    "about",
    "blob",
    "file",
    "vietbrowser",
];

impl SimEngine {
    /// An engine with no pages, online, with no content languages set.
    pub fn new() -> Self {
        SimEngine {
            next_view: 1,
            next_nav: 1,
            next_request: 1,
            views: BTreeMap::new(),
            pages: HashMap::new(),
            events: VecDeque::new(),
            requests: HashMap::new(),
            popup_views: HashMap::new(),
            calls: Vec::new(),
            allowed_cert_hosts: HashSet::new(),
            failed_envs: HashSet::new(),
            fail_next_create: false,
            online: true,
            content_languages: Vec::new(),
            reputation_checking: false,
            launched: Vec::new(),
            violations: Vec::new(),
            bounds: HashMap::new(),
        }
    }

    // -----------------------------------------------------------------------------------------
    // Scripting

    /// Serves `page` at `url` (exact URL, as [`Url::as_str`] prints it). Unscripted `http` and
    /// `https` URLs fail with [`NetError::NameNotResolved`]; `about:`, `data:` and `file:` URLs
    /// load untitled; internal pages load in the chrome environment with their host as title.
    pub fn serve(&mut self, url: &str, page: SimPage) -> &mut Self {
        let key = Url::parse(url).map_or_else(|_| url.to_owned(), |u| u.to_string());
        self.pages.insert(key, page);
        self
    }

    /// Makes the next [`EngineHost::create_view`] fail.
    pub fn fail_next_create_view(&mut self) {
        self.fail_next_create = true;
    }

    /// Turns network connectivity on or off; offline, every `http(s)` load fails with
    /// [`NetError::InternetDisconnected`].
    pub fn set_online(&mut self, online: bool) {
        self.online = online;
    }

    /// Queues a raw event (for example a late event for a closed view).
    pub fn emit(&mut self, event: EngineEvent) {
        self.events.push_back(event);
    }

    /// Continues a navigation paused by [`Stall`].
    pub fn resume(&mut self, view: ViewId) {
        let stage = self
            .views
            .get(&view)
            .and_then(|v| v.nav.as_ref())
            .map(|n| n.stage);
        match stage {
            Some(Stage::Stalled) => self.commit(view),
            Some(Stage::Committed) => self.complete(view, NavOutcome::Succeeded),
            _ => {}
        }
    }

    /// The user clicks a link in the page: a navigation of the view, or a new-window request
    /// for a new-window target.
    pub fn click_link(&mut self, view: ViewId, url: &str, new_window: bool) {
        let Ok(url) = Url::parse(url) else {
            return;
        };
        if !self.page_active(view) {
            return;
        }
        if new_window {
            self.new_window_request(view, url, true);
        } else {
            self.start_nav(view, url, NavCause::Link, true, None, false);
        }
    }

    /// Script sets `location.href` (any scheme).
    pub fn script_navigate(&mut self, view: ViewId, uri: &str, user_gesture: bool) {
        if !self.page_active(view) {
            return;
        }
        if let Ok(url) = Url::parse(uri) {
            self.start_nav(view, url, NavCause::Script, user_gesture, None, false);
        }
    }

    /// Script calls `window.open(url)`.
    pub fn window_open(&mut self, view: ViewId, url: &str, user_gesture: bool) {
        if let (Ok(url), true) = (Url::parse(url), self.page_active(view)) {
            self.new_window_request(view, url, user_gesture);
        }
    }

    /// An iframe of the page navigates. The engine asks for a decision; an allowed subframe
    /// navigation commits with [`Frame::Sub`].
    pub fn subframe_navigate(&mut self, view: ViewId, url: &str) {
        let Ok(url) = Url::parse(url) else {
            return;
        };
        if !self.page_active(view) {
            return;
        }
        let nav = self.nav_id();
        if let Some(v) = self.views.get_mut(&view) {
            v.sub_navs.insert(nav, url.clone());
        }
        self.events.push_back(EngineEvent::NavigationStarting {
            view,
            nav,
            url,
            frame: Frame::Sub,
            cause: NavCause::Other,
            user_gesture: false,
            is_redirect: false,
        });
    }

    /// The top-level page requests a permission.
    pub fn request_permission(&mut self, view: ViewId, kind: PermissionKind) {
        let Some(origin) = self.views.get(&view).map(SimView::origin) else {
            return;
        };
        self.permission_request(view, kind, origin, None);
    }

    /// An iframe with `frame_origin` requests a permission.
    pub fn request_permission_from_frame(
        &mut self,
        view: ViewId,
        kind: PermissionKind,
        frame_origin: &str,
    ) {
        let Some(top) = self.views.get(&view).map(SimView::origin) else {
            return;
        };
        let embedding = (top != frame_origin).then_some(top);
        self.permission_request(view, kind, frame_origin.to_owned(), embedding);
    }

    /// Script calls `alert(message)`.
    pub fn alert(&mut self, view: ViewId, message: &str) {
        self.script_dialog(view, ScriptDialogKind::Alert, message);
    }

    /// Script calls `confirm(message)`.
    pub fn confirm(&mut self, view: ViewId, message: &str) {
        self.script_dialog(view, ScriptDialogKind::Confirm, message);
    }

    /// Script calls `prompt(message, default_text)`.
    pub fn prompt(&mut self, view: ViewId, message: &str, default_text: &str) {
        self.script_dialog(
            view,
            ScriptDialogKind::Prompt {
                default_text: default_text.into(),
            },
            message,
        );
    }

    /// Script sets `document.title`.
    pub fn set_title(&mut self, view: ViewId, title: &str) {
        if self.page_active(view) {
            self.events.push_back(EngineEvent::TitleChanged {
                view,
                title: title.into(),
            });
        }
    }

    /// A same-document navigation (fragment or `history.pushState`) to `url`.
    pub fn same_document(&mut self, view: ViewId, url: &str) {
        let Ok(url) = Url::parse(url) else {
            return;
        };
        if !self.page_active(view) {
            return;
        }
        let nav = self.nav_id();
        let Some(v) = self.views.get_mut(&view) else {
            return;
        };
        push_entry(v, url.clone());
        self.events.push_back(EngineEvent::NavigationCommitted {
            view,
            nav,
            url,
            frame: Frame::Main,
            is_same_document: true,
        });
        self.history_event(view);
    }

    /// A popup posts a message to its opener; the opener records it ([`STATE_MESSAGE`]).
    pub fn post_message_to_opener(&mut self, view: ViewId, message: &str) {
        let opener = self.views.get(&view).and_then(|v| v.opener);
        if let Some(o) = opener.and_then(|o| self.views.get_mut(&o))
            && o.alive()
        {
            o.page_state.insert(STATE_MESSAGE.into(), message.into());
        }
    }

    /// The renderer of `view` crashes.
    pub fn crash(&mut self, view: ViewId) {
        if let Some(v) = self.views.get_mut(&view)
            && v.alive()
        {
            v.renderer = Renderer::Crashed;
            v.nav = None;
            self.requests.retain(|_, r| r.view() != view);
            self.events.push_back(EngineEvent::RendererFailed {
                view,
                kind: RendererFailure::Crashed,
            });
        }
    }

    /// The renderer of `view` stops responding.
    pub fn hang(&mut self, view: ViewId) {
        if let Some(v) = self.views.get_mut(&view)
            && v.alive()
        {
            v.renderer = Renderer::Hung;
            self.events.push_back(EngineEvent::RendererFailed {
                view,
                kind: RendererFailure::Unresponsive,
            });
        }
    }

    /// A hung renderer responds again.
    pub fn unhang(&mut self, view: ViewId) {
        if let Some(v) = self.views.get_mut(&view)
            && v.alive()
            && v.renderer == Renderer::Hung
        {
            v.renderer = Renderer::Alive;
            self.events
                .push_back(EngineEvent::RendererResponsive { view });
        }
    }

    /// A shared process of `env` fails: all its views are lost.
    pub fn fail_environment(&mut self, env: EnvKind) {
        self.failed_envs.insert(env);
        let lost: Vec<ViewId> = self
            .views
            .iter()
            .filter(|(_, v)| v.env == env && v.alive())
            .map(|(id, _)| *id)
            .collect();
        for id in &lost {
            if let Some(v) = self.views.get_mut(id) {
                v.dead = true;
                v.focused = false;
                v.nav = None;
            }
        }
        self.requests.retain(|_, r| !lost.contains(&r.view()));
        self.events
            .retain(|e| e.view().is_none_or(|v| !lost.contains(&v)));
        self.events
            .push_back(EngineEvent::EnvironmentFailed { env });
    }

    /// The page enters fullscreen.
    pub fn enter_fullscreen(&mut self, view: ViewId) {
        if let Some(v) = self.views.get_mut(&view)
            && v.alive()
        {
            v.fullscreen = true;
            self.events.push_back(EngineEvent::FullscreenChanged {
                view,
                fullscreen: true,
            });
        }
    }

    /// A subresource from `url` fails its certificate check (blocked by the engine).
    pub fn subresource_certificate_error(&mut self, view: ViewId, url: &str, error: CertErrorKind) {
        let Ok(url) = Url::parse(url) else {
            return;
        };
        if self.page_active(view) {
            let host = url.host_str().unwrap_or_default().to_owned();
            self.events.push_back(EngineEvent::CertificateError {
                view,
                nav: None,
                url,
                host,
                error,
                is_hsts: None,
                top_level: false,
            });
        }
    }

    /// The user presses a key while `view` has keyboard focus. A reserved shortcut
    /// ([`Shortcut::for_key`]) is taken before the page and reported as
    /// [`EngineEvent::ShortcutPressed`]; any other key reaches the page, which records it
    /// ([`STATE_KEYS`]) while its renderer runs. Nothing happens when the view does not have
    /// focus: the key goes elsewhere. This models the adapter contract; it does not show that a
    /// real adapter takes keys before the page.
    pub fn press_key(&mut self, view: ViewId, press: KeyPress) {
        let Some(v) = self.views.get_mut(&view) else {
            return;
        };
        if !v.alive() || !v.focused {
            return;
        }
        if let Some(shortcut) = Shortcut::for_key(&press) {
            self.events
                .push_back(EngineEvent::ShortcutPressed { view, shortcut });
        } else if v.renderer == Renderer::Alive {
            let name = match press.key {
                Key::Char(c) => c.to_string(),
                other => format!("{other:?}"),
            };
            let keys = v.page_state.entry(STATE_KEYS.into()).or_default();
            if !keys.is_empty() {
                keys.push(',');
            }
            keys.push_str(&name);
        }
    }

    /// The page loads mixed content after its commit.
    pub fn load_mixed_content(&mut self, view: ViewId, mixed: MixedContent) {
        let Some(url) = self.views.get(&view).and_then(|v| v.url().cloned()) else {
            return;
        };
        if self.page_active(view) {
            let page = self.page_for(&url);
            let errors = self.has_allowed_errors(&url, &page);
            self.events.push_back(EngineEvent::SecurityStateChanged {
                view,
                url,
                info: SecurityInfo {
                    certificate: page.certificate,
                    certificate_errors: errors,
                    mixed_content: mixed,
                },
            });
        }
    }

    // -----------------------------------------------------------------------------------------
    // Inspection

    /// A view, if this engine created it.
    pub fn view(&self, view: ViewId) -> Option<&SimView> {
        self.views.get(&view)
    }

    /// Ids of every view created, in order.
    pub fn view_ids(&self) -> Vec<ViewId> {
        self.views.keys().copied().collect()
    }

    /// Views that are alive and visible.
    pub fn visible_views(&self) -> Vec<ViewId> {
        self.views
            .iter()
            .filter(|(_, v)| v.alive() && v.visible)
            .map(|(id, _)| *id)
            .collect()
    }

    /// Views that are alive (created, not closed, environment not failed).
    pub fn live_views(&self) -> Vec<ViewId> {
        self.views
            .iter()
            .filter(|(_, v)| v.alive())
            .map(|(id, _)| *id)
            .collect()
    }

    /// A page state value of `view`.
    pub fn page_state(&self, view: ViewId, key: &str) -> Option<String> {
        self.views.get(&view)?.page_state.get(key).cloned()
    }

    /// Every engine call so far.
    pub fn calls(&self) -> &[Call] {
        &self.calls
    }

    /// Returns and forgets the calls so far.
    pub fn take_calls(&mut self) -> Vec<Call> {
        std::mem::take(&mut self.calls)
    }

    /// URIs handed to external applications.
    pub fn launched(&self) -> &[String] {
        &self.launched
    }

    /// Hosts whose certificate errors were allowed this session.
    pub fn allowed_certificate_hosts(&self) -> Vec<String> {
        let mut v: Vec<String> = self.allowed_cert_hosts.iter().cloned().collect();
        v.sort();
        v
    }

    /// The content languages last set.
    pub fn content_languages(&self) -> &[String] {
        &self.content_languages
    }

    /// The `Accept-Language` header requests are sent with now.
    pub fn accept_language(&self) -> String {
        accept_language(&self.content_languages)
    }

    /// Whether the reputation service was turned on.
    pub fn reputation_checking(&self) -> bool {
        self.reputation_checking
    }

    /// Requests still waiting for an answer.
    pub fn pending_requests(&self) -> PendingCounts {
        let mut c = PendingCounts::default();
        for r in self.requests.values() {
            match r {
                PendingRequest::NewWindow { .. } => c.new_windows += 1,
                PendingRequest::Permission { .. } => c.permissions += 1,
                PendingRequest::Dialog { .. } => c.dialogs += 1,
                PendingRequest::External { .. } => c.external += 1,
            }
        }
        c
    }

    /// Contract violations by the caller (answers that do not fit a pending request, popups not
    /// created for their request).
    pub fn violations(&self) -> &[String] {
        &self.violations
    }

    /// The content area last set for `host`.
    pub fn bounds(&self, host: HostId) -> Option<Rect> {
        self.bounds.get(&host).copied()
    }

    /// The view that has keyboard focus in `host`, if any.
    pub fn focused_view(&self, host: HostId) -> Option<ViewId> {
        self.views
            .iter()
            .find(|(_, v)| v.host == host && v.focused)
            .map(|(id, _)| *id)
    }

    /// Whether events are queued.
    pub fn has_events(&self) -> bool {
        !self.events.is_empty()
    }

    // -----------------------------------------------------------------------------------------
    // Internals

    fn nav_id(&mut self) -> NavId {
        let id = NavId(self.next_nav);
        self.next_nav += 1;
        id
    }

    fn request_id(&mut self) -> RequestId {
        let id = RequestId(self.next_request);
        self.next_request += 1;
        id
    }

    /// Whether the page of `view` can act (view alive, renderer running, a document loaded).
    fn page_active(&self, view: ViewId) -> bool {
        self.views
            .get(&view)
            .is_some_and(|v| v.alive() && v.renderer == Renderer::Alive)
    }

    fn page_for(&self, url: &Url) -> SimPage {
        if let Some(p) = self.pages.get(url.as_str()) {
            return p.clone();
        }
        match url.scheme() {
            "http" | "https" => SimPage::failing(NetError::NameNotResolved),
            "vietbrowser" => SimPage::titled(url.host_str().unwrap_or_default()),
            _ => SimPage::untitled(),
        }
    }

    fn has_allowed_errors(&self, url: &Url, page: &SimPage) -> bool {
        matches!(page.outcome, SimOutcome::CertificateError { .. })
            && url
                .host_str()
                .is_some_and(|h| self.allowed_cert_hosts.contains(h))
    }

    fn history_event(&mut self, view: ViewId) {
        if let Some(v) = self.views.get(&view) {
            let i = v.index;
            let can_back = i.is_some_and(|i| i > 0);
            let can_forward = i.is_some_and(|i| i + 1 < v.entries.len());
            self.events.push_back(EngineEvent::HistoryAvailability {
                view,
                can_back,
                can_forward,
            });
        }
    }

    fn new_window_request(&mut self, opener: ViewId, url: Url, gesture: bool) {
        let request = self.request_id();
        self.requests.insert(
            request,
            PendingRequest::NewWindow {
                opener,
                url: url.clone(),
                gesture,
            },
        );
        self.events.push_back(EngineEvent::NewWindowRequested {
            view: opener,
            request,
            url,
            user_gesture: gesture,
        });
    }

    fn permission_request(
        &mut self,
        view: ViewId,
        kind: PermissionKind,
        origin: String,
        embedding_origin: Option<String>,
    ) {
        if !self.page_active(view) {
            return;
        }
        let request = self.request_id();
        self.requests
            .insert(request, PendingRequest::Permission { view, kind });
        self.events.push_back(EngineEvent::PermissionRequested {
            view,
            request,
            origin,
            embedding_origin,
            kind,
        });
    }

    fn script_dialog(&mut self, view: ViewId, kind: ScriptDialogKind, message: &str) {
        if !self.page_active(view) {
            return;
        }
        let origin = self
            .views
            .get(&view)
            .map(SimView::origin)
            .unwrap_or_default();
        if let Some(v) = self.views.get_mut(&view) {
            v.page_state.remove(STATE_DIALOG_RESULT);
        }
        let request = self.request_id();
        self.requests.insert(
            request,
            PendingRequest::Dialog {
                view,
                purpose: DialogPurpose::Script(kind.clone()),
            },
        );
        self.events.push_back(EngineEvent::ScriptDialog {
            view,
            request,
            kind,
            origin,
            message: message.into(),
        });
    }

    fn start_nav(
        &mut self,
        view: ViewId,
        url: Url,
        cause: NavCause,
        gesture: bool,
        history_index: Option<usize>,
        reload: bool,
    ) {
        let Some(v) = self.views.get(&view) else {
            return;
        };
        if !v.alive() {
            return;
        }
        if !LOADABLE_SCHEMES.contains(&url.scheme()) {
            let origin = v.origin();
            let request = self.request_id();
            self.requests.insert(
                request,
                PendingRequest::External {
                    view,
                    uri: url.to_string(),
                },
            );
            self.events.push_back(EngineEvent::ExternalSchemeRequested {
                view,
                request,
                uri: url.to_string(),
                origin,
                user_gesture: gesture || cause == NavCause::Browser,
            });
            return;
        }
        if let Some(old) = self.views.get_mut(&view).and_then(|v| v.nav.take()) {
            self.events.push_back(EngineEvent::NavigationCompleted {
                view,
                nav: old.id,
                outcome: NavOutcome::Cancelled,
            });
        }
        let id = self.nav_id();
        if let Some(v) = self.views.get_mut(&view) {
            if matches!(v.renderer, Renderer::Crashed | Renderer::Terminated) {
                // A new navigation starts a new renderer.
                v.renderer = Renderer::Alive;
            }
            v.nav = Some(PendingNav {
                id,
                url: url.clone(),
                cause,
                gesture,
                stage: Stage::AwaitingDecision,
                history_index,
                reload,
                stall: Stall::None,
            });
        }
        self.events.push_back(EngineEvent::NavigationStarting {
            view,
            nav: id,
            url,
            frame: Frame::Main,
            cause,
            user_gesture: gesture,
            is_redirect: false,
        });
    }

    fn proceed(&mut self, view: ViewId) {
        let Some(v) = self.views.get(&view) else {
            return;
        };
        let env = v.env;
        let Some(nav) = v.nav.clone() else {
            return;
        };
        let url = nav.url.clone();
        let web = matches!(url.scheme(), "http" | "https");
        if web && !self.online {
            return self.complete(view, NavOutcome::Failed(NetError::InternetDisconnected));
        }
        if url.scheme() == "vietbrowser" && env != EnvKind::Chrome {
            // The internal scheme is not registered in the content environment.
            return self.complete(view, NavOutcome::Failed(NetError::Other));
        }
        let page = self.page_for(&url);
        match page.outcome.clone() {
            SimOutcome::Fail(e) => self.complete(view, NavOutcome::Failed(e)),
            SimOutcome::CertificateError { error, hsts }
                if !self.has_allowed_errors(&url, &page) =>
            {
                let host = url.host_str().unwrap_or_default().to_owned();
                self.events.push_back(EngineEvent::CertificateError {
                    view,
                    nav: Some(nav.id),
                    url,
                    host,
                    error,
                    is_hsts: hsts,
                    top_level: true,
                });
                self.complete(view, NavOutcome::Failed(NetError::Certificate));
            }
            SimOutcome::Redirect(to) => {
                if let Some(n) = self.views.get_mut(&view).and_then(|v| v.nav.as_mut()) {
                    n.url = to.clone();
                    n.stage = Stage::AwaitingDecision;
                }
                self.events.push_back(EngineEvent::NavigationStarting {
                    view,
                    nav: nav.id,
                    url: to,
                    frame: Frame::Main,
                    cause: nav.cause,
                    user_gesture: nav.gesture,
                    is_redirect: true,
                });
            }
            _ => {
                let accept = accept_language(&self.content_languages);
                if let Some(v) = self.views.get_mut(&view) {
                    if web {
                        v.last_accept_language = Some(accept);
                    }
                    if let Some(n) = v.nav.as_mut() {
                        n.stall = page.stall;
                        n.stage = Stage::Stalled;
                    }
                }
                if page.stall != Stall::BeforeCommit {
                    self.commit(view);
                }
            }
        }
    }

    fn commit(&mut self, view: ViewId) {
        let Some(nav) = self.views.get(&view).and_then(|v| v.nav.clone()) else {
            return;
        };
        let url = nav.url.clone();
        let page = self.page_for(&url);
        let errors = self.has_allowed_errors(&url, &page);
        let accept = self
            .views
            .get(&view)
            .and_then(|v| v.last_accept_language.clone());
        let Some(v) = self.views.get_mut(&view) else {
            return;
        };
        match nav.history_index {
            Some(i) => {
                v.index = Some(i);
                if let Some(e) = v.entries.get_mut(i) {
                    *e = url.clone();
                }
            }
            None if nav.reload && v.index.is_some() => {
                if let Some(e) = v.index.and_then(|i| v.entries.get_mut(i)) {
                    *e = url.clone();
                }
            }
            None => push_entry(v, url.clone()),
        }
        v.page_state.clear();
        v.before_unload = page.before_unload;
        v.fullscreen = false;
        if page.echo_accept_language
            && let Some(a) = accept
        {
            v.page_state.insert(STATE_ACCEPT_LANGUAGE.into(), a);
        }
        if let Some(n) = v.nav.as_mut() {
            n.stage = Stage::Committed;
        }
        self.events.push_back(EngineEvent::NavigationCommitted {
            view,
            nav: nav.id,
            url: url.clone(),
            frame: Frame::Main,
            is_same_document: false,
        });
        self.history_event(view);
        if url.scheme() == "https" {
            self.events.push_back(EngineEvent::SecurityStateChanged {
                view,
                url: url.clone(),
                info: SecurityInfo {
                    certificate: page.certificate.clone(),
                    certificate_errors: errors,
                    mixed_content: page.mixed_content,
                },
            });
        }
        self.events.push_back(EngineEvent::TitleChanged {
            view,
            title: page.title.clone(),
        });
        if let Some(f) = page.favicon.clone() {
            self.events
                .push_back(EngineEvent::FaviconChanged { view, url: Some(f) });
        }
        self.events.push_back(EngineEvent::LoadProgress {
            view,
            progress: 0.5,
        });
        if nav.stall != Stall::AfterCommit {
            self.complete(view, NavOutcome::Succeeded);
        }
    }

    fn complete(&mut self, view: ViewId, outcome: NavOutcome) {
        let Some(nav) = self.views.get_mut(&view).and_then(|v| v.nav.take()) else {
            return;
        };
        if outcome == NavOutcome::Succeeded {
            self.events.push_back(EngineEvent::LoadProgress {
                view,
                progress: 1.0,
            });
        }
        self.events.push_back(EngineEvent::NavigationCompleted {
            view,
            nav: nav.id,
            outcome,
        });
    }

    fn live(&self, view: ViewId) -> bool {
        self.views.get(&view).is_some_and(SimView::alive)
    }
}

fn push_entry(v: &mut SimView, url: Url) {
    let keep = v.index.map_or(0, |i| i + 1);
    v.entries.truncate(keep);
    v.entries.push(url);
    v.index = Some(v.entries.len() - 1);
}

impl EngineHost for SimEngine {
    fn create_view(&mut self, req: CreateView) -> Result<ViewId, EngineError> {
        let result = if self.fail_next_create {
            self.fail_next_create = false;
            Err(EngineError::CreateFailed("simulated failure".into()))
        } else if self.failed_envs.contains(&req.env) {
            Err(EngineError::EnvironmentFailed(req.env))
        } else if let Some(r) = req.popup_for
            && !matches!(
                self.requests.get(&r),
                Some(PendingRequest::NewWindow { .. })
            )
        {
            self.violations
                .push(format!("create_view for unknown popup request {r}"));
            Err(EngineError::Unsupported("unknown popup request"))
        } else {
            let id = ViewId(self.next_view);
            self.next_view += 1;
            self.views.insert(
                id,
                SimView {
                    env: req.env,
                    host: req.host,
                    visible: false,
                    focused: false,
                    closed: false,
                    dead: false,
                    opener: None,
                    entries: Vec::new(),
                    index: None,
                    renderer: Renderer::Alive,
                    page_state: BTreeMap::new(),
                    fullscreen: false,
                    last_accept_language: None,
                    nav: None,
                    sub_navs: HashMap::new(),
                    before_unload: false,
                },
            );
            if let Some(r) = req.popup_for {
                self.popup_views.insert(r, id);
            }
            Ok(id)
        };
        self.calls.push(Call::CreateView {
            view: result.as_ref().ok().copied(),
            req,
        });
        result
    }

    fn close_view(&mut self, view: ViewId) {
        self.calls.push(Call::CloseView(view));
        if let Some(v) = self.views.get_mut(&view) {
            v.closed = true;
            v.visible = false;
            v.focused = false;
            v.nav = None;
        }
        self.requests.retain(|_, r| r.view() != view);
        self.events.retain(|e| e.view() != Some(view));
    }

    fn request_close(&mut self, view: ViewId) {
        self.calls.push(Call::RequestClose(view));
        let Some(v) = self.views.get(&view) else {
            return;
        };
        if !v.alive() {
            return;
        }
        if v.before_unload && v.renderer == Renderer::Alive {
            let request = self.request_id();
            self.requests.insert(
                request,
                PendingRequest::Dialog {
                    view,
                    purpose: DialogPurpose::BeforeUnloadClose,
                },
            );
            self.events
                .push_back(EngineEvent::BeforeUnloadDialog { view, request });
        } else {
            self.events.push_back(EngineEvent::CloseApproved { view });
        }
    }

    fn navigate(&mut self, view: ViewId, url: &Url) -> Result<(), EngineError> {
        self.calls.push(Call::Navigate(view, url.clone()));
        match self.views.get(&view) {
            None => return Err(EngineError::UnknownView(view)),
            Some(v) if v.closed => return Err(EngineError::UnknownView(view)),
            Some(v) if v.dead => return Err(EngineError::EnvironmentFailed(v.env)),
            Some(_) => {}
        }
        self.start_nav(view, url.clone(), NavCause::Browser, false, None, false);
        Ok(())
    }

    fn decide_navigation(&mut self, view: ViewId, nav: NavId, decision: NavDecision) {
        self.calls.push(Call::Decide(view, nav, decision));
        let Some(v) = self.views.get_mut(&view) else {
            return;
        };
        if let Some(url) = v.sub_navs.remove(&nav) {
            if decision == NavDecision::Allow {
                self.events.push_back(EngineEvent::NavigationCommitted {
                    view,
                    nav,
                    url,
                    frame: Frame::Sub,
                    is_same_document: false,
                });
            }
            return;
        }
        let waiting = v
            .nav
            .as_ref()
            .is_some_and(|n| n.id == nav && n.stage == Stage::AwaitingDecision);
        if !waiting {
            return;
        }
        match decision {
            NavDecision::Allow => self.proceed(view),
            NavDecision::Cancel => self.complete(view, NavOutcome::Cancelled),
        }
    }

    fn go_back(&mut self, view: ViewId) {
        self.calls.push(Call::GoBack(view));
        let target = self.views.get(&view).and_then(|v| {
            v.index
                .filter(|i| *i > 0)
                .map(|i| (i - 1, v.entries[i - 1].clone()))
        });
        if let Some((i, url)) = target {
            self.start_nav(view, url, NavCause::Browser, false, Some(i), false);
        }
    }

    fn go_forward(&mut self, view: ViewId) {
        self.calls.push(Call::GoForward(view));
        let target = self.views.get(&view).and_then(|v| {
            v.index
                .filter(|i| i + 1 < v.entries.len())
                .map(|i| (i + 1, v.entries[i + 1].clone()))
        });
        if let Some((i, url)) = target {
            self.start_nav(view, url, NavCause::Browser, false, Some(i), false);
        }
    }

    fn reload(&mut self, view: ViewId, bypass_cache: bool) {
        self.calls.push(Call::Reload(view, bypass_cache));
        let current = self.views.get(&view).and_then(|v| v.url().cloned());
        if let Some(url) = current {
            self.start_nav(view, url, NavCause::Browser, false, None, true);
        }
    }

    fn stop(&mut self, view: ViewId) {
        self.calls.push(Call::Stop(view));
        if self.live(view) {
            self.complete(view, NavOutcome::Cancelled);
        }
    }

    fn set_visible(&mut self, view: ViewId, visible: bool) {
        self.calls.push(Call::SetVisible(view, visible));
        if let Some(v) = self.views.get_mut(&view)
            && v.alive()
        {
            v.visible = visible;
            v.focused &= visible;
        }
    }

    fn focus_view(&mut self, view: ViewId) {
        self.calls.push(Call::FocusView(view));
        let Some(host) = self
            .views
            .get(&view)
            .filter(|v| v.alive() && v.visible)
            .map(|v| v.host)
        else {
            return;
        };
        for (id, v) in &mut self.views {
            if v.host == host {
                v.focused = *id == view;
            }
        }
    }

    fn set_bounds(&mut self, host: HostId, rect: Rect) {
        self.calls.push(Call::SetBounds(host, rect));
        self.bounds.insert(host, rect);
    }

    fn respond_new_window(&mut self, request: RequestId, response: NewWindowResponse) {
        self.calls.push(Call::RespondNewWindow(request, response));
        let Some(PendingRequest::NewWindow {
            opener,
            url,
            gesture,
        }) = self.requests.remove(&request)
        else {
            self.violations
                .push(format!("answer to unknown new-window request {request}"));
            return;
        };
        let popup = self.popup_views.remove(&request);
        match response {
            NewWindowResponse::Deny => {
                if let Some(o) = self.views.get_mut(&opener) {
                    o.page_state.insert(STATE_POPUP.into(), "blocked".into());
                }
                if let Some(p) = popup.and_then(|p| self.views.get_mut(&p)) {
                    p.closed = true;
                }
            }
            NewWindowResponse::Allow(view) => {
                if popup != Some(view) {
                    self.violations.push(format!(
                        "new-window request {request} answered with view {view}, not created for it"
                    ));
                    if let Some(o) = self.views.get_mut(&opener) {
                        o.page_state.insert(STATE_POPUP.into(), "blocked".into());
                    }
                    return;
                }
                if let Some(o) = self.views.get_mut(&opener) {
                    o.page_state.insert(STATE_POPUP.into(), "opened".into());
                }
                if let Some(p) = self.views.get_mut(&view) {
                    p.opener = Some(opener);
                }
                let cause = if gesture {
                    NavCause::Link
                } else {
                    NavCause::Script
                };
                self.start_nav(view, url, cause, gesture, None, false);
            }
        }
    }

    fn respond_permission(&mut self, request: RequestId, decision: PermissionDecision) {
        self.calls.push(Call::RespondPermission(request, decision));
        match self.requests.remove(&request) {
            Some(PendingRequest::Permission { view, kind }) => {
                if let Some(v) = self.views.get_mut(&view) {
                    let PermissionDecision::Deny = decision;
                    v.page_state.insert(state_permission(kind), "denied".into());
                }
            }
            Some(other) => {
                self.requests.insert(request, other);
                self.violations.push(format!(
                    "permission answer to non-permission request {request}"
                ));
            }
            None => {}
        }
    }

    fn respond_dialog(&mut self, request: RequestId, response: DialogResponse) {
        self.calls
            .push(Call::RespondDialog(request, response.clone()));
        match self.requests.remove(&request) {
            Some(PendingRequest::Dialog { view, purpose }) => match purpose {
                DialogPurpose::Script(kind) => {
                    let result = match kind {
                        ScriptDialogKind::Alert => "undefined".to_owned(),
                        ScriptDialogKind::Confirm => response.accept.to_string(),
                        ScriptDialogKind::Prompt { .. } => match (response.accept, response.text) {
                            (true, Some(t)) => t,
                            (true, None) => String::new(),
                            (false, _) => "null".to_owned(),
                        },
                    };
                    if let Some(v) = self.views.get_mut(&view) {
                        v.page_state.insert(STATE_DIALOG_RESULT.into(), result);
                    }
                }
                DialogPurpose::BeforeUnloadClose => {
                    if response.accept && self.live(view) {
                        self.events.push_back(EngineEvent::CloseApproved { view });
                    }
                }
            },
            Some(other) => {
                self.requests.insert(request, other);
                self.violations
                    .push(format!("dialog answer to non-dialog request {request}"));
            }
            None => {}
        }
    }

    fn respond_external_scheme(&mut self, request: RequestId, launch: bool) {
        self.calls
            .push(Call::RespondExternalScheme(request, launch));
        match self.requests.remove(&request) {
            Some(PendingRequest::External { uri, .. }) => {
                if launch {
                    self.launched.push(uri);
                }
            }
            Some(other) => {
                self.requests.insert(request, other);
                self.violations
                    .push(format!("external answer to other request {request}"));
            }
            None => {}
        }
    }

    fn allow_certificate(&mut self, host: &str) {
        self.calls.push(Call::AllowCertificate(host.into()));
        self.allowed_cert_hosts.insert(host.to_ascii_lowercase());
    }

    fn terminate_renderer(&mut self, view: ViewId) {
        self.calls.push(Call::TerminateRenderer(view));
        if let Some(v) = self.views.get_mut(&view)
            && v.alive()
        {
            v.renderer = Renderer::Terminated;
            v.nav = None;
        }
        self.requests.retain(|_, r| r.view() != view);
    }

    fn recreate_environment(&mut self, env: EnvKind) -> Result<(), EngineError> {
        self.calls.push(Call::RecreateEnvironment(env));
        self.failed_envs.remove(&env);
        Ok(())
    }

    fn exit_fullscreen(&mut self, view: ViewId) {
        self.calls.push(Call::ExitFullscreen(view));
        if let Some(v) = self.views.get_mut(&view)
            && v.alive()
            && v.fullscreen
        {
            v.fullscreen = false;
            self.events.push_back(EngineEvent::FullscreenChanged {
                view,
                fullscreen: false,
            });
        }
    }

    fn set_content_languages(&mut self, tags: &[String]) {
        self.calls.push(Call::SetContentLanguages(tags.to_vec()));
        self.content_languages = tags.to_vec();
    }

    fn set_reputation_checking(&mut self, enabled: bool) {
        self.calls.push(Call::SetReputationChecking(enabled));
        self.reputation_checking = enabled;
    }

    fn clear_browsing_data(&mut self, kinds: DataKinds, since_unix_ms: Option<i64>) -> RequestId {
        self.calls
            .push(Call::ClearBrowsingData(kinds, since_unix_ms));
        let request = self.request_id();
        self.events
            .push_back(EngineEvent::BrowsingDataCleared { request });
        request
    }

    fn take_events(&mut self) -> Vec<EngineEvent> {
        self.events.drain(..).collect()
    }
}

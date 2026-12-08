//! The WebKitGTK adapter (feature `real-engine`; design D2-D4).
//!
//! # Structure
//!
//! [`WebKitEngine`] owns the content `WebKitWebContext` (its own website data manager in the
//! D8 directories, sandbox on, automation off, TLS errors fail) and borrows the chrome context
//! from the shell. All state lives in one `Inner` behind `Rc<RefCell<..>>`; signal handlers hold
//! a weak reference and the view id. GTK and WebKit calls that can emit signals are never made
//! while `Inner` is borrowed: state changes queue them as operations that run after the borrow
//! ends (`update`).
//!
//! # Navigation frames
//!
//! `WebKitNavigationAction` does not say whether a navigation targets the main frame or an
//! iframe (checked on 2.50: no accessor, no `Sec-Fetch-Dest` header at that stage). The adapter
//! therefore reports:
//!
//! - browser-initiated navigations ([`EngineHost::navigate`], reload, history moves), the first
//!   navigation of a view without a document (new views and popups) and every navigation of a
//!   chrome view as main-frame [`EngineEvent::NavigationStarting`] from `decide-policy`, holding
//!   the policy decision until the core answers (nothing is requested before the decision);
//! - page-initiated navigations of a view that shows a document after checking the URL policy
//!   that holds in every frame (internal and application schemes, `file:` and script URLs are
//!   blocked, other applications' schemes reported as [`EngineEvent::ExternalSchemeRequested`]):
//!   a main-frame load is reported when it starts (`load-changed` `STARTED`, and `REDIRECTED`
//!   for each redirect) and its response is held until the core answers, so nothing commits
//!   before the decision; an iframe document is reported with [`Frame::Sub`] when its response
//!   arrives (`is_main_frame_main_resource`) and is held the same way. For these navigations the
//!   request itself is sent before the core decides (a recorded WebKitGTK limitation).

mod ffi;
mod procs;
mod signals;
mod tls;

use crate::channel::{VIEW_CHANNEL_HANDLER, VIEW_CHANNEL_RECEIVE, ViewMessage};
use crate::config::{EngineConfig, SettingValue};
use crate::layout::DataLayout;
use crate::policy::{self, NavType};
use crate::preflight::{RuntimeVersion, StartupError};
use glib::prelude::*;
use gtk::prelude::*;
use javascriptcore::ValueExt;
use std::cell::RefCell;
use std::collections::{HashMap, HashSet, VecDeque};
use std::path::PathBuf;
use std::rc::{Rc, Weak};
use std::sync::Arc;
use std::time::{Duration, Instant};
use vb_engine::{
    CreateView, DataKinds, DialogResponse, EngineError, EngineEvent, EngineHost, EnvKind, Frame,
    HostId, NavCause, NavDecision, NavId, NavOutcome, NewWindowResponse, PermissionDecision, Rect,
    RequestId, SecurityInfo, Url, ViewId,
};
use vb_security::events::{SecurityEvent, SecuritySink};
use vb_security::forbidden::WEBKITGTK_MUST_BE_FALSE;
use vb_security::url_policy::{Decision, Frame as PolicyFrame, Initiator, decide_url, redact};
use webkit2gtk::{
    BackForwardListExt, BackForwardListItemExt, CookieManagerExt, PolicyDecision,
    PolicyDecisionExt, SettingsExt, TLSErrorsPolicy, UserContentManager, UserContentManagerExt,
    WebContext, WebContextExt, WebView, WebViewExt, WebsiteDataManager, WebsiteDataManagerExt,
    WebsiteDataManagerExtManual, WebsiteDataTypes,
};

/// The chrome environment (zones Z1/Z2), owned by the shell: Tauri's `WebKitWebContext`, with
/// the internal scheme registered on it. Internal pages and overlay views are created in it,
/// each with its own user content manager carrying the per-view channel ([`crate::channel`]).
#[derive(Debug, Clone)]
pub struct ChromeEnvironment {
    /// The chrome context (data in [`DataLayout::chrome_data`]).
    pub context: WebContext,
}

impl ChromeEnvironment {
    /// The environment of the shell's chrome web view.
    pub fn of_view(chrome: &WebView) -> Option<Self> {
        chrome
            .context()
            .map(|context| ChromeEnvironment { context })
    }
}

/// How to build a [`WebKitEngine`].
pub struct EngineOptions {
    /// The data directories.
    pub layout: DataLayout,
    /// Content languages, most preferred first (BCP 47).
    pub content_languages: Vec<String>,
    /// Where downloads go (the XDG download directory by default). Downloads are never opened.
    pub downloads_dir: PathBuf,
    /// The chrome environment, when known before the first window. Otherwise the context of the
    /// first chrome web view given to [`WebKitEngine::attach_window`] becomes it; chrome views
    /// requested before then are created at that point.
    pub chrome: Option<ChromeEnvironment>,
    /// Security diagnostics.
    pub security_sink: Arc<dyn SecuritySink>,
    /// Called on the GTK main thread whenever an event or a channel message is queued: the shell
    /// schedules the core's pump (also settable later with [`WebKitEngine::set_waker`]).
    pub wakeup: Option<Rc<dyn Fn()>>,
    /// Reads the installed WebKitGTK version (replaceable so tests can stub an old runtime).
    pub runtime_version: fn() -> RuntimeVersion,
}

impl std::fmt::Debug for EngineOptions {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("EngineOptions")
            .field("layout", &self.layout)
            .field("content_languages", &self.content_languages)
            .field("downloads_dir", &self.downloads_dir)
            .field("chrome", &self.chrome)
            .finish_non_exhaustive()
    }
}

impl EngineOptions {
    /// Options with the defaults: languages `vi`, `en`; the XDG download directory; no chrome
    /// environment; no wake-up callback; the real runtime version.
    pub fn new(layout: DataLayout, security_sink: Arc<dyn SecuritySink>) -> Self {
        EngineOptions {
            layout,
            content_languages: vec!["vi".into(), "en".into()],
            downloads_dir: default_downloads_dir(),
            chrome: None,
            security_sink,
            wakeup: None,
            runtime_version: installed_version,
        }
    }
}

/// The installed WebKitGTK version.
pub fn installed_version() -> RuntimeVersion {
    ffi::installed_version()
}

/// The user's download directory (`XDG_DOWNLOAD_DIR`, else `~/Downloads`).
pub fn default_downloads_dir() -> PathBuf {
    glib::user_special_dir(glib::UserDirectory::Downloads)
        .unwrap_or_else(|| glib::home_dir().join("Downloads"))
}

/// The WebKitGTK engine host. Lives on the GTK main thread.
pub struct WebKitEngine {
    inner: Rc<RefCell<Inner>>,
}

impl std::fmt::Debug for WebKitEngine {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("WebKitEngine").finish_non_exhaustive()
    }
}

type Op = Box<dyn FnOnce()>;

/// The content environment.
struct ContentEnv {
    context: WebContext,
    data: WebsiteDataManager,
    failed: bool,
    network_pid: Option<i32>,
    dead_pids: Vec<i32>,
}

/// Where a host window's views go.
struct HostState {
    overlay: gtk::Overlay,
    stack: gtk::Stack,
    layout: Rc<RefCell<HostLayout>>,
}

#[derive(Default)]
struct HostLayout {
    rect: Option<Rect>,
    fullscreen: bool,
}

/// What a navigation action looked like.
#[derive(Clone, Debug)]
struct ActionInfo {
    uri: String,
    nav_type: NavType,
    gesture: bool,
    redirect: bool,
    new_window: bool,
}

/// A page-initiated navigation that was let through with an unknown frame.
struct ActionRecord {
    info: ActionInfo,
    at: Instant,
}

enum BrowserNav {
    Load(Url),
    Reload,
    /// A history move, with the URL of the entry it goes to.
    History(Option<Url>),
}

impl BrowserNav {
    /// The URL WebKit shows as the view's `uri` once the navigation is requested.
    fn target(&self) -> Option<&Url> {
        match self {
            BrowserNav::Load(u) | BrowserNav::History(Some(u)) => Some(u),
            BrowserNav::Reload | BrowserNav::History(None) => None,
        }
    }
}

enum Phase {
    /// The navigation action is held until the core answers.
    Deciding(PolicyDecision),
    /// The main-frame load runs; its response is held until the core answers.
    Reported,
    /// The core allowed it.
    Allowed,
}

struct MainNav {
    nav: NavId,
    url: Url,
    cause: NavCause,
    gesture: bool,
    phase: Phase,
    started: bool,
    committed: bool,
    /// A certificate error is being reported (its HSTS state is looked up).
    tls_failed: bool,
    held_response: Option<HeldResponse>,
}

struct HeldResponse {
    decision: PolicyDecision,
    download: bool,
}

struct PopupState {
    request: RequestId,
    allowed: bool,
    held: Option<(PolicyDecision, ActionInfo)>,
}

struct ViewState {
    web: WebView,
    env: EnvKind,
    host: Option<HostId>,
    visible: bool,
    popup: Option<PopupState>,
    browser_nav: Option<BrowserNav>,
    main: Option<MainNav>,
    actions: VecDeque<ActionRecord>,
    committed: Option<Url>,
    title: Option<String>,
    history: Option<(bool, bool)>,
    favicon: Option<Option<Url>>,
    close_requested: bool,
    terminated_by_us: bool,
    /// The web process ended (crash or termination) and no document committed since: WebKit
    /// then clears the title, which is not a change of the document's title.
    renderer_gone: bool,
    /// One of our `load_uri`/history/reload calls on the view is running: WebKit sets the view's
    /// `uri` to the requested URL at once, which is not a commit.
    in_api_call: bool,
    /// The load progress last reported for the current main-frame navigation.
    progress: Option<f64>,
    unresponsive: bool,
    security: Option<(Url, SecurityInfo)>,
    /// Events held while a certificate error's HSTS state is looked up.
    held_events: Option<Vec<EngineEvent>>,
    /// A load we cancelled will report a failure that must not be mapped again.
    suppress_failure: bool,
    swallowed_keys: HashSet<u16>,
}

impl ViewState {
    fn new(web: WebView, env: EnvKind) -> Self {
        ViewState {
            web,
            env,
            host: None,
            visible: false,
            popup: None,
            browser_nav: None,
            main: None,
            actions: VecDeque::new(),
            committed: None,
            title: None,
            history: None,
            favicon: None,
            close_requested: false,
            terminated_by_us: false,
            renderer_gone: false,
            in_api_call: false,
            progress: None,
            unresponsive: false,
            security: None,
            held_events: None,
            suppress_failure: false,
            swallowed_keys: HashSet::new(),
        }
    }
}

enum NewWindow {
    /// Denied by the adapter (no gesture); the answer is a formality.
    Refused,
    /// A related view created in `create`, waiting for the answer.
    Pending(ViewId),
}

pub(crate) struct Inner {
    me: Weak<RefCell<Inner>>,
    next_id: u64,
    views: HashMap<ViewId, ViewState>,
    hosts: HashMap<HostId, HostState>,
    content: ContentEnv,
    chrome: Option<ChromeEnvironment>,
    content_settings: webkit2gtk::Settings,
    chrome_settings: webkit2gtk::Settings,
    layout: DataLayout,
    languages: Vec<String>,
    downloads_dir: PathBuf,
    sink: Arc<dyn SecuritySink>,
    wakeup: Option<Rc<dyn Fn()>>,
    events: Vec<EngineEvent>,
    new_windows: HashMap<RequestId, NewWindow>,
    permissions: HashMap<RequestId, (ViewId, webkit2gtk::PermissionRequest)>,
    dialogs: HashMap<RequestId, (ViewId, webkit2gtk::ScriptDialog)>,
    externals: HashMap<RequestId, (ViewId, String)>,
    subframes: HashMap<NavId, (ViewId, HeldResponse)>,
    certificates: HashMap<String, gio::TlsCertificate>,
    allowed_hosts: HashSet<String>,
    ops: Vec<Op>,
    wake: bool,
    /// Bounds given for hosts not attached yet.
    early_bounds: HashMap<HostId, Rect>,
    /// Messages posted on the per-view channel, not yet taken.
    view_messages: Vec<ViewMessage>,
    /// Chrome views requested before any chrome context existed.
    pending: HashMap<ViewId, PendingView>,
}

/// A chrome-environment view the core created before the chrome context existed: what the core
/// asked of it so far, applied when it is created.
#[derive(Debug, Clone)]
struct PendingView {
    host: HostId,
    url: Option<Url>,
    visible: bool,
}

/// Runs `f` on the engine state, then (with the state released) the GTK operations it queued
/// and the wake-up callback.
fn update<R>(rc: &Rc<RefCell<Inner>>, f: impl FnOnce(&mut Inner) -> R) -> R {
    let (r, ops, wake) = {
        let mut inner = rc.borrow_mut();
        let r = f(&mut inner);
        let ops = std::mem::take(&mut inner.ops);
        let wake = std::mem::take(&mut inner.wake)
            .then(|| inner.wakeup.clone())
            .flatten();
        (r, ops, wake)
    };
    for op in ops {
        op();
    }
    if let Some(w) = wake {
        w();
    }
    r
}

/// [`update`] through a weak reference; `None` once the engine is gone.
fn update_weak<R>(weak: &Weak<RefCell<Inner>>, f: impl FnOnce(&mut Inner) -> R) -> Option<R> {
    weak.upgrade().map(|rc| update(&rc, f))
}

impl WebKitEngine {
    /// Runs the start-up checks and creates the content environment. Call after `gtk::init`,
    /// on the GTK main thread, after the environment scrub. Creates nothing on failure.
    pub fn new(opts: EngineOptions) -> Result<Self, StartupError> {
        // 1. Engine variables must already be gone (the shell scrubs them first).
        let forbidden = crate::environment::forbidden_present();
        if !forbidden.is_empty() {
            for name in &forbidden {
                opts.security_sink
                    .record(SecurityEvent::ForbiddenConfiguration {
                        engine: "webkitgtk",
                        item: name.clone(),
                    });
            }
            return Err(StartupError::ForbiddenEnvironment { names: forbidden });
        }
        // 2. The version (before any API newer than the version getters is used), the sandbox
        //    (WebKit aborts the process if it cannot start, S4), the configuration and the data
        //    directories.
        crate::preflight::preflight(&opts.layout, (opts.runtime_version)())?;
        let config = EngineConfig::compiled_in()?;

        let content_settings = make_settings(&config.content_settings, &*opts.security_sink)?;
        let chrome_settings = make_settings(&config.chrome_settings, &*opts.security_sink)?;
        // The screen wake lock is granted silently by WebKit (finding S6): switch it off.
        match ffi::set_feature(&content_settings, "ScreenWakeLockAPI", false) {
            Ok(None | Some(false)) => {}
            Ok(Some(true)) => {
                return Err(StartupError::Engine(
                    "the screen wake lock cannot be disabled".into(),
                ));
            }
            Err(e) => return Err(StartupError::Engine(e)),
        }
        let content = new_content_env(&opts.layout, &config, &opts.content_languages)?;

        let inner = Rc::new_cyclic(|me| {
            RefCell::new(Inner {
                me: me.clone(),
                next_id: 1,
                views: HashMap::new(),
                hosts: HashMap::new(),
                content,
                chrome: opts.chrome,
                content_settings,
                chrome_settings,
                layout: opts.layout,
                languages: opts.content_languages,
                downloads_dir: opts.downloads_dir,
                sink: opts.security_sink,
                wakeup: opts.wakeup,
                events: Vec::new(),
                new_windows: HashMap::new(),
                permissions: HashMap::new(),
                dialogs: HashMap::new(),
                externals: HashMap::new(),
                subframes: HashMap::new(),
                certificates: HashMap::new(),
                allowed_hosts: HashSet::new(),
                ops: Vec::new(),
                wake: false,
                early_bounds: HashMap::new(),
                view_messages: Vec::new(),
                pending: HashMap::new(),
            })
        });
        signals::connect_context(&inner);
        start_network_watch(&inner);
        Ok(WebKitEngine { inner })
    }

    /// Hosts the views of window `host` in `overlay` (a `gtk::Overlay` whose main child is the
    /// chrome web view): adds a `gtk::Stack` overlay child placed at the content rectangle.
    ///
    /// The core creates a window's first views before the shell has the native window, so views
    /// (and bounds) may be given for a host that is not attached yet; they are placed here.
    pub fn attach_host(&mut self, host: HostId, overlay: &gtk::Overlay) {
        let stack = gtk::Stack::new();
        stack.set_transition_type(gtk::StackTransitionType::None);
        stack.set_no_show_all(true);
        overlay.add_overlay(&stack);
        overlay.set_overlay_pass_through(&stack, false);
        let early = self.inner.borrow_mut().early_bounds.remove(&host);
        let layout = Rc::new(RefCell::new(HostLayout {
            rect: early,
            ..HostLayout::default()
        }));
        let l = layout.clone();
        let stack_ref = stack.downgrade();
        overlay.connect_get_child_position(move |ov, w| {
            let stack = stack_ref.upgrade()?;
            if w != stack.upcast_ref::<gtk::Widget>() {
                return None;
            }
            let l = l.try_borrow().ok()?;
            Some(content_rect(ov, &l))
        });
        let old = self.inner.borrow_mut().hosts.insert(
            host,
            HostState {
                overlay: overlay.clone(),
                stack: stack.clone(),
                layout,
            },
        );
        if let Some(old) = old {
            for child in old.stack.children() {
                old.stack.remove(&child);
            }
            old.overlay.remove(&old.stack);
        }
        // Place the views created for this host before it was attached.
        let (waiting, visible) = {
            let inner = self.inner.borrow();
            let mut ids: Vec<(ViewId, WebView, bool)> = inner
                .views
                .iter()
                .filter(|(_, v)| v.host == Some(host))
                .map(|(id, v)| (*id, v.web.clone(), v.visible))
                .collect();
            ids.sort_by_key(|(id, _, _)| *id);
            let visible = ids
                .iter()
                .find(|(_, _, vis)| *vis)
                .map(|(_, w, _)| w.clone());
            (ids, visible)
        };
        for (_, web, _) in &waiting {
            if web.parent().is_none() {
                stack.add(web);
                web.show();
            }
        }
        if let Some(web) = visible {
            stack.set_visible_child(&web);
            stack.show();
        }
    }

    /// Removes window `host`'s container (its views should be closed first).
    pub fn detach_host(&mut self, host: HostId) {
        let old = self.inner.borrow_mut().hosts.remove(&host);
        if let Some(old) = old {
            for child in old.stack.children() {
                old.stack.remove(&child);
            }
            old.overlay.remove(&old.stack);
        }
    }

    /// Attaches the native window `host` (`ShellEngine::attach_window`): hosts its views in
    /// `overlay` as [`Self::attach_host`] does, and makes the context of the shell's `chrome`
    /// web view the chrome environment if none was given. Chrome views the core asked for before
    /// then are created now. Returns the overlay views created for the window (none yet: the
    /// overlay zone comes with task 5.8).
    pub fn attach_window(
        &mut self,
        host: HostId,
        overlay: &gtk::Overlay,
        chrome: &WebView,
    ) -> Result<Vec<ViewId>, EngineError> {
        {
            let mut inner = self.inner.borrow_mut();
            if inner.chrome.is_none() {
                inner.chrome = Some(ChromeEnvironment::of_view(chrome).ok_or(
                    EngineError::CreateFailed("the chrome web view has no context".into()),
                )?);
            }
        }
        self.attach_host(host, overlay);
        self.with(|inner| inner.realize_pending());
        Ok(Vec::new())
    }

    /// The native window `host` is about to be destroyed (`ShellEngine::detach_window`); its
    /// views are already closed.
    pub fn detach_window(&mut self, host: HostId) {
        self.detach_host(host);
    }

    /// Sets the callback run after events or channel messages are queued
    /// (`ShellEngine::set_waker`).
    pub fn set_waker(&mut self, waker: Rc<dyn Fn()>) {
        self.inner.borrow_mut().wakeup = Some(waker);
    }

    /// Messages posted on the per-view channel since the last call, in order.
    pub fn take_view_messages(&mut self) -> Vec<ViewMessage> {
        std::mem::take(&mut self.inner.borrow_mut().view_messages)
    }

    /// Hands one message (JSON text) to the internal page or overlay `view` through its channel.
    /// Content views never receive anything this way.
    pub fn post_to_view(&mut self, view: ViewId, json: &str) {
        let web = {
            let inner = self.inner.borrow();
            inner
                .views
                .get(&view)
                .filter(|v| v.env == EnvKind::Chrome)
                .map(|v| v.web.clone())
        };
        if let Some(web) = web {
            deliver(&web, json);
        }
    }

    /// Hands one event envelope (JSON text) of window `host` to each of its internal pages and
    /// overlays.
    pub fn deliver_event(&mut self, host: HostId, json: &str) {
        let webs: Vec<WebView> = {
            let inner = self.inner.borrow();
            let mut v: Vec<(ViewId, WebView)> = inner
                .views
                .iter()
                .filter(|(_, v)| v.env == EnvKind::Chrome && v.host == Some(host))
                .map(|(id, v)| (*id, v.web.clone()))
                .collect();
            v.sort_by_key(|(id, _)| *id);
            v.into_iter().map(|(_, w)| w).collect()
        };
        for web in webs {
            deliver(&web, json);
        }
    }

    /// The WebKit view behind `view` (for the shell's accessibility and diagnostics, and tests).
    pub fn web_view(&self, view: ViewId) -> Option<WebView> {
        self.inner.borrow().views.get(&view).map(|v| v.web.clone())
    }

    /// The content context (diagnostics and tests).
    pub fn content_context(&self) -> WebContext {
        self.inner.borrow().content.context.clone()
    }

    /// The process id of the content environment's network process, once it runs
    /// (diagnostics, and tests that make the environment fail).
    pub fn content_network_process(&self) -> Option<i32> {
        let mut inner = self.inner.borrow_mut();
        inner.find_network_process();
        inner.content.network_pid
    }

    fn with<R>(&mut self, f: impl FnOnce(&mut Inner) -> R) -> R {
        update(&self.inner, f)
    }
}

/// Calls the page's channel receiver in `web` with `m` = `json` (main world).
fn deliver(web: &WebView, json: &str) {
    let args = glib::VariantDict::new(None);
    args.insert_value("m", &json.to_variant());
    web.call_async_javascript_function(
        VIEW_CHANNEL_RECEIVE,
        Some(&args.end()),
        None,
        None,
        None::<&gio::Cancellable>,
        |_| {},
    );
}

/// The content rectangle of a host overlay.
/// How long after the history list moved a history move the browser requested is taken to have
/// stayed in the document (a cross-document move reaches `decide-policy` within milliseconds).
const HISTORY_SETTLE: Duration = Duration::from_millis(250);

/// Whether `a` and `b` name the same document (they differ at most in the fragment).
fn same_document(a: &Url, b: &Url) -> bool {
    let (mut a, mut b) = (a.clone(), b.clone());
    a.set_fragment(None);
    b.set_fragment(None);
    a == b
}

fn content_rect(ov: &gtk::Overlay, l: &HostLayout) -> gtk::gdk::Rectangle {
    let (aw, ah) = (ov.allocated_width().max(1), ov.allocated_height().max(1));
    match (l.fullscreen, l.rect) {
        (false, Some(r)) => {
            let x = (r.x.round() as i32).clamp(0, aw - 1);
            let y = (r.y.round() as i32).clamp(0, ah - 1);
            let w = (r.width.round() as i32).clamp(1, aw - x);
            let h = (r.height.round() as i32).clamp(1, ah - y);
            gtk::gdk::Rectangle::new(x, y, w, h)
        }
        _ => gtk::gdk::Rectangle::new(0, 0, aw, ah),
    }
}

/// `WebKitSettings` from the configuration, with the forbidden settings read back.
fn make_settings(
    values: &std::collections::BTreeMap<String, SettingValue>,
    sink: &dyn SecuritySink,
) -> Result<webkit2gtk::Settings, StartupError> {
    let s = webkit2gtk::Settings::new();
    for (name, value) in values {
        let Some(pspec) = s.find_property(name) else {
            return Err(StartupError::Engine(format!(
                "engine-config.toml: WebKitSettings has no property {name}"
            )));
        };
        let v: glib::Value = match value {
            SettingValue::Bool(b) => b.to_value(),
            SettingValue::Str(t) => t.to_value(),
            SettingValue::Int(i) => match pspec.value_type() {
                t if t == glib::Type::U32 => u32::try_from(*i)
                    .map_err(|_| StartupError::Engine(format!("{name}: out of range")))?
                    .to_value(),
                _ => i32::try_from(*i)
                    .map_err(|_| StartupError::Engine(format!("{name}: out of range")))?
                    .to_value(),
            },
        };
        if v.type_() != pspec.value_type() {
            return Err(StartupError::Engine(format!(
                "engine-config.toml: wrong type for {name}"
            )));
        }
        s.set_property_from_value(name, &v);
    }
    let mut items = Vec::new();
    for name in WEBKITGTK_MUST_BE_FALSE {
        if s.property::<bool>(name) {
            items.push((*name).to_string());
        }
    }
    if s.is_javascript_can_access_clipboard() {
        items.push("javascript-can-access-clipboard".into());
    }
    if !items.is_empty() {
        for item in &items {
            sink.record(SecurityEvent::ForbiddenConfiguration {
                engine: "webkitgtk",
                item: item.clone(),
            });
        }
        return Err(StartupError::ForbiddenConfiguration { items });
    }
    Ok(s)
}

/// A content context with its own data manager in the D8 directories, hardened before its first
/// view exists.
fn new_content_env(
    layout: &DataLayout,
    config: &EngineConfig,
    languages: &[String],
) -> Result<ContentEnv, StartupError> {
    let path = |p: &std::path::Path| p.to_string_lossy().into_owned();
    let data = WebsiteDataManager::builder()
        .base_data_directory(path(&layout.content_data))
        .base_cache_directory(path(&layout.content_cache))
        .build();
    if config.tls_errors_policy != "fail" || !config.sandbox || config.automation_allowed {
        return Err(StartupError::ForbiddenConfiguration {
            items: vec!["context".into()],
        });
    }
    data.set_tls_errors_policy(TLSErrorsPolicy::Fail);
    if let Some(cookies) = data.cookie_manager() {
        cookies.set_persistent_storage(
            &path(&layout.content_data.join("cookies.sqlite")),
            webkit2gtk::CookiePersistentStorage::Sqlite,
        );
    }
    let context = WebContext::builder().website_data_manager(&data).build();
    context.set_sandbox_enabled(true);
    context.set_automation_allowed(false);
    context.set_favicon_database_directory(Some(&path(&layout.content_data.join("icondatabase"))));
    let langs: Vec<&str> = languages.iter().map(String::as_str).collect();
    context.set_preferred_languages(&langs);
    if !context.is_sandbox_enabled()
        || context.is_automation_allowed()
        || data.tls_errors_policy() != TLSErrorsPolicy::Fail
    {
        return Err(StartupError::ForbiddenConfiguration {
            items: vec!["content context hardening did not apply".into()],
        });
    }
    // Starts the network process now, so it can be watched (it opens the HSTS store).
    data.fetch(
        WebsiteDataTypes::HSTS_CACHE,
        None::<&gio::Cancellable>,
        |_| {},
    );
    Ok(ContentEnv {
        context,
        data,
        failed: false,
        network_pid: None,
        dead_pids: Vec::new(),
    })
}

/// Polls the content network process (WebKitGTK restarts it silently, so the adapter reports
/// its death itself).
fn start_network_watch(rc: &Rc<RefCell<Inner>>) {
    let weak = Rc::downgrade(rc);
    glib::timeout_add_local(Duration::from_millis(200), move || {
        let Some(rc) = weak.upgrade() else {
            return glib::ControlFlow::Break;
        };
        update(&rc, |inner| inner.check_network_process());
        glib::ControlFlow::Continue
    });
}

impl Inner {
    fn next(&mut self) -> u64 {
        let id = self.next_id;
        self.next_id += 1;
        id
    }

    fn op(&mut self, f: impl FnOnce() + 'static) {
        self.ops.push(Box::new(f));
    }

    /// Queues a navigation call on view `id`'s web view, marked so that the `uri` change WebKit
    /// makes for the requested URL during the call is not taken for a commit.
    fn api_call(&mut self, id: ViewId, f: impl FnOnce(&WebView) + 'static) {
        let Some(web) = self.views.get(&id).map(|v| v.web.clone()) else {
            return;
        };
        let me = self.me.clone();
        let mark = move |on: bool| {
            update_weak(&me, |i| {
                if let Some(v) = i.views.get_mut(&id) {
                    v.in_api_call = on;
                }
            });
        };
        self.op(move || {
            mark(true);
            f(&web);
            mark(false);
        });
    }

    /// Queues an event (or holds it while the view's certificate error is being reported).
    fn emit(&mut self, e: EngineEvent) {
        if let Some(v) = e.view().and_then(|v| self.views.get_mut(&v))
            && let Some(held) = v.held_events.as_mut()
        {
            held.push(e);
            return;
        }
        self.events.push(e);
        self.wake = true;
    }

    fn log_blocked(&self, env: EnvKind, url: &str, reason: &'static str) {
        self.sink.record(SecurityEvent::NavigationBlocked {
            zone: match env {
                EnvKind::Content => "content",
                EnvKind::Chrome => "internal",
            },
            target: redact(url),
            reason,
        });
    }

    fn view_of(&self, web: &WebView) -> Option<ViewId> {
        self.views
            .iter()
            .find(|(_, v)| &v.web == web)
            .map(|(id, _)| *id)
    }

    // -----------------------------------------------------------------------------------------
    // Views

    /// A new web view for view `id` in `env`.
    fn new_web_view(&mut self, env: EnvKind, id: ViewId) -> Result<WebView, EngineError> {
        match env {
            EnvKind::Content => {
                if self.content.failed {
                    return Err(EngineError::EnvironmentFailed(EnvKind::Content));
                }
                // A fresh user content manager: no script message handlers, no user scripts.
                Ok(WebView::builder()
                    .web_context(&self.content.context)
                    .user_content_manager(&UserContentManager::new())
                    .settings(&self.content_settings)
                    .build())
            }
            EnvKind::Chrome => {
                let Some(chrome) = &self.chrome else {
                    return Err(EngineError::Unsupported("no chrome environment"));
                };
                // Internal pages and overlays get the per-view channel, and nothing else.
                let ucm = UserContentManager::new();
                let me = self.me.clone();
                ucm.connect_script_message_received(Some(VIEW_CHANNEL_HANDLER), move |_, r| {
                    let text = r
                        .js_value()
                        .filter(|v| v.is_string())
                        .map(|v| v.to_str().to_string());
                    if let Some(text) = text {
                        update_weak(&me, |i| {
                            if i.views.contains_key(&id) {
                                i.view_messages.push(ViewMessage { view: id, text });
                                i.wake = true;
                            }
                        });
                    }
                });
                if !ucm.register_script_message_handler(VIEW_CHANNEL_HANDLER) {
                    return Err(EngineError::CreateFailed(
                        "cannot register the per-view channel".into(),
                    ));
                }
                Ok(WebView::builder()
                    .web_context(&chrome.context)
                    .user_content_manager(&ucm)
                    .settings(&self.chrome_settings)
                    .build())
            }
        }
    }

    /// Registers a view with a new id (popups).
    fn register_view(&mut self, web: WebView, env: EnvKind) -> ViewId {
        let id = ViewId(self.next());
        self.register_view_as(id, web, env);
        id
    }

    fn register_view_as(&mut self, id: ViewId, web: WebView, env: EnvKind) {
        signals::connect_view(&self.me, id, &web);
        self.views.insert(id, ViewState::new(web, env));
    }

    /// Creates the chrome views requested before the chrome context existed, and applies what
    /// the core asked of them meanwhile.
    fn realize_pending(&mut self) {
        if self.chrome.is_none() {
            return;
        }
        let mut pending: Vec<(ViewId, PendingView)> = self.pending.drain().collect();
        pending.sort_by_key(|(id, _)| *id);
        for (id, p) in pending {
            let web = match self.new_web_view(EnvKind::Chrome, id) {
                Ok(w) => w,
                Err(_) => continue,
            };
            self.register_view_as(id, web, EnvKind::Chrome);
            if self.place(id, p.host).is_err() {
                continue;
            }
            if p.visible {
                self.show(id, true);
            }
            if let Some(url) = p.url {
                let _ = self.navigate(id, &url);
            }
        }
    }

    /// Assigns view `id` to window `host`; it is added to the window's container now if the host
    /// is attached, otherwise when it is ([`WebKitEngine::attach_host`]).
    fn place(&mut self, id: ViewId, host: HostId) -> Result<(), EngineError> {
        let stack = self.hosts.get(&host).map(|h| h.stack.clone());
        let Some(v) = self.views.get_mut(&id) else {
            return Err(EngineError::UnknownView(id));
        };
        v.host = Some(host);
        let Some(stack) = stack else {
            return Ok(());
        };
        let web = v.web.clone();
        self.op(move || {
            stack.add(&web);
            web.show();
        });
        Ok(())
    }

    /// Forgets a view and releases everything it waits on; the widget is destroyed.
    fn drop_view(&mut self, id: ViewId) {
        let Some(v) = self.views.remove(&id) else {
            return;
        };
        let mut decisions: Vec<PolicyDecision> = Vec::new();
        if let Some(m) = v.main {
            if let Phase::Deciding(d) = m.phase {
                decisions.push(d);
            }
            if let Some(h) = m.held_response {
                decisions.push(h.decision);
            }
        }
        if let Some(p) = v.popup {
            self.new_windows.remove(&p.request);
            if let Some((d, _)) = p.held {
                decisions.push(d);
            }
        }
        let subs: Vec<NavId> = self
            .subframes
            .iter()
            .filter(|(_, (vid, _))| *vid == id)
            .map(|(n, _)| *n)
            .collect();
        for n in subs {
            if let Some((_, h)) = self.subframes.remove(&n) {
                decisions.push(h.decision);
            }
        }
        let dialogs: Vec<RequestId> = self
            .dialogs
            .iter()
            .filter(|(_, (vid, _))| *vid == id)
            .map(|(r, _)| *r)
            .collect();
        let dialogs: Vec<_> = dialogs
            .into_iter()
            .filter_map(|r| self.dialogs.remove(&r).map(|(_, d)| d))
            .collect();
        let perms: Vec<RequestId> = self
            .permissions
            .iter()
            .filter(|(_, (vid, _))| *vid == id)
            .map(|(r, _)| *r)
            .collect();
        let perms: Vec<_> = perms
            .into_iter()
            .filter_map(|r| self.permissions.remove(&r).map(|(_, p)| p))
            .collect();
        self.externals.retain(|_, (vid, _)| *vid != id);
        self.view_messages.retain(|m| m.view != id);
        let stack = v
            .host
            .and_then(|h| self.hosts.get(&h))
            .map(|h| h.stack.clone());
        let web = v.web;
        self.op(move || {
            for d in decisions {
                d.ignore();
            }
            for d in dialogs {
                d.close();
            }
            for p in perms {
                use webkit2gtk::PermissionRequestExt;
                p.deny();
            }
            if let Some(stack) = stack
                && web.parent().as_ref() == Some(stack.upcast_ref())
            {
                stack.remove(&web);
            }
            // SAFETY: GTK FFI. The view is no longer referenced by the adapter's state or any
            // container; destroying it releases WebKit's own references (the page closes)
            // without running before-unload handlers, as close_view requires.
            unsafe { web.destroy() };
        });
    }

    /// Hides every view of window `host` (a pending view of it is about to become visible).
    fn hide_all_of(&mut self, host: HostId) {
        let shown: Vec<ViewId> = self
            .views
            .iter()
            .filter(|(_, v)| v.host == Some(host) && v.visible)
            .map(|(id, _)| *id)
            .collect();
        for id in shown {
            self.show(id, false);
        }
        for p in self.pending.values_mut().filter(|p| p.host == host) {
            p.visible = false;
        }
    }

    fn show(&mut self, id: ViewId, visible: bool) {
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        v.visible = visible;
        let web = v.web.clone();
        let Some(host) = v.host else {
            return;
        };
        if visible {
            // One visible view per window.
            for (oid, o) in self.views.iter_mut() {
                if *oid != id && o.host == Some(host) {
                    o.visible = false;
                }
            }
            for p in self.pending.values_mut().filter(|p| p.host == host) {
                p.visible = false;
            }
        }
        let Some(stack) = self.hosts.get(&host).map(|h| h.stack.clone()) else {
            return;
        };
        if visible {
            self.op(move || {
                stack.set_visible_child(&web);
                stack.show();
            });
        } else {
            self.op(move || {
                if web.is_focus()
                    && let Some(win) = web.toplevel().and_downcast::<gtk::Window>()
                {
                    win.set_focus(None::<&gtk::Widget>);
                }
                if stack.visible_child().as_ref() == Some(web.upcast_ref()) {
                    stack.hide();
                }
            });
        }
    }

    // -----------------------------------------------------------------------------------------
    // Navigation

    /// A browser-initiated navigation ([`EngineHost::navigate`]).
    fn navigate(&mut self, view: ViewId, url: &Url) -> Result<(), EngineError> {
        let Some(v) = self.views.get_mut(&view) else {
            return Err(EngineError::UnknownView(view));
        };
        let env = v.env;
        let loadable = match decide_url(url, Initiator::User, PolicyFrame::TopLevel) {
            Decision::Allow => Ok(()),
            Decision::Internal(_) if env == EnvKind::Chrome => Ok(()),
            Decision::External { .. } => {
                self.report_external(view, url.as_str(), true);
                return Ok(());
            }
            Decision::Internal(_) => Err("internal_in_content"),
            Decision::Block(r) => Err(r.as_str()),
        };
        if let Err(reason) = loadable {
            self.log_blocked(env, url.as_str(), reason);
            return Err(EngineError::Unsupported("URL not loadable in this view"));
        }
        let Some(v) = self.views.get_mut(&view) else {
            return Err(EngineError::UnknownView(view));
        };
        v.browser_nav = Some(BrowserNav::Load(url.clone()));
        let uri = url.to_string();
        self.api_call(view, move |web| web.load_uri(&uri));
        Ok(())
    }

    fn new_main(
        &mut self,
        id: ViewId,
        url: Url,
        cause: NavCause,
        gesture: bool,
        phase: Phase,
        started: bool,
    ) -> NavId {
        self.cancel_main(id);
        let nav = NavId(self.next());
        if let Some(v) = self.views.get_mut(&id) {
            v.progress = None;
            v.main = Some(MainNav {
                nav,
                url: url.clone(),
                cause,
                gesture,
                phase,
                started,
                committed: false,
                tls_failed: false,
                held_response: None,
            });
        }
        self.emit(EngineEvent::NavigationStarting {
            view: id,
            nav,
            url,
            frame: Frame::Main,
            cause,
            user_gesture: gesture,
            is_redirect: false,
        });
        nav
    }

    /// Ends the view's main navigation as cancelled (replaced by another one).
    fn cancel_main(&mut self, id: ViewId) {
        let Some(m) = self.views.get_mut(&id).and_then(|v| v.main.take()) else {
            return;
        };
        let mut decisions = Vec::new();
        if let Phase::Deciding(d) = m.phase {
            decisions.push(d);
        }
        if let Some(h) = m.held_response {
            decisions.push(h.decision);
        }
        if !decisions.is_empty() {
            self.op(move || decisions.into_iter().for_each(|d| d.ignore()));
        }
        self.emit(EngineEvent::NavigationCompleted {
            view: id,
            nav: m.nav,
            outcome: NavOutcome::Cancelled,
        });
    }

    fn report_external(&mut self, id: ViewId, uri: &str, gesture: bool) {
        let request = RequestId(self.next());
        let origin = self
            .views
            .get(&id)
            .and_then(|v| v.committed.as_ref())
            .map(|u| u.origin().ascii_serialization())
            .unwrap_or_else(|| "null".into());
        self.externals.insert(request, (id, uri.to_string()));
        self.emit(EngineEvent::ExternalSchemeRequested {
            view: id,
            request,
            uri: uri.to_string(),
            origin,
            user_gesture: gesture,
        });
    }

    /// `decide-policy` for a navigation action.
    fn navigation_action(
        &mut self,
        id: ViewId,
        decision: &PolicyDecision,
        info: &ActionInfo,
    ) -> Verdict {
        let Some(v) = self.views.get_mut(&id) else {
            return Verdict::Ignore;
        };
        let env = v.env;
        if env == EnvKind::Content && self.content.failed {
            return Verdict::Ignore;
        }
        // A popup's first navigation waits for the core's answer to the new-window request.
        if let Some(p) = v.popup.as_mut()
            && !p.allowed
        {
            p.held = Some((decision.clone(), info.clone()));
            return Verdict::Hold;
        }
        let Ok(url) = Url::parse(&info.uri) else {
            return Verdict::Ignore;
        };
        if info.new_window {
            // A link with a new-window target; `create` follows when allowed here.
            return match decide_url(&url, Initiator::WebContent, PolicyFrame::TopLevel) {
                Decision::Allow => Verdict::Use,
                Decision::External { .. } => {
                    self.report_external(id, &info.uri, info.gesture);
                    Verdict::Ignore
                }
                Decision::Block(r) => {
                    self.log_blocked(env, &info.uri, r.as_str());
                    Verdict::Ignore
                }
                Decision::Internal(_) => {
                    self.log_blocked(env, &info.uri, "internal_from_content");
                    Verdict::Ignore
                }
            };
        }
        // A server redirect of the main-frame navigation the core allowed: the core decides
        // again before the redirected request is sent.
        if info.redirect
            && matches!(policy::frame_agnostic(&url), policy::FrameAgnostic::Proceed)
            && let Some(m) = v.main.as_mut()
            && m.started
            && !m.committed
            && matches!(m.phase, Phase::Allowed)
        {
            m.url = url.clone();
            m.phase = Phase::Deciding(decision.clone());
            let (nav, cause, gesture) = (m.nav, m.cause, m.gesture);
            self.emit(EngineEvent::NavigationStarting {
                view: id,
                nav,
                url,
                frame: Frame::Main,
                cause,
                user_gesture: gesture,
                is_redirect: true,
            });
            return Verdict::Hold;
        }
        let browser = match &v.browser_nav {
            Some(BrowserNav::Load(u)) if !info.redirect && *u == url => true,
            Some(BrowserNav::Reload) if info.nav_type == NavType::Reload => true,
            Some(BrowserNav::History(_)) if info.nav_type == NavType::BackForward => true,
            _ => false,
        };
        if browser {
            v.browser_nav = None;
            // A fragment of the current document: WebKit scrolls without loading, and the view's
            // `uri` already shows the URL (set when the load was requested), so report the
            // same-document commit here.
            if info.nav_type != NavType::Reload
                && url.fragment().is_some()
                && v.committed.as_ref().is_some_and(|c| same_document(c, &url))
            {
                self.same_document_commit(id, url);
                return Verdict::Use;
            }
        }
        let fresh = v.committed.is_none() && v.main.is_none() && !info.redirect;
        let known_main = browser || fresh || (env == EnvKind::Chrome && !info.redirect);
        if known_main {
            let initiator = if browser {
                Initiator::User
            } else {
                Initiator::WebContent
            };
            let allowed = match decide_url(&url, initiator, PolicyFrame::TopLevel) {
                Decision::Allow => Ok(()),
                Decision::Internal(_) if env == EnvKind::Chrome && browser => Ok(()),
                Decision::Internal(_) => Err("internal_from_content"),
                Decision::External { .. } => {
                    self.report_external(id, &info.uri, browser || info.gesture);
                    return Verdict::Ignore;
                }
                Decision::Block(r) => Err(r.as_str()),
            };
            if let Err(reason) = allowed {
                self.log_blocked(env, &info.uri, reason);
                return Verdict::Ignore;
            }
            let (cause, gesture) = if browser {
                (NavCause::Browser, true)
            } else {
                (policy::cause_of(info.nav_type), info.gesture)
            };
            self.new_main(
                id,
                url,
                cause,
                gesture,
                Phase::Deciding(decision.clone()),
                false,
            );
            return Verdict::Hold;
        }
        match policy::frame_agnostic(&url) {
            policy::FrameAgnostic::Proceed => {
                v.actions.push_back(ActionRecord {
                    info: info.clone(),
                    at: Instant::now(),
                });
                while v.actions.len() > 16 {
                    v.actions.pop_front();
                }
                Verdict::Use
            }
            policy::FrameAgnostic::External(_) => {
                self.report_external(id, &info.uri, info.gesture);
                Verdict::Ignore
            }
            policy::FrameAgnostic::Blocked(r) => {
                self.log_blocked(env, &info.uri, r.as_str());
                Verdict::Ignore
            }
        }
    }

    /// A main-frame load started (`load-changed` `STARTED`).
    fn load_started(&mut self, id: ViewId, uri: Option<String>) {
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        if let Some(m) = v.main.as_mut()
            && !m.started
            && matches!(m.phase, Phase::Allowed)
        {
            m.started = true;
            return;
        }
        // A page-initiated main-frame navigation (or one replacing the current one).
        let cutoff = Instant::now() - Duration::from_secs(10);
        let record = loop {
            match v.actions.pop_back() {
                Some(r) if r.at >= cutoff && !r.info.redirect => break Some(r),
                Some(_) => continue,
                None => break None,
            }
        };
        v.actions.clear();
        v.suppress_failure = false;
        let url = record
            .as_ref()
            .and_then(|r| Url::parse(&r.info.uri).ok())
            .or_else(|| uri.and_then(|u| Url::parse(&u).ok()));
        let Some(url) = url else {
            return;
        };
        let (cause, gesture) = record
            .map(|r| (policy::cause_of(r.info.nav_type), r.info.gesture))
            .unwrap_or((NavCause::Other, false));
        self.new_main(id, url, cause, gesture, Phase::Reported, true);
    }

    /// A main-frame redirect (`load-changed` `REDIRECTED`).
    fn load_redirected(&mut self, id: ViewId, uri: Option<String>) {
        let Some(url) = uri.and_then(|u| Url::parse(&u).ok()) else {
            return;
        };
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        let Some(m) = v.main.as_mut() else {
            return;
        };
        if m.url == url {
            return;
        }
        m.url = url.clone();
        m.phase = Phase::Reported;
        let (nav, cause, gesture) = (m.nav, m.cause, m.gesture);
        self.emit(EngineEvent::NavigationStarting {
            view: id,
            nav,
            url,
            frame: Frame::Main,
            cause,
            user_gesture: gesture,
            is_redirect: true,
        });
    }

    /// `decide-policy` for a response.
    fn response(
        &mut self,
        id: ViewId,
        decision: &PolicyDecision,
        main_frame: bool,
        uri: Option<String>,
        download: bool,
    ) -> Verdict {
        let Some(v) = self.views.get_mut(&id) else {
            return Verdict::Ignore;
        };
        let fallback = if download {
            Verdict::Download
        } else {
            Verdict::Use
        };
        if main_frame {
            return match v.main.as_mut() {
                Some(m) => match m.phase {
                    Phase::Allowed => fallback,
                    Phase::Reported => {
                        m.held_response = Some(HeldResponse {
                            decision: decision.clone(),
                            download,
                        });
                        Verdict::Hold
                    }
                    Phase::Deciding(_) => Verdict::Ignore,
                },
                None => fallback,
            };
        }
        let Some(url) = uri.and_then(|u| Url::parse(&u).ok()) else {
            return Verdict::Ignore;
        };
        let nav = NavId(self.next());
        self.subframes.insert(
            nav,
            (
                id,
                HeldResponse {
                    decision: decision.clone(),
                    download,
                },
            ),
        );
        self.emit(EngineEvent::NavigationStarting {
            view: id,
            nav,
            url,
            frame: Frame::Sub,
            cause: NavCause::Other,
            user_gesture: false,
            is_redirect: false,
        });
        Verdict::Hold
    }

    fn release(&mut self, held: HeldResponse) {
        self.op(move || {
            if held.download {
                held.decision.download();
            } else {
                held.decision.use_();
            }
        });
    }

    fn committed(&mut self, id: ViewId, uri: Option<String>, info: SecurityInfo) {
        let Some(url) = uri.and_then(|u| Url::parse(&u).ok()) else {
            return;
        };
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        v.committed = Some(url.clone());
        v.renderer_gone = false;
        // A new document: its title and icon are reported even when equal to the last ones
        // (the core starts each committed document without them).
        v.title = None;
        v.favicon = None;
        v.actions.clear();
        v.security = Some((url.clone(), info.clone()));
        let nav = match v.main.as_mut() {
            Some(m) => {
                m.committed = true;
                m.nav
            }
            None => NavId(self.next()),
        };
        self.emit(EngineEvent::NavigationCommitted {
            view: id,
            nav,
            url: url.clone(),
            frame: Frame::Main,
            is_same_document: false,
        });
        self.emit(EngineEvent::SecurityStateChanged {
            view: id,
            url,
            info,
        });
    }

    fn finished(&mut self, id: ViewId) {
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        if let Some(m) = &v.main
            && m.committed
            && !m.tls_failed
        {
            let nav = m.nav;
            v.main = None;
            self.emit(EngineEvent::NavigationCompleted {
                view: id,
                nav,
                outcome: NavOutcome::Succeeded,
            });
        }
    }

    fn failed(&mut self, id: ViewId, domain: &str, code: i32) {
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        if std::mem::take(&mut v.suppress_failure) {
            return;
        }
        let Some(m) = v.main.take() else {
            return;
        };
        if m.tls_failed {
            v.main = Some(m);
            return;
        }
        let outcome = match policy::load_failure(domain, code) {
            policy::LoadFailure::Cancelled => NavOutcome::Cancelled,
            policy::LoadFailure::Failed(e) => NavOutcome::Failed(e),
        };
        self.emit(EngineEvent::NavigationCompleted {
            view: id,
            nav: m.nav,
            outcome,
        });
    }

    /// The view's `uri` changed (`uri` notify), or its history list did (`from_history`): a
    /// same-document navigation commits unless a load is in progress.
    ///
    /// WebKit shows the URL of a navigation the browser requested at once, before any decision:
    /// that is not a commit. A history move the browser requested also moves the history list at
    /// once, whether the entry is in the same document or not; the move is settled shortly after
    /// ([`Self::settle_history_move`]): a cross-document move reaches `decide-policy` first.
    fn uri_changed(&mut self, id: ViewId, uri: Option<String>, loading: bool, from_history: bool) {
        let Some(url) = uri.and_then(|u| Url::parse(&u).ok()) else {
            return;
        };
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        let requested = v
            .browser_nav
            .as_ref()
            .and_then(BrowserNav::target)
            .is_some_and(|t| *t == url);
        if requested
            && from_history
            && v.main.is_none()
            && matches!(v.browser_nav, Some(BrowserNav::History(_)))
        {
            let me = self.me.clone();
            glib::timeout_add_local_once(HISTORY_SETTLE, move || {
                update_weak(&me, |i| i.settle_history_move(id, url));
            });
            return;
        }
        let provisional = v.main.as_ref().is_some_and(|m| !m.committed);
        if v.in_api_call
            || requested
            || loading && provisional
            || v.committed.is_none()
            || v.committed.as_ref() == Some(&url)
        {
            return;
        }
        self.same_document_commit(id, url);
    }

    /// A history move the browser requested to `target` that has not reached `decide-policy` and
    /// started no load: it stayed in the document.
    fn settle_history_move(&mut self, id: ViewId, target: Url) {
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        let pending = matches!(&v.browser_nav, Some(BrowserNav::History(Some(t))) if *t == target);
        if !pending || v.main.is_some() || v.web.is_loading() {
            return;
        }
        if v.web.uri().is_none_or(|u| u.as_str() != target.as_str()) {
            return;
        }
        v.browser_nav = None;
        if v.committed.as_ref() != Some(&target) {
            self.same_document_commit(id, target);
        }
    }

    fn same_document_commit(&mut self, id: ViewId, url: Url) {
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        v.committed = Some(url.clone());
        v.browser_nav = None;
        let uri = url.as_str().to_string();
        v.actions.retain(|r| r.info.uri != uri);
        let nav = NavId(self.next());
        self.emit(EngineEvent::NavigationCommitted {
            view: id,
            nav,
            url,
            frame: Frame::Main,
            is_same_document: true,
        });
    }

    /// WebKit's load estimate changed: reported for the current main-frame navigation, up to
    /// its end (1.0).
    fn progress_changed(&mut self, id: ViewId, progress: f64) {
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        let progress = progress.clamp(0.0, 1.0);
        let current = v.main.is_some() || v.progress.is_some_and(|p| p < 1.0);
        if !current || v.progress == Some(progress) || v.progress.is_some_and(|p| p > progress) {
            return;
        }
        v.progress = Some(progress);
        self.emit(EngineEvent::LoadProgress { view: id, progress });
    }

    fn history_changed(&mut self, id: ViewId, can_back: bool, can_forward: bool) {
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        if v.history == Some((can_back, can_forward)) {
            return;
        }
        if v.history.is_none() && !can_back && !can_forward {
            v.history = Some((false, false));
            return;
        }
        v.history = Some((can_back, can_forward));
        self.emit(EngineEvent::HistoryAvailability {
            view: id,
            can_back,
            can_forward,
        });
    }

    // -----------------------------------------------------------------------------------------
    // Environment failure

    fn find_network_process(&mut self) {
        if self.content.failed || self.content.network_pid.is_some() {
            return;
        }
        let dirs = [
            self.layout.content_data.as_path(),
            self.layout.content_cache.as_path(),
        ];
        self.content.network_pid = procs::network_process(&dirs, &self.content.dead_pids);
    }

    fn check_network_process(&mut self) {
        self.find_network_process();
        let Some(pid) = self.content.network_pid else {
            return;
        };
        if procs::alive(pid) {
            return;
        }
        self.content.dead_pids.push(pid);
        self.content.network_pid = None;
        self.content.failed = true;
        let ids: Vec<ViewId> = self
            .views
            .iter()
            .filter(|(_, v)| v.env == EnvKind::Content)
            .map(|(id, _)| *id)
            .collect();
        for id in ids {
            self.drop_view(id);
        }
        self.new_windows
            .retain(|_, w| !matches!(w, NewWindow::Pending(_)));
        self.emit(EngineEvent::EnvironmentFailed {
            env: EnvKind::Content,
        });
    }
}

/// What a `decide-policy` handler does with the decision.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Verdict {
    /// Kept until the core answers.
    Hold,
    Use,
    Ignore,
    Download,
}

impl EngineHost for WebKitEngine {
    fn create_view(&mut self, req: CreateView) -> Result<ViewId, EngineError> {
        self.with(|inner| {
            if let Some(request) = req.popup_for {
                let Some(NewWindow::Pending(id)) = inner.new_windows.get(&request) else {
                    return Err(EngineError::CreateFailed(format!(
                        "no pending new-window request {request}"
                    )));
                };
                let id = *id;
                if inner.views.get(&id).is_some_and(|v| v.host.is_none()) {
                    inner.place(id, req.host)?;
                }
                return Ok(id);
            }
            if req.env == EnvKind::Chrome && inner.chrome.is_none() {
                // The chrome context arrives with the first window (attach_window).
                let id = ViewId(inner.next());
                inner.pending.insert(
                    id,
                    PendingView {
                        host: req.host,
                        url: None,
                        visible: false,
                    },
                );
                return Ok(id);
            }
            let id = ViewId(inner.next());
            let web = inner.new_web_view(req.env, id)?;
            inner.register_view_as(id, web, req.env);
            inner.place(id, req.host)?;
            Ok(id)
        })
    }

    fn close_view(&mut self, view: ViewId) {
        self.with(|inner| {
            inner.pending.remove(&view);
            inner.drop_view(view);
        });
    }

    fn request_close(&mut self, view: ViewId) {
        self.with(|inner| {
            if inner.pending.contains_key(&view) {
                // No page yet, so no before-unload handler.
                inner.emit(EngineEvent::CloseApproved { view });
                return;
            }
            let Some(v) = inner.views.get_mut(&view) else {
                return;
            };
            v.close_requested = true;
            let web = v.web.clone();
            inner.op(move || web.try_close());
        });
    }

    fn navigate(&mut self, view: ViewId, url: &Url) -> Result<(), EngineError> {
        self.with(|inner| {
            if let Some(p) = inner.pending.get_mut(&view) {
                p.url = Some(url.clone());
                return Ok(());
            }
            inner.navigate(view, url)
        })
    }

    fn decide_navigation(&mut self, view: ViewId, nav: NavId, decision: NavDecision) {
        self.with(|inner| {
            if let Some((vid, held)) = inner.subframes.remove(&nav) {
                if vid == view {
                    match decision {
                        NavDecision::Allow => inner.release(held),
                        NavDecision::Cancel => inner.op(move || held.decision.ignore()),
                    }
                }
                return;
            }
            let Some(v) = inner.views.get_mut(&view) else {
                return;
            };
            let Some(m) = v.main.as_mut().filter(|m| m.nav == nav) else {
                return;
            };
            match decision {
                NavDecision::Allow => match std::mem::replace(&mut m.phase, Phase::Allowed) {
                    Phase::Deciding(d) => inner.op(move || d.use_()),
                    Phase::Reported => {
                        if let Some(held) = m.held_response.take() {
                            inner.release(held);
                        }
                    }
                    Phase::Allowed => {}
                },
                NavDecision::Cancel => {
                    let Some(m) = v.main.take() else { return };
                    let web = v.web.clone();
                    match m.phase {
                        Phase::Deciding(d) => {
                            // A refused redirect ends a running load, which then fails.
                            v.suppress_failure = m.started;
                            inner.op(move || d.ignore());
                        }
                        Phase::Reported | Phase::Allowed => {
                            v.suppress_failure = true;
                            match m.held_response {
                                Some(h) => inner.op(move || h.decision.ignore()),
                                None => inner.op(move || web.stop_loading()),
                            }
                        }
                    }
                    inner.emit(EngineEvent::NavigationCompleted {
                        view,
                        nav,
                        outcome: NavOutcome::Cancelled,
                    });
                }
            }
        });
    }

    fn go_back(&mut self, view: ViewId) {
        self.with(|inner| {
            if let Some(v) = inner.views.get_mut(&view)
                && v.web.can_go_back()
            {
                let target = v
                    .web
                    .back_forward_list()
                    .and_then(|l| l.back_item())
                    .and_then(|i| i.uri())
                    .and_then(|u| Url::parse(&u).ok());
                v.browser_nav = Some(BrowserNav::History(target));
                inner.api_call(view, |web| web.go_back());
            }
        });
    }

    fn go_forward(&mut self, view: ViewId) {
        self.with(|inner| {
            if let Some(v) = inner.views.get_mut(&view)
                && v.web.can_go_forward()
            {
                let target = v
                    .web
                    .back_forward_list()
                    .and_then(|l| l.forward_item())
                    .and_then(|i| i.uri())
                    .and_then(|u| Url::parse(&u).ok());
                v.browser_nav = Some(BrowserNav::History(target));
                inner.api_call(view, |web| web.go_forward());
            }
        });
    }

    fn reload(&mut self, view: ViewId, bypass_cache: bool) {
        self.with(|inner| {
            if let Some(v) = inner.views.get_mut(&view) {
                v.browser_nav = Some(BrowserNav::Reload);
                inner.api_call(view, move |web| {
                    if bypass_cache {
                        web.reload_bypass_cache();
                    } else {
                        web.reload();
                    }
                });
            }
        });
    }

    fn stop(&mut self, view: ViewId) {
        self.with(|inner| {
            let Some(v) = inner.views.get_mut(&view) else {
                return;
            };
            if let Some(m) = v.main.as_ref()
                && matches!(m.phase, Phase::Deciding(_))
            {
                inner.cancel_main(view);
                return;
            }
            let web = v.web.clone();
            inner.op(move || web.stop_loading());
        });
    }

    fn set_visible(&mut self, view: ViewId, visible: bool) {
        self.with(|inner| {
            if let Some(host) = inner.pending.get(&view).map(|p| p.host) {
                if visible {
                    inner.hide_all_of(host);
                }
                if let Some(p) = inner.pending.get_mut(&view) {
                    p.visible = visible;
                }
                return;
            }
            inner.show(view, visible);
        });
    }

    fn focus_view(&mut self, view: ViewId) {
        self.with(|inner| {
            let Some(v) = inner.views.get(&view) else {
                return;
            };
            if !v.visible || v.host.is_none() {
                return;
            }
            let web = v.web.clone();
            inner.op(move || {
                if web.parent().is_some() {
                    web.grab_focus();
                }
            });
        });
    }

    fn set_bounds(&mut self, host: HostId, rect: Rect) {
        self.with(|inner| {
            let Some(h) = inner.hosts.get(&host) else {
                inner.early_bounds.insert(host, rect);
                return;
            };
            h.layout.borrow_mut().rect = Some(rect);
            let overlay = h.overlay.clone();
            inner.op(move || overlay.queue_resize());
        });
    }

    fn respond_new_window(&mut self, request: RequestId, response: NewWindowResponse) {
        self.with(|inner| {
            let Some(NewWindow::Pending(id)) = inner.new_windows.remove(&request) else {
                return;
            };
            match response {
                NewWindowResponse::Allow(view) if view == id => {
                    let held = inner.views.get_mut(&id).and_then(|v| {
                        let p = v.popup.as_mut()?;
                        p.allowed = true;
                        p.held.take()
                    });
                    if let Some((decision, info)) = held {
                        match inner.navigation_action(id, &decision, &info) {
                            Verdict::Use => inner.op(move || decision.use_()),
                            Verdict::Ignore => inner.op(move || decision.ignore()),
                            Verdict::Download => inner.op(move || decision.download()),
                            Verdict::Hold => {}
                        }
                    }
                }
                _ => inner.drop_view(id),
            }
        });
    }

    fn respond_permission(&mut self, request: RequestId, decision: PermissionDecision) {
        self.with(|inner| {
            let Some((_, req)) = inner.permissions.remove(&request) else {
                return;
            };
            match decision {
                PermissionDecision::Deny => inner.op(move || {
                    use webkit2gtk::PermissionRequestExt;
                    req.deny();
                }),
            }
        });
    }

    fn respond_dialog(&mut self, request: RequestId, response: DialogResponse) {
        self.with(|inner| {
            let Some((_, dialog)) = inner.dialogs.remove(&request) else {
                return;
            };
            inner.op(move || {
                use webkit2gtk::ScriptDialogType as T;
                match dialog.dialog_type() {
                    T::Confirm | T::BeforeUnloadConfirm => {
                        dialog.confirm_set_confirmed(response.accept);
                    }
                    T::Prompt if response.accept => {
                        let text = response
                            .text
                            .or_else(|| dialog.prompt_get_default_text().map(|t| t.to_string()))
                            .unwrap_or_default();
                        dialog.prompt_set_text(&text);
                    }
                    _ => {}
                }
                dialog.close();
            });
        });
    }

    fn respond_external_scheme(&mut self, request: RequestId, launch: bool) {
        self.with(|inner| {
            let Some((_, uri)) = inner.externals.remove(&request) else {
                return;
            };
            if launch {
                // The desktop's handler for the scheme (through the portal inside a sandboxed
                // package); the browser itself loads nothing.
                inner.op(move || {
                    if let Err(e) =
                        gio::AppInfo::launch_default_for_uri(&uri, None::<&gio::AppLaunchContext>)
                    {
                        eprintln!(
                            "vb-engine-webkitgtk: no application for {}: {e}",
                            redact(&uri)
                        );
                    }
                });
            }
        });
    }

    fn allow_certificate(&mut self, host: &str) {
        self.with(|inner| {
            let host = host.trim_end_matches('.').to_ascii_lowercase();
            let Some(cert) = inner.certificates.get(&host).cloned() else {
                return;
            };
            inner.allowed_hosts.insert(host.clone());
            let ctx = inner.content.context.clone();
            inner.op(move || ctx.allow_tls_certificate_for_host(&cert, &host));
        });
    }

    fn terminate_renderer(&mut self, view: ViewId) {
        self.with(|inner| {
            let Some(v) = inner.views.get_mut(&view) else {
                return;
            };
            v.terminated_by_us = true;
            let web = v.web.clone();
            inner.op(move || web.terminate_web_process());
        });
    }

    fn recreate_environment(&mut self, env: EnvKind) -> Result<(), EngineError> {
        if env == EnvKind::Chrome {
            return Err(EngineError::Unsupported(
                "the chrome environment belongs to the shell",
            ));
        }
        let (layout, langs) = {
            let inner = self.inner.borrow();
            if !inner.content.failed {
                return Ok(());
            }
            (inner.layout.clone(), inner.languages.clone())
        };
        let config =
            EngineConfig::compiled_in().map_err(|e| EngineError::CreateFailed(e.to_string()))?;
        let content = new_content_env(&layout, &config, &langs)
            .map_err(|e| EngineError::CreateFailed(e.to_string()))?;
        self.with(|inner| {
            let dead = std::mem::take(&mut inner.content.dead_pids);
            inner.content = content;
            inner.content.dead_pids = dead;
        });
        signals::connect_context(&self.inner);
        Ok(())
    }

    fn exit_fullscreen(&mut self, view: ViewId) {
        self.with(|inner| {
            let Some(v) = inner.views.get(&view) else {
                return;
            };
            let web = v.web.clone();
            inner.op(move || {
                // No public "leave fullscreen" call exists in webkit2gtk-4.1; the document API
                // runs in an isolated world the page cannot observe.
                web.evaluate_javascript(
                    "if (document.fullscreenElement) document.exitFullscreen();",
                    Some("vietbrowser-adapter"),
                    None,
                    None::<&gio::Cancellable>,
                    |_| {},
                );
            });
        });
    }

    fn set_content_languages(&mut self, tags: &[String]) {
        self.with(|inner| {
            inner.languages = tags.to_vec();
            let ctx = inner.content.context.clone();
            let tags = tags.to_vec();
            inner.op(move || {
                let langs: Vec<&str> = tags.iter().map(String::as_str).collect();
                ctx.set_preferred_languages(&langs);
            });
        });
    }

    fn set_reputation_checking(&mut self, _enabled: bool) {
        // WebKitGTK has no reputation service (safe-browsing/platforms-without-a-reputation-service).
    }

    fn clear_browsing_data(&mut self, kinds: DataKinds, since_unix_ms: Option<i64>) -> RequestId {
        self.with(|inner| {
            let request = RequestId(inner.next());
            let mut types = WebsiteDataTypes::empty();
            if kinds.cookies {
                types |= WebsiteDataTypes::COOKIES
                    | WebsiteDataTypes::LOCAL_STORAGE
                    | WebsiteDataTypes::SESSION_STORAGE
                    | WebsiteDataTypes::INDEXEDDB_DATABASES
                    | WebsiteDataTypes::WEBSQL_DATABASES
                    | WebsiteDataTypes::SERVICE_WORKER_REGISTRATIONS
                    | WebsiteDataTypes::DOM_CACHE
                    | WebsiteDataTypes::DEVICE_ID_HASH_SALT;
            }
            if kinds.cache {
                types |= WebsiteDataTypes::MEMORY_CACHE
                    | WebsiteDataTypes::DISK_CACHE
                    | WebsiteDataTypes::OFFLINE_APPLICATION_CACHE;
            }
            if types.is_empty() {
                inner.emit(EngineEvent::BrowsingDataCleared { request });
                return request;
            }
            let span = since_unix_ms
                .map(|since| {
                    let now = glib::real_time() / 1000;
                    (now - since).max(0) * 1000
                })
                .unwrap_or(0);
            let data = inner.content.data.clone();
            let weak = glib::thread_guard::ThreadGuard::new(inner.me.clone());
            inner.op(move || {
                data.clear(
                    types,
                    glib::TimeSpan::from_microseconds(span),
                    None::<&gio::Cancellable>,
                    move |_| {
                        update_weak(weak.get_ref(), |inner| {
                            inner.emit(EngineEvent::BrowsingDataCleared { request });
                        });
                    },
                );
            });
            request
        })
    }

    fn take_events(&mut self) -> Vec<EngineEvent> {
        std::mem::take(&mut self.inner.borrow_mut().events)
    }
}

impl Drop for WebKitEngine {
    fn drop(&mut self) {
        let ids: Vec<ViewId> = self.inner.borrow().views.keys().copied().collect();
        update(&self.inner, |inner| {
            for id in ids {
                inner.drop_view(id);
            }
        });
    }
}

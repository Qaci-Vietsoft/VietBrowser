//! The browser (design D6): windows, tabs and every core policy, driven by commands from the
//! router and by events from the engine, on the browser thread without locks.
//!
//! - Commands arrive through [`Browser::handle`], which runs the [router](crate::router) with the
//!   caller context of the delivering view and then drains the engine's events.
//! - Engine events are drained by [`Browser::pump`] (the shell calls it when the engine has
//!   events, and at [`Browser::next_deadline`]). Events for views the core no longer knows
//!   (closed tabs, lost environments) are dropped without touching any tab.
//! - Everything for the UI is queued as [`Output`]: per-window events with a strictly increasing
//!   `seq`, and requests to open or close native windows or to restart the application. The
//!   shell takes them with [`Browser::take_outputs`].
//! - Browser shortcuts pressed in a tab's web view arrive as engine events and run the same
//!   commands as the chrome's shortcuts (`shortcuts`).
//! - Time comes from the injected [`Clock`]; storage work goes to the IO actor. Suggestion lookups
//!   are polled without blocking; visit batches and deletions are written synchronously.

mod commands;
mod events;
mod omnibox;
pub mod shortcuts;
mod tabs;

use crate::clock::Clock;
use crate::model::{ClosedTabs, Tab, Window, diff};
use crate::recovery::FailureHistory;
use crate::router::{self, Input};
use crate::settings::{PrefsBackend, Settings};
use crate::visits::VisitBuffer;
use serde_json::json;
use std::collections::{BTreeMap, HashMap, HashSet};
use std::fmt;
use std::sync::Arc;
use url::Url;
use vb_engine::{EngineError, EngineHost, EnvKind, Rect, RequestId, ViewId};
use vb_protocol::{
    BrowsingDataCleared, DialogId, DialogShow, ErrorBody, ErrorCode, Event, EventEnvelope,
    ExternalSchemePrompt, InternalPage, InterstitialId, InterstitialShow, NoticeKind, NoticeShow,
    PromptId, Response, TabId, TabInfo, WindowId, WindowSnapshot,
};
use vb_security::events::SecuritySink;
use vb_security::views::{ViewKey, ViewRegistry, ViewRole};
use vb_storage::{HistoryHandle, StorageError, Transition};

/// Something for the shell to do.
// Nearly every output is an event; boxing it would allocate once per event to save space on
// the rare shell request.
#[allow(clippy::large_enum_variant)]
#[derive(Debug, Clone, PartialEq)]
pub enum Output {
    /// Deliver this event to the window's chrome and the views that show its tabs.
    Event(EventEnvelope),
    /// Open or close a native window, or restart the application.
    Shell(ShellRequest),
}

/// A request for the platform shell.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ShellRequest {
    /// Create the native window and its chrome view for this browser window, then call
    /// [`Browser::attach_chrome`].
    OpenWindow(WindowId),
    /// Destroy the native window (its last tab closed, or it was closed).
    CloseWindow(WindowId),
    /// Restart the application (`app.restart`, offered after automatic recovery stopped): shut
    /// down as on exit ([`Browser::shutdown`], then storage and the engine), and start again.
    Restart,
}

/// Problems found at startup that the user is told about.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct StartupNotices {
    /// Stored settings were unreadable and defaults are in effect.
    pub settings_reset: bool,
    /// The history database was unreadable and a new one was created.
    pub history_reset: bool,
}

/// Registry changes queued while the router holds the registry; applied after each command and
/// each batch of engine events.
#[derive(Debug)]
pub(crate) enum ViewOp {
    Register(ViewKey, ViewRole),
    Unregister(ViewKey),
    InternalPage(ViewKey, Option<InternalPage>),
    ContentOrigin(ViewKey, String),
}

#[derive(Debug)]
pub(crate) struct DialogRec {
    pub tab: TabId,
    pub window: WindowId,
    pub request: RequestId,
    pub show: DialogShow,
    pub shown: bool,
}

#[derive(Debug)]
pub(crate) struct InterstitialRec {
    pub tab: TabId,
    pub window: WindowId,
    pub show: InterstitialShow,
    /// What proceeding loads.
    pub target: Url,
    pub transition: Transition,
}

#[derive(Debug)]
pub(crate) struct PromptRec {
    pub tab: TabId,
    pub window: WindowId,
    pub request: RequestId,
    pub show: ExternalSchemePrompt,
}

#[derive(Debug, Default)]
pub(crate) struct Ids {
    window: u32,
    tab: u32,
    dialog: u32,
    interstitial: u32,
    prompt: u32,
}

impl Ids {
    fn next(counter: &mut u32) -> u32 {
        *counter += 1;
        *counter
    }
    pub fn window(&mut self) -> WindowId {
        WindowId(Self::next(&mut self.window))
    }
    pub fn tab(&mut self) -> TabId {
        TabId(Self::next(&mut self.tab))
    }
    pub fn dialog(&mut self) -> DialogId {
        DialogId(Self::next(&mut self.dialog))
    }
    pub fn interstitial(&mut self) -> InterstitialId {
        InterstitialId(Self::next(&mut self.interstitial))
    }
    pub fn prompt(&mut self) -> PromptId {
        PromptId(Self::next(&mut self.prompt))
    }
}

/// The browser state and policies; the router's command handler.
pub(crate) struct Core<E: EngineHost, B: PrefsBackend> {
    pub engine: E,
    pub settings: Settings<B>,
    pub history: HistoryHandle,
    pub clock: Box<dyn Clock>,
    pub sink: Arc<dyn SecuritySink>,
    pub windows: BTreeMap<WindowId, Window>,
    pub tabs: HashMap<TabId, Tab>,
    pub by_view: HashMap<ViewId, TabId>,
    pub ids: Ids,
    pub closed: ClosedTabs,
    pub visits: VisitBuffer,
    pub suggest: Vec<omnibox::PendingSuggest>,
    pub dialogs: HashMap<DialogId, DialogRec>,
    pub interstitials: HashMap<InterstitialId, InterstitialRec>,
    pub prompts: HashMap<PromptId, PromptRec>,
    pub data_clears: HashMap<RequestId, BrowsingDataCleared>,
    /// Hosts whose certificate errors the user proceeded through (this session only).
    pub cert_bypass: HashSet<String>,
    /// Hosts the user chose to continue to over HTTP (this session only).
    pub https_exempt: HashSet<String>,
    pub content_failures: FailureHistory,
    pub chrome_failures: FailureHistory,
    pub outbox: Vec<Output>,
    pub view_ops: Vec<ViewOp>,
}

pub(crate) fn not_found(what: &str) -> ErrorBody {
    ErrorBody::new(ErrorCode::NotFound, format!("no such {what}"))
}

pub(crate) fn engine_error(e: &EngineError) -> ErrorBody {
    let what = match e {
        EngineError::CreateFailed(_) => "view creation failed",
        EngineError::UnknownView(_) => "unknown view",
        EngineError::EnvironmentFailed(_) => "engine environment failed",
        EngineError::Unsupported(_) => "not supported by the engine",
    };
    ErrorBody::new(ErrorCode::Engine, what)
}

pub(crate) fn storage_error(e: &StorageError) -> ErrorBody {
    match e {
        StorageError::InvalidInput(_) => ErrorBody::new(ErrorCode::Validation, "invalid input"),
        _ => ErrorBody::new(ErrorCode::Storage, "history store failed"),
    }
}

pub(crate) fn view_key(view: ViewId) -> ViewKey {
    ViewKey::EngineView(view.0)
}

impl<E: EngineHost, B: PrefsBackend> Core<E, B> {
    // -----------------------------------------------------------------------------------------
    // Output

    /// Queues `event` for `window` with the window's next sequence number.
    pub fn emit(&mut self, window: WindowId, event: Event) {
        if let Some(w) = self.windows.get_mut(&window) {
            w.seq += 1;
            self.outbox
                .push(Output::Event(EventEnvelope::new(window, w.seq, event)));
        }
    }

    /// Queues `event` for every window.
    pub fn broadcast(&mut self, event: &Event) {
        let windows: Vec<WindowId> = self.windows.keys().copied().collect();
        for w in windows {
            self.emit(w, event.clone());
        }
    }

    pub fn notice(&mut self, window: WindowId, notice: NoticeKind) {
        self.emit(window, Event::NoticeShow(NoticeShow { notice }));
    }

    /// The chrome's view of a tab before a change; pass it to [`Core::publish`] after.
    pub fn info(&self, tab: TabId) -> Option<TabInfo> {
        self.tabs.get(&tab).map(Tab::info)
    }

    /// Emits `tab.updated` with what changed since `before`.
    pub fn publish(&mut self, tab: TabId, before: Option<TabInfo>) {
        let (Some(before), Some(t)) = (before, self.tabs.get(&tab)) else {
            return;
        };
        let update = diff(&before, &t.info());
        let window = t.window;
        if !update.is_empty() {
            self.emit(window, Event::TabUpdated(update));
        }
    }

    /// Runs `f` on a tab and emits what changed.
    pub fn update_tab(&mut self, tab: TabId, f: impl FnOnce(&mut Tab)) {
        let before = self.info(tab);
        if let Some(t) = self.tabs.get_mut(&tab) {
            f(t);
        }
        self.publish(tab, before);
    }

    // -----------------------------------------------------------------------------------------
    // Lookups

    pub fn window(&self, id: WindowId) -> Result<&Window, ErrorBody> {
        self.windows.get(&id).ok_or_else(|| not_found("window"))
    }

    /// The tab `tab` of `window`; NOT_FOUND when either is unknown or they do not match.
    pub fn tab_in(&self, window: WindowId, tab: TabId) -> Result<TabId, ErrorBody> {
        match self.tabs.get(&tab) {
            Some(t) if t.window == window => Ok(tab),
            _ => Err(not_found("tab")),
        }
    }

    pub fn active_tab(&self, window: WindowId) -> Result<TabId, ErrorBody> {
        self.window(window)?
            .active
            .ok_or_else(|| not_found("active tab"))
    }

    pub fn index_of(&self, tab: TabId) -> Option<usize> {
        let t = self.tabs.get(&tab)?;
        self.windows
            .get(&t.window)?
            .tabs
            .iter()
            .position(|x| *x == tab)
    }

    // -----------------------------------------------------------------------------------------
    // Engine preferences

    /// Sends the content languages (the `Accept-Language` order) to the engine.
    pub fn push_languages(&mut self) {
        let tags: Vec<String> = self
            .settings
            .content_languages()
            .iter()
            .map(|l| l.tag().to_owned())
            .collect();
        self.engine.set_content_languages(&tags);
    }

    /// Turns the engine's reputation service on only where the platform has one and the user
    /// has not turned it off (safe-browsing: never implied where unavailable).
    pub fn push_reputation(&mut self) {
        let enabled = self.settings.platform().has_reputation_service()
            && self.settings.get("privacy.reputationChecking") == Some(json!(true));
        self.engine.set_reputation_checking(enabled);
    }

    // -----------------------------------------------------------------------------------------
    // Layout

    pub fn apply_bounds(&mut self, window: WindowId) {
        let Some(w) = self.windows.get(&window) else {
            return;
        };
        if let (Some(i), Some((width, height))) = (w.insets, w.size) {
            let rect = Rect {
                x: i.left,
                y: i.top,
                width: (width - i.left - i.right).max(0.0),
                height: (height - i.top - i.bottom).max(0.0),
            };
            let host = w.host;
            self.engine.set_bounds(host, rect);
        }
    }

    // -----------------------------------------------------------------------------------------
    // History

    /// Writes the buffered visits and title changes (design D6 batching).
    pub fn flush_visits(&mut self) -> Result<(), ErrorBody> {
        let batch = self.visits.take();
        if batch.is_empty() {
            return Ok(());
        }
        if !batch.visits.is_empty() {
            self.history
                .record_visits(&batch.visits)
                .map_err(|e| storage_error(&e))?;
        }
        for (url, title) in &batch.titles {
            self.history
                .update_title(url, title)
                .map_err(|e| storage_error(&e))?;
        }
        self.broadcast(&Event::HistoryChanged(vb_protocol::Empty {}));
        Ok(())
    }

    /// Time-based work: writes the visit buffer when it is due.
    pub fn tick(&mut self) {
        if self.visits.due(self.clock.monotonic_ms()) {
            // A failed write is not retried: the visits are dropped rather than kept growing.
            let _ = self.flush_visits();
        }
    }

    // -----------------------------------------------------------------------------------------
    // Snapshot

    pub fn snapshot(&self, window: WindowId) -> Option<WindowSnapshot> {
        let w = self.windows.get(&window)?;
        let tabs: Vec<&Tab> = w.tabs.iter().filter_map(|t| self.tabs.get(t)).collect();
        let dialogs = tabs
            .iter()
            .filter_map(|t| t.dialogs.front())
            .filter_map(|d| self.dialogs.get(d))
            .filter(|d| d.shown)
            .map(|d| d.show.clone())
            .collect();
        let interstitials = tabs
            .iter()
            .filter_map(|t| match &t.overlay {
                Some(crate::model::Overlay::Interstitial { id, .. }) => self.interstitials.get(id),
                _ => None,
            })
            .map(|i| i.show.clone())
            .collect();
        let external_prompts = tabs
            .iter()
            .filter_map(|t| t.prompt.and_then(|p| self.prompts.get(&p)))
            .map(|p| p.show.clone())
            .collect();
        Some(WindowSnapshot {
            window_id: window,
            tabs: tabs.iter().map(|t| t.info()).collect(),
            active_tab_id: w.active.or_else(|| w.tabs.first().copied())?,
            fullscreen: w.fullscreen.is_some(),
            seq: w.seq,
            dialogs,
            interstitials,
            external_prompts,
        })
    }
}

/// The browser: state, policies, the view registry and the security log, for one profile.
pub struct Browser<E: EngineHost, B: PrefsBackend> {
    views: ViewRegistry,
    sink: Arc<dyn SecuritySink>,
    core: Core<E, B>,
}

impl<E: EngineHost, B: PrefsBackend> fmt::Debug for Browser<E, B> {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("Browser")
            .field("windows", &self.core.windows.len())
            .field("tabs", &self.core.tabs.len())
            .finish_non_exhaustive()
    }
}

impl<E: EngineHost, B: PrefsBackend> Browser<E, B> {
    /// A browser with no windows yet; call [`Browser::start`].
    pub fn new(
        engine: E,
        settings: Settings<B>,
        history: HistoryHandle,
        clock: Box<dyn Clock>,
        sink: Arc<dyn SecuritySink>,
    ) -> Self {
        Browser {
            views: ViewRegistry::new(),
            sink: sink.clone(),
            core: Core {
                engine,
                settings,
                history,
                clock,
                sink,
                windows: BTreeMap::new(),
                tabs: HashMap::new(),
                by_view: HashMap::new(),
                ids: Ids::default(),
                closed: ClosedTabs::default(),
                visits: VisitBuffer::default(),
                suggest: Vec::new(),
                dialogs: HashMap::new(),
                interstitials: HashMap::new(),
                prompts: HashMap::new(),
                data_clears: HashMap::new(),
                cert_bypass: HashSet::new(),
                https_exempt: HashSet::new(),
                content_failures: FailureHistory::default(),
                chrome_failures: FailureHistory::default(),
                outbox: Vec::new(),
                view_ops: Vec::new(),
            },
        }
    }

    /// Sends the language and reputation preferences to the engine, opens the first window (with
    /// the home page when `startup.behavior` is `homePage`) and shows the startup notices in it.
    pub fn start(&mut self, notices: StartupNotices) -> Result<WindowId, ErrorBody> {
        self.core.push_languages();
        self.core.push_reputation();
        let home = self.core.settings.get("startup.behavior") == Some(json!("homePage"));
        let url = if home {
            Some(self.core.home_url())
        } else {
            None
        };
        let window = self.core.open_window(url);
        self.sync();
        let window = window?;
        if notices.settings_reset {
            self.core.notice(window, NoticeKind::SettingsReset);
        }
        if notices.history_reset {
            self.core.notice(window, NoticeKind::HistoryReset);
        }
        Ok(window)
    }

    /// Opens a window with one new-tab page (as `window.new`).
    pub fn open_window(&mut self) -> Result<WindowId, ErrorBody> {
        let w = self.core.open_window(None);
        self.sync();
        w
    }

    /// Registers the chrome view of `window` (by its webview key); it is unregistered when the
    /// window closes.
    pub fn attach_chrome(&mut self, window: WindowId, key: ViewKey) {
        if let Some(w) = self.core.windows.get_mut(&window) {
            w.chrome_views.push(key.clone());
            self.views.register(key, ViewRole::Chrome { window });
        }
    }

    /// Registers an overlay view of `window`; it is unregistered when the window closes.
    pub fn attach_overlay(&mut self, window: WindowId, key: ViewKey) {
        if let Some(w) = self.core.windows.get_mut(&window) {
            w.chrome_views.push(key.clone());
            self.views.register(key, ViewRole::Overlay { window });
        }
    }

    /// The window's size in CSS pixels changed; the content area follows (with the chrome's
    /// insets from `layout.setContentInsets`).
    pub fn set_window_size(&mut self, window: WindowId, width: f64, height: f64) {
        if let Some(w) = self.core.windows.get_mut(&window) {
            w.size = Some((width, height));
            self.core.apply_bounds(window);
        }
    }

    /// Routes a command from the view `source` and processes the engine events it caused.
    pub fn handle(&mut self, source: &ViewKey, input: Input<'_>) -> Response {
        let response = router::route(&self.views, &*self.sink, &mut self.core, source, input);
        self.sync();
        response
    }

    /// Processes queued engine events, finished storage lookups and due timers.
    pub fn pump(&mut self) {
        self.sync();
    }

    /// Blocks until outstanding storage lookups (omnibox suggestions) have answered, then
    /// processes them. For tests and shutdown; the shell uses [`Browser::pump`].
    pub fn wait_io(&mut self) {
        self.core.poll_suggestions(true);
        self.sync();
    }

    /// When [`Browser::pump`] must run next, in the clock's monotonic milliseconds.
    pub fn next_deadline(&self) -> Option<u64> {
        let poll = (!self.core.suggest.is_empty()).then(|| self.core.clock.monotonic_ms() + 5);
        match (self.core.visits.deadline(), poll) {
            (Some(a), Some(b)) => Some(a.min(b)),
            (a, b) => a.or(b),
        }
    }

    /// Takes the queued outputs, in order.
    pub fn take_outputs(&mut self) -> Vec<Output> {
        std::mem::take(&mut self.core.outbox)
    }

    /// Writes buffered visits (browser-shell "exit with pending writes"). Call before shutting
    /// down storage.
    pub fn shutdown(&mut self) -> Result<(), ErrorBody> {
        self.core.suggest.clear();
        self.core.flush_visits()
    }

    /// The full state of a window.
    pub fn snapshot(&self, window: WindowId) -> Option<WindowSnapshot> {
        self.core.snapshot(window)
    }

    /// Open windows, oldest first.
    pub fn windows(&self) -> Vec<WindowId> {
        self.core.windows.keys().copied().collect()
    }

    /// The engine view of a tab.
    pub fn tab_view(&self, tab: TabId) -> Option<ViewId> {
        self.core.tabs.get(&tab).and_then(|t| t.view)
    }

    /// The tab shown by an engine view.
    pub fn view_tab(&self, view: ViewId) -> Option<TabId> {
        self.core.by_view.get(&view).copied()
    }

    /// The engine.
    pub fn engine(&self) -> &E {
        &self.core.engine
    }

    /// The engine, for adapter-specific calls by the shell (and scripting in tests).
    pub fn engine_mut(&mut self) -> &mut E {
        &mut self.core.engine
    }

    /// The view registry (caller contexts).
    pub fn views(&self) -> &ViewRegistry {
        &self.views
    }

    /// The settings.
    pub fn settings(&self) -> &Settings<B> {
        &self.core.settings
    }

    /// Visits waiting to be written.
    pub fn buffered_visits(&self) -> usize {
        self.core.visits.len()
    }

    fn apply_view_ops(&mut self) {
        for op in std::mem::take(&mut self.core.view_ops) {
            match op {
                ViewOp::Register(k, r) => self.views.register(k, r),
                ViewOp::Unregister(k) => {
                    self.views.unregister(&k);
                }
                ViewOp::InternalPage(k, p) => self.views.set_internal_page(&k, p),
                ViewOp::ContentOrigin(k, o) => self.views.set_content_origin(&k, o),
            }
        }
    }

    /// Applies registry changes, drains engine events, polls storage and runs due timers.
    fn sync(&mut self) {
        self.apply_view_ops();
        loop {
            let events = self.core.engine.take_events();
            if events.is_empty() {
                break;
            }
            for e in events {
                self.core.on_engine_event(e);
                self.apply_view_ops();
            }
        }
        self.core.poll_suggestions(false);
        self.core.tick();
        self.apply_view_ops();
    }
}

/// The env a URL policy decision loads in.
pub(crate) fn env_for(page: Option<InternalPage>) -> EnvKind {
    if page.is_some() {
        EnvKind::Chrome
    } else {
        EnvKind::Content
    }
}

//! L2 fixture: the browser core on the simulated engine (`vb-engine-sim`), with real storage in a
//! temporary profile and a manual clock. Results obtained with it are simulated evidence of
//! engine-independent logic; they never verify real-engine behavior (design D4, D12).
//!
//! Every event the core emits passes through [`Fx::collect`], which checks that each window's
//! `seq` increases by exactly one.
#![allow(dead_code)]

use serde_json::{Value, json};
use std::collections::HashMap;
use std::sync::Arc;
use tempfile::TempDir;
use vb_core::router::Input;
use vb_core::settings::{Platform, Settings};
use vb_core::{Browser, ManualClock, Output, ShellRequest, StartupNotices};
use vb_engine::{EngineHost, ViewId};
use vb_engine_sim::{SimEngine, SimPage};
use vb_i18n::Lang;
use vb_protocol::{Event, EventEnvelope, Response, TabId, TabInfo, WindowId, WindowSnapshot};
use vb_security::events::MemorySink;
use vb_security::views::ViewKey;
use vb_storage::{PrefsHandle, Storage, StoragePaths};

/// 2027-01-15 08:00 UTC.
pub const NOW: i64 = 1_800_000_000_000;

pub struct Fx {
    pub b: Browser<SimEngine, PrefsHandle>,
    pub clock: ManualClock,
    pub sink: MemorySink,
    pub storage: Storage,
    pub dir: TempDir,
    /// The first window.
    pub w: WindowId,
    events: Vec<EventEnvelope>,
    shell: Vec<ShellRequest>,
    seqs: HashMap<WindowId, u64>,
    next_id: u32,
    pub platform: Platform,
}

/// How to start the fixture.
#[derive(Clone, Copy)]
pub struct Opts {
    pub platform: Platform,
    pub lang: Lang,
}

impl Default for Opts {
    fn default() -> Self {
        Opts {
            platform: Platform::Linux,
            lang: Lang::Vi,
        }
    }
}

pub fn url(s: &str) -> url::Url {
    url::Url::parse(s).unwrap()
}

impl Fx {
    pub fn new() -> Self {
        Self::with(Opts::default())
    }

    pub fn with(opts: Opts) -> Self {
        Self::start_in(
            tempfile::tempdir().unwrap(),
            opts,
            SimEngine::new(),
            ManualClock::new(NOW),
        )
    }

    fn start_in(dir: TempDir, opts: Opts, engine: SimEngine, clock: ManualClock) -> Self {
        let storage = Storage::open(&StoragePaths::in_profile_dir(dir.path())).unwrap();
        let (settings, _) = Settings::load(
            storage.prefs.clone(),
            opts.platform,
            opts.lang,
            false,
            dir.path(),
        )
        .unwrap();
        let sink = MemorySink::new();
        let b = Browser::new(
            engine,
            settings,
            storage.history.clone(),
            Box::new(clock.clone()),
            Arc::new(sink.clone()),
        );
        let mut fx = Fx {
            b,
            clock,
            sink,
            storage,
            dir,
            w: WindowId(0),
            events: Vec::new(),
            shell: Vec::new(),
            seqs: HashMap::new(),
            next_id: 0,
            platform: opts.platform,
        };
        fx.w = fx.b.start(StartupNotices::default()).unwrap();
        fx.collect();
        fx
    }

    /// Simulates an application restart: writes pending visits, stops storage, and starts a new
    /// browser with a new engine on the same profile.
    pub fn restart(self) -> Fx {
        let Fx {
            mut b,
            storage,
            dir,
            clock,
            platform,
            ..
        } = self;
        b.shutdown().unwrap();
        drop(b);
        storage.shutdown().unwrap();
        clock.advance(60_000);
        Self::start_in(
            dir,
            Opts {
                platform,
                lang: Lang::Vi,
            },
            SimEngine::new(),
            clock,
        )
    }

    /// The chrome view key of a window.
    pub fn chrome(w: WindowId) -> ViewKey {
        ViewKey::Webview(format!("chrome-{w}"))
    }

    /// Takes the core's outputs: attaches chrome views to new windows and checks `seq`.
    pub fn collect(&mut self) {
        for o in self.b.take_outputs() {
            match o {
                Output::Shell(s) => {
                    if let ShellRequest::OpenWindow(w) = s {
                        self.b.attach_chrome(w, Self::chrome(w));
                    }
                    self.shell.push(s);
                }
                Output::Event(e) => {
                    let last = self.seqs.entry(e.window_id).or_insert(0);
                    assert_eq!(e.seq, *last + 1, "seq gap in window {}: {e:?}", e.window_id);
                    *last = e.seq;
                    self.events.push(e);
                }
            }
        }
    }

    /// Sends a command from `source`.
    pub fn send(&mut self, source: &ViewKey, ty: &str, payload: Value) -> Response {
        self.next_id += 1;
        let cmd =
            json!({ "v": 1, "id": format!("c-{}", self.next_id), "type": ty, "payload": payload });
        let r = self.b.handle(source, Input::Value(&cmd));
        self.collect();
        r
    }

    /// Sends a command from the chrome of window `w`.
    pub fn cmd_in(&mut self, w: WindowId, ty: &str, payload: Value) -> Response {
        self.send(&Self::chrome(w), ty, payload)
    }

    /// Sends a command from the first window's chrome.
    pub fn cmd(&mut self, ty: &str, payload: Value) -> Response {
        self.cmd_in(self.w, ty, payload)
    }

    /// Sends a command that must succeed; returns its result.
    pub fn ok(&mut self, ty: &str, payload: Value) -> Value {
        let r = self.cmd(ty, payload);
        assert!(r.ok, "{ty} failed: {:?}", r.error);
        r.result.unwrap_or(Value::Null)
    }

    /// Processes engine events and timers.
    pub fn pump(&mut self) {
        self.b.pump();
        self.collect();
    }

    /// Waits for suggestion lookups and processes them.
    pub fn wait_io(&mut self) {
        self.b.wait_io();
        self.collect();
    }

    /// Takes the events collected so far.
    pub fn events(&mut self) -> Vec<EventEnvelope> {
        std::mem::take(&mut self.events)
    }

    /// Takes the collected events' payloads.
    pub fn payloads(&mut self) -> Vec<Event> {
        self.events().into_iter().map(|e| e.event).collect()
    }

    /// Takes the shell requests collected so far.
    pub fn shell(&mut self) -> Vec<ShellRequest> {
        std::mem::take(&mut self.shell)
    }

    pub fn snapshot_of(&self, w: WindowId) -> WindowSnapshot {
        self.b.snapshot(w).expect("window exists")
    }

    pub fn snapshot(&self) -> WindowSnapshot {
        self.snapshot_of(self.w)
    }

    pub fn tabs(&self) -> Vec<TabInfo> {
        self.snapshot().tabs
    }

    pub fn tab_ids(&self) -> Vec<TabId> {
        self.tabs().iter().map(|t| t.tab_id).collect()
    }

    pub fn active(&self) -> TabId {
        self.snapshot().active_tab_id
    }

    pub fn tab(&self, id: TabId) -> TabInfo {
        self.b
            .windows()
            .into_iter()
            .flat_map(|w| self.snapshot_of(w).tabs)
            .find(|t| t.tab_id == id)
            .unwrap_or_else(|| panic!("no tab {id}"))
    }

    pub fn sim(&mut self) -> &mut SimEngine {
        self.b.engine_mut()
    }

    pub fn view(&self, tab: TabId) -> ViewId {
        self.b.tab_view(tab).expect("tab has a view")
    }

    /// The key of a tab's engine view (for commands from internal pages).
    pub fn view_key(&self, tab: TabId) -> ViewKey {
        ViewKey::EngineView(self.view(tab).0)
    }

    pub fn serve(&mut self, u: &str, page: SimPage) {
        self.sim().serve(u, page);
    }

    /// Submits `text` in the omnibox of `tab`.
    pub fn submit(&mut self, tab: TabId, text: &str) -> Response {
        let w = self.window_of(tab);
        self.cmd_in(
            w,
            "omnibox.submit",
            json!({ "windowId": w.0, "tabId": tab.0, "text": text, "disposition": "currentTab" }),
        )
    }

    /// Submits `text` in the active tab and checks the command succeeded.
    pub fn go(&mut self, text: &str) -> TabId {
        let tab = self.active();
        let r = self.submit(tab, text);
        assert!(r.ok, "{r:?}");
        tab
    }

    /// Creates a tab after the active one (the new tab page, or `u`).
    pub fn new_tab(&mut self, u: Option<&str>) -> TabId {
        let mut p = json!({ "windowId": self.w.0 });
        if let Some(u) = u {
            p["url"] = json!(u);
        }
        let r = self.ok("tab.create", p);
        TabId(r["tabId"].as_u64().unwrap() as u32)
    }

    pub fn tab_ref(&self, tab: TabId) -> Value {
        json!({ "windowId": self.window_of(tab).0, "tabId": tab.0 })
    }

    pub fn window_of(&self, tab: TabId) -> WindowId {
        self.b
            .windows()
            .into_iter()
            .find(|w| self.snapshot_of(*w).tabs.iter().any(|t| t.tab_id == tab))
            .unwrap_or(self.w)
    }

    /// History visits as `(url, title)`, newest first, after letting the visit buffer's flush
    /// timer expire (the clock moves forward by one second).
    pub fn history(&mut self) -> Vec<(String, String)> {
        self.clock.advance(1_000);
        self.pump();
        self.stored_history()
    }

    /// History visits as `(url, title)`, newest first, as currently written to storage.
    pub fn stored_history(&self) -> Vec<(String, String)> {
        self.storage
            .history
            .query(None, None, 500)
            .unwrap()
            .entries
            .into_iter()
            .map(|e| (e.url, e.title))
            .collect()
    }

    /// Sends a command from the settings page (a tab showing it is opened first).
    pub fn settings_page(&mut self) -> ViewKey {
        let tab = self.new_tab(Some("vietbrowser://settings/"));
        self.view_key(tab)
    }

    /// Answers every pending engine request the core left open (none expected) by asserting.
    pub fn assert_no_violations(&mut self) {
        assert!(
            self.sim().violations().is_empty(),
            "{:?}",
            self.sim().violations()
        );
    }

    /// Whether the engine has queued events (the core drains them after every command).
    pub fn engine_idle(&self) -> bool {
        !self.b.engine().has_events()
    }

    /// Calls the engine directly, then lets the core process what happened.
    pub fn engine_do(&mut self, f: impl FnOnce(&mut SimEngine)) {
        f(self.b.engine_mut());
        self.pump();
    }

    /// The tab's view's renderer can take events.
    pub fn take_engine_events(&mut self) -> Vec<vb_engine::EngineEvent> {
        self.b.engine_mut().take_events()
    }
}

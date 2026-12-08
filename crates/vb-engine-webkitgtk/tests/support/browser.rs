//! The browser core (`vb-core`) driving the real adapter in a shell-like window: the L3 rig of
//! behaviour that spans the core and the engine (failure recovery). It plays the shell's part:
//! opens the native window when the core asks, attaches it with a chrome environment, gives the
//! window size and the chrome's insets, and pumps the core while the GTK main loop runs.

use super::child;
use super::harness::{TestChrome, click_widget, eval_in, init_gtk, shell_like_window};
use super::server::Servers;

use serde_json::{Value, json};
use std::sync::Arc;
use std::time::{Duration, Instant};
use vb_core::router::Input;
use vb_core::settings::{Platform, Settings};
use vb_core::{Browser, Output, ShellRequest, StartupNotices, SystemClock};
use vb_engine::{HostId, ViewId};
use vb_engine_webkitgtk::{DataLayout, EngineOptions, WebKitEngine};
use vb_i18n::Lang;
use vb_protocol::{Event, EventEnvelope, LoadState, Response, TabId, TabInfo, WindowId};
use vb_security::events::MemorySink;
use vb_security::views::ViewKey;
use vb_storage::{PrefsHandle, Storage, StoragePaths};
use webkit2gtk::WebViewExt;

/// The core on the real adapter, in one shell-like window.
pub struct CoreRig {
    /// The core.
    pub b: Browser<WebKitEngine, PrefsHandle>,
    /// The local servers.
    pub servers: Servers,
    /// The first window.
    pub w: WindowId,
    /// Its native window.
    pub window: gtk::Window,
    /// Its chrome environment (the chrome web view stands for the chrome UI).
    pub chrome: TestChrome,
    /// Security diagnostics.
    pub sink: MemorySink,
    /// Storage of the profile.
    pub storage: Storage,
    events: Vec<EventEnvelope>,
    shell: Vec<ShellRequest>,
    next_id: u32,
}

impl std::fmt::Debug for CoreRig {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("CoreRig").finish_non_exhaustive()
    }
}

impl CoreRig {
    /// Starts the core on the adapter and opens its first window.
    pub fn start() -> CoreRig {
        init_gtk();
        let servers = Servers::start();
        let layout = DataLayout::from_env().expect("data layout from the XDG variables");
        let sink = MemorySink::new();
        let mut opts = EngineOptions::new(layout.clone(), Arc::new(sink.clone()));
        opts.downloads_dir = child::scratch().join("downloads");
        let engine = WebKitEngine::new(opts).expect("the adapter starts");
        let profile = child::scratch().join("profile");
        std::fs::create_dir_all(&profile).unwrap();
        let storage = Storage::open(&StoragePaths::in_profile_dir(&profile)).expect("storage");
        let (settings, _) = Settings::load(
            storage.prefs.clone(),
            Platform::Linux,
            Lang::Vi,
            false,
            &profile,
        )
        .expect("settings");
        let mut b = Browser::new(
            engine,
            settings,
            storage.history.clone(),
            Box::new(SystemClock::new()),
            Arc::new(sink.clone()),
        );
        let w = b.start(StartupNotices::default()).expect("first window");
        // As the shell: the native window and its chrome view, then the chrome's layout.
        let mut opened = None;
        for o in b.take_outputs() {
            if let Output::Shell(ShellRequest::OpenWindow(id)) = o {
                b.attach_chrome(id, chrome_key(id));
                let chrome = TestChrome::new(&layout);
                let (window, overlay) = shell_like_window(Some(&chrome.view));
                b.engine_mut()
                    .attach_window(HostId(id.0), &overlay, &chrome.view)
                    .expect("attach the window");
                opened = Some((window, chrome));
            }
        }
        let (window, chrome) = opened.expect("the core opened a window");
        let mut rig = CoreRig {
            b,
            servers,
            w,
            window,
            chrome,
            sink,
            storage,
            events: Vec::new(),
            shell: Vec::new(),
            next_id: 0,
        };
        rig.ok(
            "layout.setContentInsets",
            json!({ "windowId": w.0, "top": 48.0, "right": 0.0, "bottom": 0.0, "left": 0.0, "scale": 1.0 }),
        );
        rig.b.set_window_size(w, 1024.0, 768.0);
        // The chrome web view shows a page of the chrome environment, standing for the chrome UI.
        rig.chrome.view.load_uri("vietbrowser://chrome/");
        assert!(
            rig.pump_until(Duration::from_secs(10), |r| {
                !r.chrome.view.is_loading() && r.chrome_responds(Duration::from_secs(1)).is_some()
            }),
            "the chrome page loads"
        );
        rig
    }

    /// Runs a trivial script in the chrome web view; returns how long the answer took, or `None`
    /// when it did not come within `timeout`.
    pub fn chrome_responds(&self, timeout: Duration) -> Option<Duration> {
        let t = Instant::now();
        eval_in(&self.chrome.view, "document.title", None, timeout)
            .ok()
            .flatten()
            .map(|_| t.elapsed())
    }

    fn collect(&mut self) {
        for o in self.b.take_outputs() {
            match o {
                Output::Event(e) => self.events.push(e),
                Output::Shell(s) => self.shell.push(s),
            }
        }
    }

    /// Runs the GTK main loop and the core for `d`.
    pub fn pump_for(&mut self, d: Duration) {
        self.pump_until(d, |_| false);
    }

    /// Runs the GTK main loop and the core until `f` holds (or `timeout`); returns whether it
    /// held.
    pub fn pump_until(
        &mut self,
        timeout: Duration,
        mut f: impl FnMut(&mut CoreRig) -> bool,
    ) -> bool {
        let ctx = glib::MainContext::default();
        let deadline = Instant::now() + timeout;
        loop {
            let mut n = 0;
            while n < 200 && ctx.iteration(false) {
                n += 1;
            }
            self.b.pump();
            self.collect();
            if f(self) {
                return true;
            }
            if Instant::now() >= deadline {
                return false;
            }
            std::thread::sleep(Duration::from_millis(2));
        }
    }

    /// Sends a command from the window's chrome.
    pub fn cmd(&mut self, ty: &str, payload: Value) -> Response {
        self.next_id += 1;
        let cmd =
            json!({ "v": 1, "id": format!("c-{}", self.next_id), "type": ty, "payload": payload });
        let r = self.b.handle(&chrome_key(self.w), Input::Value(&cmd));
        self.collect();
        r
    }

    /// Sends a command that must succeed; returns its result.
    pub fn ok(&mut self, ty: &str, payload: Value) -> Value {
        let r = self.cmd(ty, payload);
        assert!(r.ok, "{ty} failed: {:?}", r.error);
        r.result.unwrap_or(Value::Null)
    }

    /// The window's tabs, in strip order.
    pub fn tabs(&self) -> Vec<TabInfo> {
        self.b.snapshot(self.w).expect("the window").tabs
    }

    /// The active tab.
    pub fn active(&self) -> TabId {
        self.b.snapshot(self.w).expect("the window").active_tab_id
    }

    /// A tab's state.
    pub fn tab(&self, tab: TabId) -> TabInfo {
        self.tabs()
            .into_iter()
            .find(|t| t.tab_id == tab)
            .unwrap_or_else(|| panic!("no tab {tab}"))
    }

    /// A tab's engine view.
    pub fn view(&self, tab: TabId) -> Option<ViewId> {
        self.b.tab_view(tab)
    }

    /// A tab's WebKit view.
    pub fn web(&self, tab: TabId) -> Option<webkit2gtk::WebView> {
        self.view(tab).and_then(|v| self.b.engine().web_view(v))
    }

    /// Runs `script` in a tab's page.
    pub fn eval(
        &self,
        tab: TabId,
        script: &str,
        timeout: Duration,
    ) -> Result<Option<String>, String> {
        let web = self.web(tab).ok_or("the tab has no view")?;
        eval_in(&web, script, None, timeout)
    }

    /// Whether a tab shows `url` with nothing loading.
    pub fn shows(&self, tab: TabId, url: &str) -> bool {
        let t = self.tab(tab);
        t.url == url && t.load == LoadState::Idle
    }

    /// Submits `url` in the omnibox of `tab` and waits until the tab shows it.
    pub fn submit(&mut self, tab: TabId, url: &str) {
        self.ok(
            "omnibox.submit",
            json!({ "windowId": self.w.0, "tabId": tab.0, "text": url, "disposition": "currentTab" }),
        );
        let url = url.to_string();
        assert!(
            self.pump_until(Duration::from_secs(15), |r| r.shows(tab, &url)),
            "tab {tab} did not load {url}: {:?}",
            self.tab(tab)
        );
    }

    /// Opens `url` in a new tab and waits until it shows it.
    pub fn open(&mut self, url: &str) -> TabId {
        let r = self.ok("tab.create", json!({ "windowId": self.w.0, "url": url }));
        let tab = TabId(r["tabId"].as_u64().expect("tabId") as u32);
        let url = url.to_string();
        assert!(
            self.pump_until(Duration::from_secs(15), |r| r.shows(tab, &url)),
            "new tab {tab} did not load {url}: {:?}",
            self.tab(tab)
        );
        tab
    }

    /// Activates a tab.
    pub fn activate(&mut self, tab: TabId) -> Response {
        self.cmd(
            "tab.activate",
            json!({ "windowId": self.w.0, "tabId": tab.0 }),
        )
    }

    /// Reloads a tab as the reload action of its failure page does.
    pub fn reload(&mut self, tab: TabId) -> Response {
        self.cmd(
            "nav.reload",
            json!({ "windowId": self.w.0, "tabId": tab.0, "bypassCache": false }),
        )
    }

    /// Installs a transparent full-viewport element in a tab's page whose click runs `handler`
    /// (script body) once, then clicks it with a real button event: a user gesture.
    pub fn gesture(&mut self, tab: TabId, handler: &str) -> Result<(), String> {
        let js = format!(
            "(function () {{\
               var d = document.createElement('div');\
               d.style.cssText = 'position:fixed;left:0;top:0;width:100vw;height:100vh;z-index:2147483647;background:transparent';\
               d.addEventListener('click', function (ev) {{ d.remove(); {handler} }});\
               document.documentElement.appendChild(d);\
               return 'ready';\
             }})()"
        );
        self.eval(tab, &js, Duration::from_secs(5))?;
        self.pump_for(Duration::from_millis(50));
        let web = self.web(tab).ok_or("the tab has no view")?;
        click_widget(&web)
    }

    /// Takes the shell requests the core made since the first window opened.
    pub fn take_shell_requests(&mut self) -> Vec<ShellRequest> {
        std::mem::take(&mut self.shell)
    }

    /// Takes the events the core emitted so far.
    pub fn take_events(&mut self) -> Vec<Event> {
        std::mem::take(&mut self.events)
            .into_iter()
            .map(|e| e.event)
            .collect()
    }
}

/// The chrome view key of window `w` (as the shell labels its chrome webview).
pub fn chrome_key(w: WindowId) -> ViewKey {
    ViewKey::Webview(format!("chrome-{w}"))
}

//! The GTK harness of the L3 tests: a plain GTK window built like the shell's (a `gtk::Overlay`
//! whose main child stands where the chrome web view is), the adapter attached to it, the local
//! servers, and the conformance [`Harness`] on top.
//!
//! Page actions run script in the page's main world with `webkit_web_view_evaluate_javascript`.
//! Actions that need a user gesture put a transparent full-viewport element over the page whose
//! click handler does the action, then click it with a native button event
//! (`gdk_test_simulate_button`), as a user would. Script that must run *without* a gesture is
//! started from a timer longer than WebKit's one-second gesture propagation. Keys are native key
//! events (`gdk_test_simulate_key`).

use super::child;
use super::server::{Servers, js_string, percent_encode};
use super::xinput;

use gtk::prelude::*;
use javascriptcore::ValueExt;
use std::cell::RefCell;
use std::collections::HashMap;
use std::rc::Rc;
use std::sync::Arc;
use std::time::{Duration, Instant};
use vb_engine::conformance::{Harness, PageAction, Pumped, TestPage};
use vb_engine::{
    CertErrorKind, EngineEvent, EngineHost, EnvKind, Frame, HostId, KeyPress, NavOutcome,
    PermissionKind, Rect, Url, ViewId,
};
use vb_engine_webkitgtk::{ChromeEnvironment, DataLayout, EngineOptions, WebKitEngine};
use vb_security::events::MemorySink;
use webkit2gtk::{URISchemeRequestExt, UserContentManagerExt, WebContextExt, WebViewExt};

/// The window's host id.
pub const HOST: HostId = HostId(1);
/// The content rectangle the tests give the adapter.
pub const BOUNDS: Rect = Rect {
    x: 0.0,
    y: 48.0,
    width: 1024.0,
    height: 720.0,
};

/// Initialises GTK on this thread (once per child process).
pub fn init_gtk() {
    if !gtk::is_initialized() {
        gtk::init().expect("GTK initialises (is DISPLAY set?)");
    }
}

/// Iterates the GTK main loop for `d` without draining engine events.
pub fn spin(d: Duration) {
    let ctx = glib::MainContext::default();
    let deadline = Instant::now() + d;
    loop {
        let mut n = 0;
        while n < 200 && ctx.iteration(false) {
            n += 1;
        }
        if Instant::now() >= deadline {
            break;
        }
        std::thread::sleep(Duration::from_millis(2));
    }
}

/// Iterates the GTK main loop until `f` holds or `timeout` passes; returns whether it held.
pub fn spin_until(timeout: Duration, mut f: impl FnMut() -> bool) -> bool {
    let ctx = glib::MainContext::default();
    let deadline = Instant::now() + timeout;
    loop {
        if f() {
            return true;
        }
        if Instant::now() >= deadline {
            return false;
        }
        let mut n = 0;
        while n < 200 && ctx.iteration(false) {
            n += 1;
        }
        std::thread::sleep(Duration::from_millis(2));
    }
}

/// A window shaped like the shell's: a toplevel with a `gtk::Overlay` whose main child stands in
/// for the chrome web view.
pub fn shell_like_window() -> (gtk::Window, gtk::Overlay) {
    let window = gtk::Window::new(gtk::WindowType::Toplevel);
    window.set_default_size(1024, 768);
    let overlay = gtk::Overlay::new();
    let chrome = gtk::Label::new(Some("chrome"));
    overlay.add(&chrome);
    window.add(&overlay);
    window.move_(0, 0);
    window.show_all();
    // Without a window manager this gives the window the X input focus (XSetInputFocus), as a
    // user's click on it would.
    window.present();
    (window, overlay)
}

/// A chrome environment for tests: its own context and data directories, the internal scheme
/// registered (requests counted), and a script message handler on each chrome view's user
/// content manager (messages counted).
#[derive(Clone)]
pub struct TestChrome {
    /// The chrome context.
    pub context: webkit2gtk::WebContext,
    /// Internal-scheme requests seen.
    pub scheme_requests: Rc<RefCell<Vec<String>>>,
    /// Script messages received on `vbInternal`.
    pub messages: Rc<RefCell<Vec<String>>>,
}

impl std::fmt::Debug for TestChrome {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("TestChrome").finish_non_exhaustive()
    }
}

/// The internal page the test chrome scheme serves.
pub const INTERNAL_PAGE: &str = "<!doctype html><html><head><meta charset=\"utf-8\"><title>Trang nội bộ</title></head><body>internal</body></html>";

impl TestChrome {
    /// Builds the chrome environment in the layout's chrome directories.
    pub fn new(layout: &DataLayout) -> (TestChrome, ChromeEnvironment) {
        let data = webkit2gtk::WebsiteDataManager::builder()
            .base_data_directory(layout.chrome_data.to_string_lossy().as_ref())
            .base_cache_directory(layout.chrome_cache.to_string_lossy().as_ref())
            .build();
        let context = webkit2gtk::WebContext::builder()
            .website_data_manager(&data)
            .build();
        context.set_sandbox_enabled(true);
        let scheme_requests = Rc::new(RefCell::new(Vec::new()));
        let seen = scheme_requests.clone();
        context.register_uri_scheme("vietbrowser", move |req| {
            seen.borrow_mut()
                .push(req.uri().map(|u| u.to_string()).unwrap_or_default());
            let bytes = glib::Bytes::from_static(INTERNAL_PAGE.as_bytes());
            let stream = gio::MemoryInputStream::from_bytes(&bytes);
            req.finish(&stream, INTERNAL_PAGE.len() as i64, Some("text/html"));
        });
        if let Some(sec) = context.security_manager() {
            use webkit2gtk::SecurityManagerExt;
            sec.register_uri_scheme_as_secure("vietbrowser");
            sec.register_uri_scheme_as_cors_enabled("vietbrowser");
        }
        let messages = Rc::new(RefCell::new(Vec::new()));
        let got = messages.clone();
        let ucm = move || {
            let m = webkit2gtk::UserContentManager::new();
            let got = got.clone();
            m.connect_script_message_received(Some("vbInternal"), move |_, v| {
                got.borrow_mut().push(
                    v.js_value()
                        .map(|j| j.to_str().to_string())
                        .unwrap_or_default(),
                );
            });
            m.register_script_message_handler("vbInternal");
            m
        };
        let env = ChromeEnvironment {
            context: context.clone(),
            user_content_manager: Box::new(ucm),
        };
        (
            TestChrome {
                context,
                scheme_requests,
                messages,
            },
            env,
        )
    }
}

/// The L3 harness: the adapter in a shell-like window, with the local servers.
pub struct GtkHarness {
    /// The adapter.
    pub engine: WebKitEngine,
    /// The local servers.
    pub servers: Servers,
    /// The window.
    pub window: gtk::Window,
    /// Its overlay (the shell's container).
    pub overlay: gtk::Overlay,
    /// Security diagnostics.
    pub sink: MemorySink,
    /// The test chrome environment, when built with one.
    pub chrome: Option<TestChrome>,
    /// The data layout.
    pub layout: DataLayout,
    urls: HashMap<ViewId, Url>,
}

impl std::fmt::Debug for GtkHarness {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("GtkHarness").finish_non_exhaustive()
    }
}

impl GtkHarness {
    /// The adapter with default options, no chrome environment.
    pub fn new() -> GtkHarness {
        Self::build(false, |_| {})
    }

    /// The adapter with a test chrome environment.
    pub fn with_chrome() -> GtkHarness {
        Self::build(true, |_| {})
    }

    /// The adapter with options adjusted by `f`.
    pub fn build(chrome: bool, f: impl FnOnce(&mut EngineOptions)) -> GtkHarness {
        init_gtk();
        let servers = Servers::start();
        let layout = DataLayout::from_env().expect("data layout from the XDG variables");
        let sink = MemorySink::new();
        let mut opts = EngineOptions::new(layout.clone(), Arc::new(sink.clone()));
        opts.downloads_dir = child::scratch().join("downloads");
        let mut test_chrome = None;
        if chrome {
            let (tc, env) = TestChrome::new(&layout);
            opts.chrome = Some(env);
            test_chrome = Some(tc);
        }
        f(&mut opts);
        let mut engine = WebKitEngine::new(opts).expect("the adapter starts");
        let (window, overlay) = shell_like_window();
        engine.attach_host(HOST, &overlay);
        engine.set_bounds(HOST, BOUNDS);
        spin(Duration::from_millis(100));
        GtkHarness {
            engine,
            servers,
            window,
            overlay,
            sink,
            chrome: test_chrome,
            layout,
            urls: HashMap::new(),
        }
    }

    /// A visible content view.
    pub fn content_view(&mut self) -> ViewId {
        let view = self
            .engine
            .create_view(vb_engine::CreateView {
                env: EnvKind::Content,
                host: HOST,
                popup_for: None,
            })
            .expect("create a content view");
        self.engine.set_visible(view, true);
        view
    }

    /// Navigates `view`, allows every navigation start, and waits for the main-frame completion.
    pub fn load(&mut self, view: ViewId, url: &str) -> Vec<EngineEvent> {
        let url = Url::parse(url).expect("test URL");
        self.engine.navigate(view, &url).expect("navigate");
        self.wait_allowing(view, Duration::from_secs(15))
    }

    /// Loads `url` and asserts it succeeded.
    pub fn load_ok(&mut self, view: ViewId, url: &str) -> Vec<EngineEvent> {
        let events = self.load(view, url);
        assert!(
            outcome(&events, view) == Some(NavOutcome::Succeeded),
            "loading {url} did not succeed: {events:?}"
        );
        events
    }

    /// Pumps, allowing every navigation start, until `view` completes a navigation.
    pub fn wait_allowing(&mut self, view: ViewId, timeout: Duration) -> Vec<EngineEvent> {
        let deadline = Instant::now() + timeout;
        let mut all = Vec::new();
        loop {
            let left = deadline.saturating_duration_since(Instant::now());
            let pumped = self.pump_until(left, &mut |e| {
                matches!(e, EngineEvent::NavigationStarting { .. })
                    || matches!(e, EngineEvent::NavigationCompleted { view: v, .. } if *v == view)
            });
            let mut done = false;
            for e in pumped.events {
                if let EngineEvent::NavigationStarting { view: v, nav, .. } = &e {
                    self.engine
                        .decide_navigation(*v, *nav, vb_engine::NavDecision::Allow);
                }
                done |=
                    matches!(&e, EngineEvent::NavigationCompleted { view: v, .. } if *v == view);
                all.push(e);
            }
            if done || !pumped.satisfied {
                return all;
            }
        }
    }

    /// Pumps for `d` and returns what came.
    pub fn pump_for(&mut self, d: Duration) -> Vec<EngineEvent> {
        self.pump_until(d, &mut |_| false).events
    }

    /// Pumps until an event satisfies `f` (or `timeout`), returning everything seen.
    pub fn wait_for(
        &mut self,
        timeout: Duration,
        f: impl Fn(&EngineEvent) -> bool,
    ) -> (Vec<EngineEvent>, bool) {
        let p = self.pump_until(timeout, &mut |e| f(e));
        (p.events, p.satisfied)
    }

    /// Runs `script` in `view`'s main world and returns its value as text (`None` for null or
    /// undefined).
    pub fn eval(&mut self, view: ViewId, script: &str) -> Result<Option<String>, String> {
        self.eval_timeout(view, script, Duration::from_secs(5))
    }

    /// [`Self::eval`] with a timeout.
    pub fn eval_timeout(
        &mut self,
        view: ViewId,
        script: &str,
        timeout: Duration,
    ) -> Result<Option<String>, String> {
        let web = self.engine.web_view(view).ok_or("unknown view")?;
        eval_in(&web, script, None, timeout)
    }

    /// Clicks the middle of `view` with a native button event.
    pub fn native_click(&mut self, view: ViewId) -> Result<(), String> {
        let web = self.engine.web_view(view).ok_or("unknown view")?;
        click_widget(&web)
    }

    /// Installs a transparent full-viewport element in `view` whose click runs `handler` (script
    /// body) once, then clicks it natively.
    pub fn gesture(&mut self, view: ViewId, handler: &str) -> Result<(), String> {
        let js = format!(
            "(function () {{\
               var d = document.createElement('div');\
               d.style.cssText = 'position:fixed;left:0;top:0;width:100vw;height:100vh;z-index:2147483647;background:transparent';\
               d.addEventListener('click', function (ev) {{ d.remove(); {handler} }});\
               document.documentElement.appendChild(d);\
               return 'ready';\
             }})()"
        );
        self.eval(view, &js)?;
        spin(Duration::from_millis(50));
        self.native_click(view)
    }

    /// Runs `body` (script) in `view` from a timer, outside any user gesture.
    pub fn without_gesture(&mut self, view: ViewId, body: &str) -> Result<(), String> {
        let js = format!("setTimeout(function () {{ {body} }}, 1100); 'scheduled'");
        self.eval(view, &js)?;
        spin(Duration::from_millis(1300));
        Ok(())
    }

    /// Presses a key natively in `view`'s window.
    pub fn key(&mut self, view: ViewId, key: KeyPress) -> Result<(), String> {
        let web = self.engine.web_view(view).ok_or("unknown view")?;
        press_on(&web, key)
    }

    /// The process id of `view`'s web process, found by making the page busy for a moment and
    /// seeing which of this process's web processes used the CPU.
    pub fn web_process_of(&mut self, view: ViewId) -> Result<i32, String> {
        let before = web_process_cpu();
        self.eval_timeout(
            view,
            "(function () { var t = Date.now(); while (Date.now() - t < 700) {} return 'done'; })()",
            Duration::from_secs(10),
        )?;
        let after = web_process_cpu();
        let best = after
            .iter()
            .map(|(pid, t)| (*pid, t - before.get(pid).copied().unwrap_or(0)))
            .max_by_key(|(_, d)| *d);
        match best {
            Some((pid, d)) if d >= 30 => Ok(pid),
            other => Err(format!(
                "no web process used the CPU ({other:?}; before {before:?}, after {after:?})"
            )),
        }
    }

    /// Every web process of this process.
    pub fn web_processes(&self) -> Vec<i32> {
        web_process_cpu().into_keys().collect()
    }

    /// The URL `view` last committed in its main frame.
    pub fn committed_url(&self, view: ViewId) -> Option<&Url> {
        self.urls.get(&view)
    }

    fn observe(&mut self, e: &EngineEvent) {
        if let EngineEvent::NavigationCommitted {
            view,
            url,
            frame: Frame::Main,
            ..
        } = e
        {
            self.urls.insert(*view, url.clone());
        }
    }

    /// The before-unload page needs a user activation before WebKit shows its confirmation.
    fn activate(&mut self, view: ViewId) {
        for _ in 0..3 {
            if self.native_click(view).is_err() {
                return;
            }
            let ok = spin_until(Duration::from_secs(2), || {
                self.engine.web_view(view).is_some_and(|w| {
                    eval_in(
                        &w,
                        "window.vbState && window.vbState.activated",
                        None,
                        Duration::from_millis(500),
                    )
                    .ok()
                    .flatten()
                    .as_deref()
                        == Some("1")
                })
            });
            if ok {
                return;
            }
        }
    }
}

impl Default for GtkHarness {
    fn default() -> Self {
        Self::new()
    }
}

/// The main-frame outcome of the last completion of `view` in `events`.
pub fn outcome(events: &[EngineEvent], view: ViewId) -> Option<NavOutcome> {
    events.iter().rev().find_map(|e| match e {
        EngineEvent::NavigationCompleted {
            view: v, outcome, ..
        } if *v == view => Some(*outcome),
        _ => None,
    })
}

/// Runs `script` in `web` (main world, or `world`) and waits for its value.
pub fn eval_in(
    web: &webkit2gtk::WebView,
    script: &str,
    world: Option<&str>,
    timeout: Duration,
) -> Result<Option<String>, String> {
    type Slot = Rc<RefCell<Option<Result<Option<String>, String>>>>;
    let slot: Slot = Rc::new(RefCell::new(None));
    let s = slot.clone();
    web.evaluate_javascript(script, world, None, gio::Cancellable::NONE, move |r| {
        let v = r
            .map(|v| {
                if v.is_null() || v.is_undefined() {
                    None
                } else {
                    Some(v.to_str().to_string())
                }
            })
            .map_err(|e| e.to_string());
        *s.borrow_mut() = Some(v);
    });
    if !spin_until(timeout, || slot.borrow().is_some()) {
        return Err("script timed out".into());
    }
    slot.borrow_mut().take().unwrap_or(Err("no result".into()))
}

/// Clicks the middle of `widget` with real (XTest) button 1 press and release events.
pub fn click_widget(widget: &impl IsA<gtk::Widget>) -> Result<(), String> {
    let (x, y) = xinput::center_of(widget.as_ref())?;
    xinput::move_to(x, y)?;
    spin(Duration::from_millis(40));
    xinput::button(true)?;
    spin(Duration::from_millis(40));
    xinput::button(false)?;
    spin(Duration::from_millis(150));
    Ok(())
}

/// Presses and releases `key` with real (XTest) key events while the pointer is over `widget`
/// (its window has the X input focus).
pub fn press_on(widget: &impl IsA<gtk::Widget>, key: KeyPress) -> Result<(), String> {
    let keyval = vb_engine_webkitgtk::policy::keyval_of(key.key)
        .ok_or_else(|| format!("no keyval for {:?}", key.key))?;
    let (x, y) = xinput::center_of(widget.as_ref())?;
    xinput::move_to(x, y)?;
    spin(Duration::from_millis(20));
    let mods: Vec<u32> = [
        (key.ctrl, xinput::CONTROL_L),
        (key.shift, xinput::SHIFT_L),
        (key.alt, xinput::ALT_L),
    ]
    .into_iter()
    .filter_map(|(on, k)| on.then_some(k))
    .collect();
    for m in &mods {
        xinput::key(*m, true)?;
    }
    let r = xinput::key(keyval, true).and_then(|()| {
        spin(Duration::from_millis(30));
        xinput::key(keyval, false)
    });
    for m in mods.iter().rev() {
        let _ = xinput::key(*m, false);
    }
    spin(Duration::from_millis(100));
    r
}

/// CPU ticks (user + system) of every `WebKitWebProcess` descended from this process.
pub fn web_process_cpu() -> HashMap<i32, u64> {
    let me = std::process::id() as i32;
    let procs = all_procs();
    let parent: HashMap<i32, i32> = procs.iter().map(|p| (p.0, p.1)).collect();
    let descends = |mut pid: i32| {
        for _ in 0..32 {
            match parent.get(&pid) {
                Some(&pp) if pp == me => return true,
                Some(&pp) if pp > 1 => pid = pp,
                _ => return false,
            }
        }
        false
    };
    procs
        .iter()
        .filter(|p| p.2 == "WebKitWebProces" && descends(p.0))
        .map(|p| (p.0, p.3))
        .collect()
}

/// `(pid, ppid, comm, cpu ticks)` of every process.
pub fn all_procs() -> Vec<(i32, i32, String, u64)> {
    let mut out = Vec::new();
    let Ok(dir) = std::fs::read_dir("/proc") else {
        return out;
    };
    for e in dir.flatten() {
        let Ok(pid) = e.file_name().to_string_lossy().parse::<i32>() else {
            continue;
        };
        let Ok(stat) = std::fs::read_to_string(format!("/proc/{pid}/stat")) else {
            continue;
        };
        let (Some(open), Some(close)) = (stat.find('('), stat.rfind(')')) else {
            continue;
        };
        let comm = stat[open + 1..close].to_string();
        let rest: Vec<&str> = stat[close + 2..].split_whitespace().collect();
        // rest[0] = state, rest[1] = ppid, rest[11] = utime, rest[12] = stime.
        if rest.len() < 13 || rest[0] == "Z" || rest[0] == "X" {
            continue;
        }
        let ppid = rest[1].parse().unwrap_or(0);
        let ticks = rest[11].parse::<u64>().unwrap_or(0) + rest[12].parse::<u64>().unwrap_or(0);
        out.push((pid, ppid, comm, ticks));
    }
    out
}

/// Sends `signal` to `pid`.
pub fn kill(pid: i32, signal: i32) -> Result<(), String> {
    // SAFETY: libc FFI; kill(2) with a process id read from /proc and a valid signal number.
    let r = unsafe { libc::kill(pid, signal) };
    if r == 0 {
        Ok(())
    } else {
        Err(format!(
            "kill({pid}, {signal}): {}",
            std::io::Error::last_os_error()
        ))
    }
}

impl Harness for GtkHarness {
    type Engine = WebKitEngine;

    fn engine(&mut self) -> &mut WebKitEngine {
        &mut self.engine
    }

    fn host(&self) -> HostId {
        HOST
    }

    fn url(&mut self, page: TestPage) -> Url {
        let s = &self.servers;
        let text = match page {
            TestPage::Titled(t) => {
                s.https_url("vb-a.test", &format!("/titled/{}", percent_encode(t)))
            }
            TestPage::Untitled => s.https_url("vb-a.test", "/untitled"),
            TestPage::UnresolvableHost => "http://nonexistent.invalid/".into(),
            TestPage::RefusedConnection => format!("http://127.0.0.1:{}/", s.closed),
            TestPage::Slow => s.https_url("vb-a.test", "/slow"),
            TestPage::BeforeUnload => s.https_url("vb-a.test", "/before-unload"),
            TestPage::CertificateError(CertErrorKind::HostnameMismatch) => {
                s.https_url("vb-wrong.test", "/titled/wrong")
            }
            TestPage::CertificateError(_) => {
                format!("https://vb-bad.test:{}/titled/bad", s.bad)
            }
            TestPage::ValidHttps => s.https_url("vb-a.test", "/titled/valid"),
            TestPage::MixedContent => s.https_url("vb-a.test", "/mixed"),
            TestPage::SubresourceCertificateError => s.https_url("vb-a.test", "/subresource-error"),
            TestPage::EchoAcceptLanguage => s.https_url("vb-a.test", "/echo-lang"),
            TestPage::KeyRecorder => s.https_url("vb-a.test", "/keys"),
        };
        Url::parse(&text).expect("test URL")
    }

    fn pump_until(
        &mut self,
        timeout: Duration,
        done: &mut dyn FnMut(&EngineEvent) -> bool,
    ) -> Pumped {
        let ctx = glib::MainContext::default();
        let deadline = Instant::now() + timeout;
        let mut events = Vec::new();
        let mut satisfied = false;
        let mut activate = Vec::new();
        loop {
            let mut n = 0;
            while n < 200 && ctx.iteration(false) {
                n += 1;
            }
            for e in self.engine.take_events() {
                self.observe(&e);
                if let EngineEvent::NavigationCompleted {
                    view,
                    outcome: NavOutcome::Succeeded,
                    ..
                } = &e
                    && self
                        .urls
                        .get(view)
                        .is_some_and(|u| u.path() == "/before-unload")
                {
                    activate.push(*view);
                }
                if !satisfied && done(&e) {
                    satisfied = true;
                }
                events.push(e);
            }
            if satisfied || Instant::now() >= deadline {
                break;
            }
            std::thread::sleep(Duration::from_millis(3));
        }
        for view in activate {
            self.activate(view);
        }
        Pumped { events, satisfied }
    }

    fn page_action(&mut self, view: ViewId, action: PageAction) -> Result<(), String> {
        match action {
            PageAction::ClickLink { url, new_window } => {
                let js = format!(
                    "(function () {{\
                       var a = document.createElement('a');\
                       a.href = {href}; {target}\
                       a.style.cssText = 'display:block;position:fixed;left:0;top:0;width:100vw;height:100vh;z-index:2147483647';\
                       a.addEventListener('click', function () {{ setTimeout(function () {{ a.remove(); }}, 0); }});\
                       document.documentElement.appendChild(a);\
                       return 'ready';\
                     }})()",
                    href = js_string(url.as_str()),
                    // `target=_blank` implies `noopener` (HTML); the test page asks for the
                    // opener explicitly, as a page that talks to its popup does.
                    target = if new_window {
                        "a.target = '_blank'; a.rel = 'opener';"
                    } else {
                        ""
                    },
                );
                self.eval(view, &js)?;
                spin(Duration::from_millis(50));
                self.native_click(view)
            }
            PageAction::OpenWindow { url, user_gesture } => {
                let body = format!(
                    "var w = window.open({}); vbSet('popup', w ? 'opened' : 'blocked');",
                    js_string(url.as_str())
                );
                if user_gesture {
                    self.gesture(view, &body)
                } else {
                    self.without_gesture(view, &body)
                }
            }
            PageAction::RequestPermission(kind) => {
                let key = js_string(&vb_engine::conformance::state_permission(kind));
                let body = match kind {
                    PermissionKind::Geolocation => format!(
                        "navigator.geolocation.getCurrentPosition(\
                           function () {{ vbSet({key}, 'granted'); }},\
                           function (e) {{ vbSet({key}, e.code === 1 ? 'denied' : 'error:' + e.code); }});"
                    ),
                    PermissionKind::Notifications => format!(
                        "Notification.requestPermission().then(function (r) {{\
                           vbSet({key}, r === 'default' ? 'prompt' : r); }});"
                    ),
                    PermissionKind::Camera | PermissionKind::Microphone => format!(
                        "navigator.mediaDevices.getUserMedia({{ {media}: true }}).then(\
                           function () {{ vbSet({key}, 'granted'); }},\
                           function (e) {{ vbSet({key}, e.name === 'NotAllowedError' ? 'denied' : 'error:' + e.name); }});",
                        media = if kind == PermissionKind::Camera { "video" } else { "audio" }
                    ),
                    PermissionKind::ClipboardRead => format!(
                        "navigator.clipboard.readText().then(\
                           function () {{ vbSet({key}, 'granted'); }},\
                           function (e) {{ vbSet({key}, e.name === 'NotAllowedError' ? 'denied' : 'error:' + e.name); }});"
                    ),
                    other => return Err(format!("no page script for {other:?}")),
                };
                self.gesture(view, &body)
            }
            PageAction::Alert(m) => self
                .eval(
                    view,
                    &format!("setTimeout(function () {{ alert({}); }}, 0); 'ok'", js_string(&m)),
                )
                .map(drop),
            PageAction::Confirm(m) => self
                .eval(
                    view,
                    &format!(
                        "setTimeout(function () {{ vbSet('dialog.result', confirm({})); }}, 0); 'ok'",
                        js_string(&m)
                    ),
                )
                .map(drop),
            PageAction::Prompt {
                message,
                default_text,
            } => self
                .eval(
                    view,
                    &format!(
                        "setTimeout(function () {{ vbSet('dialog.result', prompt({}, {})); }}, 0); 'ok'",
                        js_string(&message),
                        js_string(&default_text)
                    ),
                )
                .map(drop),
            PageAction::SetTitle(t) => self
                .eval(view, &format!("document.title = {}; 'ok'", js_string(&t)))
                .map(drop),
            PageAction::PushState(p) => self
                .eval(
                    view,
                    &format!("history.pushState({{}}, '', {}); 'ok'", js_string(&p)),
                )
                .map(drop),
            PageAction::PostMessageToOpener(m) => self
                .eval(
                    view,
                    &format!("window.opener.postMessage({}, '*'); 'ok'", js_string(&m)),
                )
                .map(drop),
            PageAction::NavigateTo { uri, user_gesture } => {
                let body = format!("location.href = {};", js_string(&uri));
                if user_gesture {
                    self.gesture(view, &body)
                } else {
                    self.without_gesture(view, &body)
                }
            }
            PageAction::BusyLoop => {
                self.eval(
                    view,
                    "setTimeout(function () { var x = 0; for (;;) { x++; } }, 50); 'ok'",
                )?;
                spin(Duration::from_millis(300));
                // Finding A2: WebKit notices a hung web process only when input waits on it.
                let web = self.engine.web_view(view).ok_or("unknown view")?;
                web.grab_focus();
                press_on(&web, KeyPress::plain(vb_engine::Key::Char('a')))
            }
        }
    }

    fn page_state(&mut self, view: ViewId, key: &str) -> Option<String> {
        let js = format!(
            "(function () {{ var s = window.vbState || {{}}; var v = s[{}]; return v === undefined ? null : String(v); }})()",
            js_string(key)
        );
        self.eval_timeout(view, &js, Duration::from_millis(1500))
            .ok()
            .flatten()
    }

    fn crash_renderer(&mut self, view: ViewId) -> Result<(), String> {
        let pid = self.web_process_of(view)?;
        kill(pid, libc::SIGKILL)
    }

    fn fail_environment(&mut self, env: EnvKind) -> Result<(), String> {
        if env != EnvKind::Content {
            return Err("only the content environment is made to fail".into());
        }
        let pid = self
            .engine
            .content_network_process()
            .ok_or("no content network process")?;
        kill(pid, libc::SIGKILL)
    }

    fn has_focus(&mut self, view: ViewId) -> bool {
        spin(Duration::from_millis(50));
        self.engine.web_view(view).is_some_and(|w| w.is_focus())
    }

    fn press_key(&mut self, view: ViewId, key: KeyPress) -> Result<(), String> {
        self.key(view, key)
    }
}

/// Settings of a view (tests of the hardened configuration).
pub fn settings_of(web: &webkit2gtk::WebView) -> webkit2gtk::Settings {
    WebViewExt::settings(web).expect("view settings")
}

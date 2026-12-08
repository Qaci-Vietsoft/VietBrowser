//! The Linux application shell (design D1, D2, D6): Tauri 2 on GTK 3 and WebKitGTK.
//!
//! Everything runs on one thread, the GTK main thread, which is the browser thread of design D6:
//! the core ([`vb_core::Browser`]), the engine adapter, Tauri's command handlers (the IPC command
//! [`ipc::vb_dispatch`] is synchronous, so Tauri runs it on the main thread) and the internal-scheme
//! handler. The only other threads are the storage IO actor and, in the `e2e` build, the test
//! channel's socket readers (which hand every request to the main thread).
//!
//! The shell state lives in a thread-local and is borrowed only briefly, never across a call that
//! can run the GTK main loop or create a window. Work that must happen outside a borrow (emitting
//! Tauri events, creating and destroying native windows, restarting) is queued as [`Work`] and run
//! by [`pump`] after the borrow ends. The engine adapter never calls the core: it queues engine
//! events and channel messages and calls its waker, which schedules [`pump`] from an idle source.
//!
//! Window lifecycle: the core asks for a native window ([`ShellRequest::OpenWindow`]) after it
//! has created the window's first views; the shell creates the chrome window ([`window::open`]),
//! inserts a `GtkOverlay` around the chrome webview, registers the internal scheme on the chrome
//! context, and only then attaches the window to the core (chrome caller context, label
//! `chrome-<windowId>`) and to the adapter ([`engine::ShellEngine::attach_window`]).

mod chrome_only;
pub mod engine;
mod ipc;
mod scheme;
mod window;

pub use chrome_only::{ChromeOnlyEngine, ChromeOnlyProvider};
#[cfg(feature = "e2e")]
pub(crate) use scheme::is_registered as scheme_registered;
pub use window::show_startup_error;

use crate::paths::DataDirs;
use crate::policy::{chrome_label, window_of_label};
use engine::{EngineProvider, ShellEngine, WindowSurface};
use gtk::prelude::*;
use serde_json::{Value, json};
use std::cell::{Cell, RefCell};
use std::collections::{BTreeMap, VecDeque};
use std::rc::Rc;
use std::sync::Arc;
use std::time::Duration;
use tauri::{Emitter, EventTarget, Manager, RunEvent, WindowEvent};
use vb_core::clock::Clock;
use vb_core::diagnostics::{DiagnosticsLog, Field};
use vb_core::router::Input;
use vb_core::settings::{Platform, Settings};
use vb_core::{Browser, Output, ShellRequest, StartupNotices, SystemClock};
use vb_engine::{HostId, ViewId};
use vb_i18n::Lang;
use vb_protocol::{ErrorBody, ErrorCode, EventEnvelope, Response, WindowId};
use vb_security::views::ViewKey;
use vb_storage::{PrefsHandle, Storage, StoragePaths};

/// The Tauri event that carries core events to a chrome webview (design D7).
pub const EVENT_NAME: &str = "vb://event";

/// The core as the shell runs it.
pub(crate) type Core = Browser<Box<dyn ShellEngine>, PrefsHandle>;

/// What [`run`] needs from `main`, which has already scrubbed the environment, forced the engine
/// sandbox, created the data directories and passed the adapter's pre-flight checks.
#[derive(Debug)]
pub struct Boot {
    /// The data locations (design D8).
    pub dirs: DataDirs,
    /// The diagnostics log, also the core's security sink.
    pub log: Arc<DiagnosticsLog>,
    /// The operating-system UI language list, most preferred first (first-run language).
    pub preferred_languages: Vec<String>,
}

/// A native window of a browser window.
#[derive(Debug)]
pub(crate) struct NativeWindow {
    /// The chrome webview's Tauri label.
    pub label: String,
    /// Set once the chrome webview is wrapped and the window is attached.
    pub surface: Option<WindowSurface>,
}

/// The shell state on the browser thread.
pub(crate) struct Shell {
    pub app: tauri::AppHandle,
    pub browser: Core,
    pub storage: Storage,
    pub log: Arc<DiagnosticsLog>,
    pub dirs: DataDirs,
    pub clock: SystemClock,
    pub windows: BTreeMap<WindowId, NativeWindow>,
    pub stopped: bool,
}

impl std::fmt::Debug for Shell {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("Shell")
            .field("windows", &self.windows)
            .field("stopped", &self.stopped)
            .finish_non_exhaustive()
    }
}

/// Work run by [`pump`] outside the state borrow.
#[derive(Debug)]
pub(crate) enum Work {
    /// Emit an event envelope to a chrome webview.
    Emit(String, Box<EventEnvelope>),
    /// Create the native window of a browser window.
    Open(WindowId),
    /// The chrome webview of a window is wrapped: attach it to the core and the adapter.
    Attach(WindowId, WindowSurface),
    /// Destroy the native window of a browser window.
    Close(WindowId),
    /// Shut down and start again.
    Restart,
}

thread_local! {
    static SHELL: RefCell<Option<Shell>> = const { RefCell::new(None) };
    static WORK: RefCell<VecDeque<Work>> = const { RefCell::new(VecDeque::new()) };
    static PUMP_QUEUED: Cell<bool> = const { Cell::new(false) };
    static TIMER: Cell<Option<glib::SourceId>> = const { Cell::new(None) };
    static LANGUAGE: Cell<Lang> = const { Cell::new(Lang::Vi) };
    /// What [`run`] hands to Tauri's setup hook, which runs on this thread.
    static PENDING: RefCell<Option<(Box<dyn EngineProvider>, Boot)>> = const { RefCell::new(None) };
}

/// Runs `f` with the shell state; `None` before start-up finished, after shutdown, or when the
/// state is already borrowed (a re-entrant call, which the shell never makes on purpose).
pub(crate) fn with_shell<T>(f: impl FnOnce(&mut Shell) -> T) -> Option<T> {
    SHELL.with(|s| {
        let mut s = s.try_borrow_mut().ok()?;
        s.as_mut().filter(|s| !s.stopped).map(f)
    })
}

/// Queues work for the next [`pump`].
pub(crate) fn queue(work: Work) {
    WORK.with(|w| w.borrow_mut().push_back(work));
    schedule_pump();
}

/// The UI language of internal pages (the `general.language` setting), kept outside the state
/// so that the internal-scheme handler never needs to borrow it.
pub(crate) fn ui_language() -> Lang {
    LANGUAGE.with(Cell::get)
}

/// Schedules [`pump`] on the main loop (once, however often it is called before it runs).
pub(crate) fn schedule_pump() {
    if !PUMP_QUEUED.with(|q| q.replace(true)) {
        glib::idle_add_local_once(pump);
    }
}

/// Drains the adapter's channel messages and the core's engine events and outputs, and runs the
/// resulting work, until nothing is left; then arms the timer for the core's next deadline.
pub(crate) fn pump() {
    PUMP_QUEUED.with(|q| q.set(false));
    for _ in 0..1000 {
        let produced = with_shell(Shell::step).unwrap_or_default();
        WORK.with(|w| w.borrow_mut().extend(produced));
        let Some(work) = WORK.with(|w| w.borrow_mut().pop_front()) else {
            break;
        };
        run_work(work);
    }
    if WORK.with(|w| !w.borrow().is_empty()) {
        // Very long bursts yield to the main loop instead of starving input and drawing.
        schedule_pump();
    }
    arm_timer();
}

fn arm_timer() {
    let delay = with_shell(|s| {
        s.browser
            .next_deadline()
            .map(|d| d.saturating_sub(s.clock.monotonic_ms()))
    })
    .flatten();
    if let Some(old) = TIMER.with(Cell::take) {
        old.remove();
    }
    if let Some(ms) = delay {
        let id = glib::timeout_add_local_once(Duration::from_millis(ms.max(1)), || {
            // The source is gone after this callback: forget its id before anything else.
            TIMER.with(Cell::take);
            schedule_pump();
        });
        TIMER.with(|t| t.set(Some(id)));
    }
}

fn run_work(work: Work) {
    match work {
        Work::Emit(label, envelope) => {
            if let Some(app) = with_shell(|s| s.app.clone()) {
                let target = EventTarget::WebviewWindow { label };
                // A chrome that is gone or not loaded yet loses the event; it reloads its state
                // from a snapshot when it starts (design D7).
                let _ = app.emit_to(target, EVENT_NAME, &*envelope);
            }
        }
        Work::Open(id) => {
            let Some((app, dirs, log)) =
                with_shell(|s| (s.app.clone(), s.dirs.clone(), s.log.clone()))
            else {
                return;
            };
            if window::open(&app, id, &dirs, log.clone()).is_err() {
                log.log("shell", &[("event", Field::Static("window_open_failed"))]);
                // The browser window cannot be shown: close it in the core so that it does not
                // linger invisibly (the last one ends the application).
                dispatch_window_close(id);
            }
        }
        Work::Attach(id, surface) => {
            with_shell(|s| s.attach(id, surface));
        }
        Work::Close(id) => {
            let Some((app, label, last)) = with_shell(|s| {
                if s.windows.get(&id).is_some_and(|w| w.surface.is_some()) {
                    s.browser.engine_mut().detach_window(HostId(id.0));
                }
                let label = s.windows.remove(&id).map(|w| w.label);
                (s.app.clone(), label, s.browser.windows().is_empty())
            }) else {
                return;
            };
            if let Some(w) = label.and_then(|l| app.get_webview_window(&l)) {
                let _ = w.destroy();
            }
            if last {
                // Tauri then reports `RunEvent::Exit`, where the shell shuts down.
                app.exit(0);
            }
        }
        Work::Restart => {
            // Tauri reports `RunEvent::Exit` (where the shell shuts down), then starts the
            // application again.
            if let Some(app) = with_shell(|s| s.app.clone()) {
                app.request_restart();
            }
        }
    }
}

/// Asks the core to close window `id` as if its chrome had sent `window.close` (the native close
/// button, a failed window creation). Tabs with before-unload handlers are asked first; the core
/// then requests [`ShellRequest::CloseWindow`].
fn dispatch_window_close(id: WindowId) -> bool {
    let done = with_shell(|s| {
        let key = ViewKey::Webview(chrome_label(id));
        let command = json!({
            "v": 1,
            "id": format!("shell-close-{}", id.0),
            "type": "window.close",
            "payload": { "windowId": id.0 },
        });
        s.browser.handle(&key, Input::Value(&command)).ok
    })
    .unwrap_or(false);
    schedule_pump();
    done
}

impl Shell {
    /// One round: channel messages, engine events, outputs. Returns the work to run.
    fn step(&mut self) -> Vec<Work> {
        let mut work = Vec::new();
        for message in self.browser.engine_mut().take_view_messages() {
            self.on_view_message(message.view, &message.text);
        }
        self.browser.pump();
        for output in self.browser.take_outputs() {
            match output {
                Output::Event(envelope) => {
                    let window = envelope.window_id;
                    if let Ok(text) =
                        serde_json::to_string(&json!({ "kind": "event", "event": &envelope }))
                    {
                        self.browser
                            .engine_mut()
                            .deliver_event(HostId(window.0), &text);
                    }
                    if let Some(w) = self.windows.get(&window).filter(|w| w.surface.is_some()) {
                        work.push(Work::Emit(w.label.clone(), Box::new(envelope)));
                    }
                }
                Output::Shell(ShellRequest::OpenWindow(id)) => {
                    self.windows.insert(
                        id,
                        NativeWindow {
                            label: chrome_label(id),
                            surface: None,
                        },
                    );
                    work.push(Work::Open(id));
                }
                Output::Shell(ShellRequest::CloseWindow(id)) => work.push(Work::Close(id)),
                Output::Shell(ShellRequest::Restart) => work.push(Work::Restart),
            }
        }
        LANGUAGE.with(|l| l.set(self.browser.settings().language()));
        work
    }

    /// A per-view channel message from an internal page or overlay view. The caller context is
    /// the delivering view, never anything in the text (design D5).
    fn on_view_message(&mut self, view: ViewId, text: &str) {
        if is_hello(text) {
            let context = self.view_context(view);
            let reply = json!({ "kind": "context", "context": context }).to_string();
            self.browser.engine_mut().post_to_view(view, &reply);
            return;
        }
        let response = self
            .browser
            .handle(&ViewKey::EngineView(view.0), Input::Text(text));
        let reply = json!({ "kind": "response", "response": response }).to_string();
        self.browser.engine_mut().post_to_view(view, &reply);
    }

    /// Where an engine view lives, for the page's transport (`ViewContext`, UI-local): its window
    /// and, for an internal page, its tab. `null` for a view the core does not know.
    fn view_context(&self, view: ViewId) -> Value {
        if let Some(tab) = self.browser.view_tab(view) {
            let window = self.browser.windows().into_iter().find(|w| {
                self.browser
                    .snapshot(*w)
                    .is_some_and(|s| s.tabs.iter().any(|t| t.tab_id == tab))
            });
            return match window {
                Some(w) => json!({ "windowId": w.0, "tabId": tab.0 }),
                None => Value::Null,
            };
        }
        let key = ViewKey::EngineView(view.0);
        match self.browser.views().role(&key) {
            Some(vb_security::views::ViewRole::Overlay { window }) => {
                json!({ "windowId": window.0 })
            }
            _ => Value::Null,
        }
    }

    fn attach(&mut self, id: WindowId, surface: WindowSurface) {
        let Some(native) = self.windows.get_mut(&id) else {
            // The window was closed while its native window was being created.
            surface.window.close();
            return;
        };
        let label = native.label.clone();
        native.surface = Some(surface.clone());
        self.browser.attach_chrome(id, ViewKey::Webview(label));
        match self
            .browser
            .engine_mut()
            .attach_window(HostId(id.0), &surface)
        {
            Ok(attached) => {
                for view in attached.overlays {
                    self.browser.attach_overlay(id, ViewKey::EngineView(view.0));
                }
            }
            Err(_) => {
                self.log
                    .log("shell", &[("event", Field::Static("engine_attach_failed"))]);
            }
        }
        let (w, h) = (
            surface.window.allocated_width(),
            surface.window.allocated_height(),
        );
        if w > 0 && h > 0 {
            self.browser.set_window_size(id, f64::from(w), f64::from(h));
        }
    }
}

fn is_hello(text: &str) -> bool {
    serde_json::from_str::<Value>(text)
        .ok()
        .and_then(|v| {
            v.get("vbChannel")
                .and_then(Value::as_str)
                .map(|s| s == "hello")
        })
        .unwrap_or(false)
}

/// Writes pending visits and stops storage, once.
fn shutdown() {
    let state = SHELL.with(|s| {
        let mut s = s.try_borrow_mut().ok()?;
        let shell = s.as_mut()?;
        if shell.stopped {
            return None;
        }
        shell.stopped = true;
        let flushed = shell.browser.shutdown().is_ok();
        let stored = shell.storage.shutdown().is_ok();
        Some((shell.log.clone(), flushed, stored))
    });
    if let Some((log, flushed, stored)) = state {
        log.log(
            "shell",
            &[
                ("event", Field::Static("shutdown")),
                ("visits_flushed", Field::Int(i64::from(flushed))),
                ("storage_closed", Field::Int(i64::from(stored))),
            ],
        );
    }
}

/// Creates the engine, storage, settings and the core, and starts the browser (its first window
/// opens from the first [`pump`]). The error is a fixed reason for the diagnostics log.
fn setup(
    app: &mut tauri::App,
    provider: &dyn EngineProvider,
    boot: Boot,
) -> Result<(), &'static str> {
    let Boot {
        dirs,
        log,
        preferred_languages,
    } = boot;
    let known = scheme::known_assets(app.handle());
    let mut engine = provider
        .create(&dirs)
        .map_err(|_| "engine_creation_failed")?;
    engine.set_waker(Rc::new(schedule_pump));
    let storage = Storage::open(&StoragePaths::in_profile_dir(&dirs.profile))
        .map_err(|_| "storage_open_failed")?;
    let preferred: Vec<&str> = preferred_languages.iter().map(String::as_str).collect();
    let (settings, report) = Settings::load(
        storage.prefs.clone(),
        Platform::current(),
        vb_i18n::initial_language(&preferred),
        storage.report.prefs_reset.is_some(),
        &dirs.profile,
    )
    .map_err(|_| "settings_load_failed")?;
    let notices = StartupNotices {
        settings_reset: report.show_reset_notice,
        history_reset: storage.report.history_reset.is_some(),
    };
    let clock = SystemClock::new();
    let mut browser: Core = Browser::new(
        engine,
        settings,
        storage.history.clone(),
        Box::new(clock),
        log.clone(),
    );
    LANGUAGE.with(|l| l.set(browser.settings().language()));
    browser.start(notices).map_err(|_| "browser_start_failed")?;
    scheme::set_known_assets(known);
    log.log(
        "shell",
        &[
            ("event", Field::Static("started")),
            ("engine", Field::Static(provider.name())),
            ("e2e", Field::Int(i64::from(cfg!(feature = "e2e")))),
        ],
    );
    SHELL.with(|s| {
        *s.borrow_mut() = Some(Shell {
            app: app.handle().clone(),
            browser,
            storage,
            log,
            dirs,
            clock,
            windows: BTreeMap::new(),
            stopped: false,
        });
    });
    #[cfg(feature = "e2e")]
    crate::e2e::start();
    schedule_pump();
    Ok(())
}

fn on_run_event(app: &tauri::AppHandle, event: RunEvent) {
    match event {
        RunEvent::WindowEvent {
            label,
            event: WindowEvent::CloseRequested { api, .. },
            ..
        } => {
            let Some(id) = window_of_label(&label) else {
                return;
            };
            let known = with_shell(|s| s.browser.windows().contains(&id)).unwrap_or(false);
            if known {
                // The core closes the window when its tabs agree (before-unload handlers).
                api.prevent_close();
                dispatch_window_close(id);
            }
        }
        RunEvent::WindowEvent {
            label,
            event: WindowEvent::Resized(_) | WindowEvent::ScaleFactorChanged { .. },
            ..
        } => {
            let Some(id) = window_of_label(&label) else {
                return;
            };
            let Some(window) = app.get_webview_window(&label) else {
                return;
            };
            let (Ok(size), Ok(scale)) = (window.inner_size(), window.scale_factor()) else {
                return;
            };
            let logical = size.to_logical::<f64>(scale);
            with_shell(|s| s.browser.set_window_size(id, logical.width, logical.height));
            schedule_pump();
        }
        RunEvent::Exit => shutdown(),
        _ => {}
    }
}

/// Runs the application until its last window closes. Call from `main` on the main thread after
/// the start-up steps (see [`Boot`]).
pub fn run(provider: Box<dyn EngineProvider>, boot: Boot) -> std::process::ExitCode {
    let log = boot.log.clone();
    let setup_log = log.clone();
    PENDING.with(|p| *p.borrow_mut() = Some((provider, boot)));
    let built = tauri::Builder::default()
        .invoke_handler(tauri::generate_handler![ipc::vb_dispatch])
        .setup(move |app| {
            let Some((provider, boot)) = PENDING.with(|p| p.borrow_mut().take()) else {
                return Ok(());
            };
            if let Err(reason) = setup(app, &*provider, boot) {
                setup_log.log(
                    "shell",
                    &[
                        ("event", Field::Static("startup_failed")),
                        ("reason", Field::Static(reason)),
                    ],
                );
                window::show_startup_error(ui_language(), "startup-failed", &[]);
                app.handle().exit(1);
            }
            Ok(())
        })
        .build(tauri::generate_context!());
    match built {
        Ok(app) => {
            app.run(on_run_event);
            std::process::ExitCode::SUCCESS
        }
        Err(_) => {
            log.log("shell", &[("event", Field::Static("tauri_failed"))]);
            std::process::ExitCode::FAILURE
        }
    }
}

/// The error response for a command the shell cannot deliver.
pub(crate) fn not_ready(envelope: &Value) -> Response {
    let id = envelope
        .get("id")
        .and_then(Value::as_str)
        .unwrap_or_default()
        .to_owned();
    Response::err(
        id,
        ErrorBody::new(ErrorCode::Conflict, "the browser is not running"),
    )
}

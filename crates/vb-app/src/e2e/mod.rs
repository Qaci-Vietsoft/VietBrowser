//! Test-only command channel of the level L4 harness (`tests/e2e-linux/`). Compiled only with the
//! `e2e` feature, which no release build has (design D5; release verification checks that the
//! socket, WebDriver automation and the inspector are absent from release builds).
//!
//! A Unix socket at the path in [`CONTROL_ENV`] (created by the test in its private directory,
//! mode 0600). Protocol: one JSON object per line, `{"id": n, "cmd": "...", ...}`; one reply per
//! line, `{"id": n, "ok": true, "result": ...}` or `{"id": n, "ok": false, "error": "..."}`. Every
//! request runs on the GTK main thread (the browser thread); socket readers only wait.
//!
//! Commands: `ping`, `state`, `dispatch` (a command envelope delivered as the chrome of a window),
//! `chrome_navigate` (a shell-initiated navigation of a chrome webview), `chrome_eval` (script in a
//! chrome webview), `native_close` (a close request for a native window, as from its close
//! button), `internal_probe` (loads an internal page in a temporary view of the chrome context
//! and reports what it did), `quit`; anything else goes to the adapter
//! ([`crate::shell::engine::ShellEngine::e2e_command`]).

use crate::policy::chrome_label;
use crate::shell::engine::{VIEW_CHANNEL_HANDLER, VIEW_CHANNEL_RECEIVE};
use crate::shell::{schedule_pump, with_shell};
use glib::prelude::*;
use gtk::prelude::*;
use javascriptcore::ValueExt;
use serde_json::{Value, json};
use std::cell::RefCell;
use std::io::{BufRead, BufReader, Write};
use std::os::unix::fs::PermissionsExt;
use std::os::unix::net::{UnixListener, UnixStream};
use std::rc::Rc;
use std::sync::mpsc;
use std::time::Duration;
use tauri::Manager;
use vb_core::router::Input;
use vb_protocol::WindowId;
use vb_security::views::ViewKey;
use webkit2gtk::{
    LoadEvent, UserContentManagerExt, WebContextExt, WebViewExt, WebsiteDataManagerExt,
};

/// Variables the `e2e` build keeps through the start-up scrub: WebKitWebDriver reaches the chrome
/// through the inspector server, and Tauri allows automation on the chrome context only when
/// `TAURI_WEBVIEW_AUTOMATION` is set (feasibility findings L11, S5).
pub const SCRUB_KEEP: &[&str] = &["WEBKIT_INSPECTOR_SERVER", "TAURI_WEBVIEW_AUTOMATION"];

/// The environment variable with the control socket path.
pub const CONTROL_ENV: &str = "VB_E2E_CONTROL";

/// Completes one request.
pub type Reply = Box<dyn FnOnce(Result<Value, String>) + 'static>;

/// Starts listening when [`CONTROL_ENV`] is set. Called once the browser runs.
pub fn start() {
    let Some(path) = std::env::var_os(CONTROL_ENV) else {
        return;
    };
    let _ = std::fs::remove_file(&path);
    let Ok(listener) = UnixListener::bind(&path) else {
        return;
    };
    let _ = std::fs::set_permissions(&path, std::fs::Permissions::from_mode(0o600));
    let spawned = std::thread::Builder::new()
        .name("vb-e2e".into())
        .spawn(move || {
            for stream in listener.incoming().flatten() {
                let _ = std::thread::Builder::new()
                    .name("vb-e2e-conn".into())
                    .spawn(move || serve(stream));
            }
        });
    drop(spawned);
}

fn serve(stream: UnixStream) {
    let Ok(mut writer) = stream.try_clone() else {
        return;
    };
    for line in BufReader::new(stream).lines() {
        let Ok(line) = line else { break };
        if line.trim().is_empty() {
            continue;
        }
        let request: Value = match serde_json::from_str(&line) {
            Ok(v) => v,
            Err(e) => {
                let _ = writeln!(
                    writer,
                    "{}",
                    json!({"ok": false, "error": format!("bad json: {e}")})
                );
                continue;
            }
        };
        let id = request.get("id").cloned().unwrap_or(Value::Null);
        let timeout = request
            .get("timeout_ms")
            .and_then(Value::as_u64)
            .unwrap_or(60_000);
        let (tx, rx) = mpsc::channel::<Result<Value, String>>();
        glib::MainContext::default().invoke(move || {
            let reply: Reply = Box::new(move |r| {
                let _ = tx.send(r);
            });
            dispatch(request, reply);
        });
        let response = match rx.recv_timeout(Duration::from_millis(timeout)) {
            Ok(Ok(v)) => json!({"id": id, "ok": true, "result": v}),
            Ok(Err(e)) => json!({"id": id, "ok": false, "error": e}),
            Err(_) => json!({"id": id, "ok": false, "error": "timeout"}),
        };
        if writeln!(writer, "{response}").is_err() {
            break;
        }
    }
}

fn window_arg(request: &Value) -> Result<WindowId, String> {
    request
        .get("window")
        .and_then(Value::as_u64)
        .and_then(|w| u32::try_from(w).ok())
        .map(WindowId)
        .ok_or_else(|| "missing `window`".to_owned())
}

/// The chrome webview of `window`, once attached.
fn chrome_of(window: WindowId) -> Option<webkit2gtk::WebView> {
    with_shell(|s| {
        s.windows
            .get(&window)
            .and_then(|w| w.surface.as_ref())
            .map(|surface| surface.chrome.clone())
    })
    .flatten()
}

fn dispatch(request: Value, reply: Reply) {
    let cmd = request
        .get("cmd")
        .and_then(Value::as_str)
        .unwrap_or_default()
        .to_owned();
    match cmd.as_str() {
        "ping" => reply(Ok(json!({"pid": std::process::id(), "e2e": true}))),
        "state" => reply(state().ok_or_else(|| "browser not running".to_owned())),
        "dispatch" => {
            let result = window_arg(&request).and_then(|window| {
                let envelope = request.get("envelope").cloned().unwrap_or(Value::Null);
                let key = ViewKey::Webview(chrome_label(window));
                with_shell(|s| s.browser.handle(&key, Input::Value(&envelope)))
                    .ok_or_else(|| "browser not running".to_owned())
                    .and_then(|r| serde_json::to_value(r).map_err(|e| e.to_string()))
            });
            schedule_pump();
            reply(result);
        }
        "chrome_navigate" => {
            let result = window_arg(&request).and_then(|window| {
                let url = request
                    .get("url")
                    .and_then(Value::as_str)
                    .and_then(|u| url::Url::parse(u).ok())
                    .ok_or_else(|| "missing or invalid `url`".to_owned())?;
                let app = with_shell(|s| s.app.clone()).ok_or("browser not running")?;
                let webview = app
                    .get_webview_window(&chrome_label(window))
                    .ok_or("no such window")?;
                webview.navigate(url).map_err(|e| e.to_string())?;
                Ok(Value::Null)
            });
            reply(result);
        }
        "chrome_eval" => {
            let script = request
                .get("script")
                .and_then(Value::as_str)
                .unwrap_or_default()
                .to_owned();
            match window_arg(&request).map(chrome_of) {
                Ok(Some(chrome)) => eval_in(&chrome, &script, reply),
                Ok(None) => reply(Err("window not attached".into())),
                Err(e) => reply(Err(e)),
            }
        }
        "native_close" => {
            // As the window manager's close button: Tauri reports CloseRequested to the shell.
            let result = window_arg(&request).and_then(|window| {
                let app = with_shell(|s| s.app.clone()).ok_or("browser not running")?;
                let webview = app
                    .get_webview_window(&chrome_label(window))
                    .ok_or("no such window")?;
                webview.close().map_err(|e| e.to_string())?;
                Ok(Value::Null)
            });
            reply(result);
        }
        "internal_probe" => internal_probe(&request, reply),
        "quit" => {
            let app = with_shell(|s| s.app.clone());
            reply(Ok(Value::Null));
            if let Some(app) = app {
                app.exit(0);
            }
        }
        _ => {
            let leftover =
                with_shell(move |s| s.browser.engine_mut().e2e_command(&cmd, &request, reply));
            match leftover {
                Some(Some(reply)) => reply(Err("unknown command".into())),
                Some(None) => {}
                None => {}
            }
        }
    }
}

fn state() -> Option<Value> {
    with_shell(|s| {
        let windows: Vec<Value> = s
            .windows
            .iter()
            .map(|(id, w)| {
                let chrome = w.surface.as_ref().map(|surface| {
                    let context = surface.chrome.context();
                    let data = context
                        .as_ref()
                        .and_then(|c| c.website_data_manager())
                        .and_then(|m| m.base_data_directory())
                        .map(|d| d.to_string());
                    json!({
                        "uri": surface.chrome.uri().map(|u| u.to_string()),
                        "sandbox_enabled": context.as_ref().map(|c| c.is_sandbox_enabled()),
                        "automation_allowed": context.as_ref().map(|c| c.is_automation_allowed()),
                        "internal_scheme": context.as_ref().map(crate::shell::scheme_registered),
                        "data_directory": data,
                    })
                });
                json!({"id": id.0, "label": w.label, "attached": w.surface.is_some(), "chrome": chrome})
            })
            .collect();
        json!({
            "pid": std::process::id(),
            "windows": windows,
            "core_windows": s.browser.windows().iter().map(|w| w.0).collect::<Vec<_>>(),
            "dirs": {
                "shell": s.dirs.shell,
                "engine": s.dirs.engine,
                "profile": s.dirs.profile,
                "content_cache": s.dirs.content_cache,
                "logs": s.dirs.logs,
            },
        })
    })
}

fn js_to_json(v: &javascriptcore::Value) -> Value {
    if v.is_undefined() {
        return Value::Null;
    }
    match v.to_json(0) {
        Some(s) => {
            serde_json::from_str(s.as_str()).unwrap_or_else(|_| Value::String(s.to_string()))
        }
        None => Value::String(v.to_str().to_string()),
    }
}

/// Runs `body` as an async function in `view`'s main world and replies with its JSON result.
fn eval_in(view: &webkit2gtk::WebView, body: &str, reply: Reply) {
    view.call_async_javascript_function(
        body,
        None,
        None,
        None,
        None::<&gio::Cancellable>,
        move |r| match r {
            Ok(v) => reply(Ok(js_to_json(&v))),
            Err(e) => reply(Err(e.to_string())),
        },
    );
}

/// Hands a page one per-view channel message, as the adapter does.
fn post(view: &webkit2gtk::WebView, text: &str) {
    let args = glib::VariantDict::new(None);
    args.insert_value("m", &text.to_variant());
    view.call_async_javascript_function(
        VIEW_CHANNEL_RECEIVE,
        Some(&args.end()),
        None,
        None,
        None::<&gio::Cancellable>,
        |_| {},
    );
}

/// What a probe saw.
#[derive(Default)]
struct Probe {
    messages: Vec<Value>,
    load_finished: bool,
    load_failed: Option<String>,
    responses: Vec<Value>,
}

/// Loads `vietbrowser://<page>/` in a temporary view of the chrome context (the context of the
/// first window's chrome webview, the one internal pages use) with the per-view channel, answers
/// the page's hello with a context, and routes its commands to the core as a view the core never
/// registered (so the core must refuse them). After `settle_ms`, runs `script` in the page and
/// replies with everything observed.
fn internal_probe(request: &Value, reply: Reply) {
    let page = request
        .get("page")
        .and_then(Value::as_str)
        .unwrap_or("settings")
        .to_owned();
    let settle = request
        .get("settle_ms")
        .and_then(Value::as_u64)
        .unwrap_or(2_000);
    let script = request
        .get("script")
        .and_then(Value::as_str)
        .unwrap_or("return null;")
        .to_owned();
    let first = with_shell(|s| s.windows.keys().next().copied()).flatten();
    let Some(context) = first.and_then(chrome_of).and_then(|c| c.context()) else {
        reply(Err("no attached window".into()));
        return;
    };
    let ucm = webkit2gtk::UserContentManager::new();
    ucm.register_script_message_handler(VIEW_CHANNEL_HANDLER);
    let view = webkit2gtk::WebView::builder()
        .web_context(&context)
        .user_content_manager(&ucm)
        .build();
    let holder = gtk::OffscreenWindow::new();
    holder.set_default_size(800, 600);
    holder.add(&view);
    holder.show_all();
    let probe = Rc::new(RefCell::new(Probe::default()));
    // An engine view id the core never handed out.
    let fake = ViewKey::EngineView(u64::MAX - 7);
    {
        let probe = probe.clone();
        let view = view.clone();
        ucm.connect_script_message_received(Some(VIEW_CHANNEL_HANDLER), move |_, result| {
            let text = result
                .js_value()
                .map(|v| v.to_str().to_string())
                .unwrap_or_default();
            let message: Value = serde_json::from_str(&text).unwrap_or(Value::String(text.clone()));
            probe.borrow_mut().messages.push(message.clone());
            if message.get("vbChannel").and_then(Value::as_str) == Some("hello") {
                post(
                    &view,
                    &json!({"kind": "context", "context": {"windowId": 1, "tabId": 1}}).to_string(),
                );
                return;
            }
            let response = with_shell(|s| s.browser.handle(&fake, Input::Text(&text)));
            if let Some(response) = response {
                let value = serde_json::to_value(&response).unwrap_or(Value::Null);
                probe.borrow_mut().responses.push(value);
                post(
                    &view,
                    &json!({"kind": "response", "response": response}).to_string(),
                );
            }
        });
    }
    {
        let probe = probe.clone();
        view.connect_load_changed(move |_, event| {
            if event == LoadEvent::Finished {
                probe.borrow_mut().load_finished = true;
            }
        });
    }
    {
        let probe = probe.clone();
        view.connect_load_failed(move |_, _, uri, error| {
            probe.borrow_mut().load_failed = Some(format!("{uri}: {error}"));
            false
        });
    }
    view.load_uri(&format!("vietbrowser://{page}/"));
    let reply = Rc::new(RefCell::new(Some(reply)));
    glib::timeout_add_local_once(Duration::from_millis(settle), move || {
        let probe_for_reply = probe.clone();
        let view_for_reply = view.clone();
        let finish = move |script_result: Result<Value, String>| {
            let p = probe_for_reply.borrow();
            let result = json!({
                "uri": view_for_reply.uri().map(|u| u.to_string()),
                "load_finished": p.load_finished,
                "load_failed": p.load_failed,
                "messages": p.messages,
                "responses": p.responses,
                "script": match script_result {
                    Ok(v) => json!({"ok": true, "value": v}),
                    Err(e) => json!({"ok": false, "error": e}),
                },
            });
            drop(p);
            if let Some(reply) = reply.borrow_mut().take() {
                reply(Ok(result));
            }
            // The view goes away with its holder window.
            holder.close();
        };
        eval_in(&view, &script, Box::new(finish));
    });
}

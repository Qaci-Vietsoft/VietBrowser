//! Content hosting inside the Tauri window (design D2, Linux):
//!
//! ```text
//! GtkApplicationWindow
//!   GtkBox (Tauri's default vbox)
//!     GtkOverlay                      <- inserted by the spike
//!       WebKitWebView (Tauri chrome, main child, full size, chrome context)
//!       GtkStack  (overlay child 1)   <- content container, placed at the content rectangle
//!         WebKitWebView per tab       <- separate content WebKitWebContext, no bridge
//!       WebKitWebView (overlay child 2, chrome context) <- suggestions overlay, vbOverlay channel
//! ```
//!
//! Every GTK call that can re-enter a signal handler is made after the `HOST` borrow is dropped.

use crate::control::Reply;
use crate::log::ev;
use gtk::prelude::*;
use javascriptcore::ValueExt;
use serde_json::{json, Value};
use std::cell::RefCell;
use std::collections::{BTreeMap, HashMap};
use std::path::PathBuf;
use tauri::{Emitter, Manager};
use webkit2gtk::{
    AuthenticationRequestExt, CookieManagerExt, DownloadExt, FileChooserRequestExt,
    NavigationPolicyDecisionExt, PermissionRequestExt, PolicyDecisionExt, ResponsePolicyDecisionExt,
    SecurityManagerExt, SettingsExt, URIRequestExt, URIResponseExt, URISchemeRequestExt,
    UserContentManagerExt, UserMediaPermissionRequestExt, WebContextExt, WebViewExt,
    WebsiteDataManagerExt,
};
use webkit2gtk::{
    NavigationPolicyDecision, PermissionRequest, PolicyDecisionType, ResponsePolicyDecision,
    ScriptDialog, ScriptDialogType, Settings, TLSErrorsPolicy, URISchemeRequest, UserContentManager,
    WebContext, WebView, WebsiteDataManager, WebsiteDataTypes,
};

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Rect {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
}

#[derive(Clone, Copy, Debug, Default)]
struct Insets {
    top: f64,
    left: f64,
    right: f64,
    bottom: f64,
}

/// Geometry read by `get-child-position`; never borrowed across GTK calls.
#[derive(Default)]
struct Layout {
    insets: Insets,
    fullscreen: bool,
    ov_rect: Rect,
    stack: Option<gtk::Widget>,
    ov_view: Option<gtk::Widget>,
}

struct Tab {
    id: u32,
    view: WebView,
    opener: Option<u32>,
    last_committed: Option<String>,
    crashed: bool,
}

struct Host {
    app: tauri::AppHandle,
    window: gtk::ApplicationWindow,
    overlay: gtk::Overlay,
    chrome: WebView,
    chrome_ctx: WebContext,
    content_ctx: WebContext,
    content_ucm_count: u32,
    content_settings: Settings,
    stack: gtk::Stack,
    tabs: Vec<Tab>,
    active: Option<u32>,
    next_id: u32,
    ov_view: WebView,
    ov_ready: bool,
    ov_pending: Option<Value>,
    ov_visible: bool,
    dialogs: BTreeMap<u32, (u32, ScriptDialog)>,
    next_dialog: u32,
    dialog_mode: String,
    tls_certs: HashMap<String, gio::TlsCertificate>,
    start_url: String,
    test_origin: Option<String>,
    downloads_dir: PathBuf,
    paths: Value,
}

thread_local! {
    static HOST: RefCell<Option<Host>> = const { RefCell::new(None) };
    static LAYOUT: RefCell<Layout> = RefCell::new(Layout::default());
}

fn with<R>(f: impl FnOnce(&mut Host) -> R) -> Option<R> {
    HOST.with(|h| h.borrow_mut().as_mut().map(f))
}

fn env_path(var: &str, fallback: &str) -> PathBuf {
    std::env::var_os(var)
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from(std::env::var("HOME").unwrap_or_else(|_| "/tmp".into())).join(fallback))
}

pub fn data_root() -> PathBuf {
    env_path("XDG_DATA_HOME", ".local/share").join("vietbrowser-spike")
}

fn cache_root() -> PathBuf {
    env_path("XDG_CACHE_HOME", ".cache").join("vietbrowser-spike")
}

pub fn origin_of(uri: &str) -> String {
    match uri.split_once("://") {
        Some((scheme, rest)) => {
            let host = rest.split(['/', '?', '#']).next().unwrap_or("");
            format!("{scheme}://{host}")
        }
        None => uri.split(':').next().map(|s| format!("{s}:")).unwrap_or_default(),
    }
}

fn host_of(uri: &str) -> String {
    let o = origin_of(uri);
    let hp = o.split_once("://").map(|(_, h)| h).unwrap_or("");
    if let Some(stripped) = hp.strip_prefix('[') {
        return stripped.split(']').next().unwrap_or("").to_string();
    }
    hp.rsplit_once(':').map(|(h, _)| h).unwrap_or(hp).to_string()
}

fn scheme_of(uri: &str) -> String {
    uri.split(':').next().unwrap_or("").to_ascii_lowercase()
}

/// Schemes a content view may navigate to; everything else is cancelled in `decide-policy`.
fn content_scheme_allowed(uri: &str) -> bool {
    matches!(scheme_of(uri).as_str(), "http" | "https" | "data" | "blob")
        || uri == "about:blank"
        || uri == "about:srcdoc"
}

/// Schemes owned by the application; reaching one from content is a security event.
fn is_internal_scheme(uri: &str) -> bool {
    matches!(scheme_of(uri).as_str(), "tauri" | "ipc" | "vietbrowser" | "asset" | "file")
}

pub fn cert_info(cert: &gio::TlsCertificate) -> Value {
    let subject: Option<String> = cert.property("subject-name");
    let issuer: Option<String> = cert.property("issuer-name");
    let nb: Option<glib::DateTime> = cert.property("not-valid-before");
    let na: Option<glib::DateTime> = cert.property("not-valid-after");
    let der: Option<glib::ByteArray> = cert.property("certificate");
    let fp = der.as_ref().and_then(|d| {
        glib::compute_checksum_for_data(glib::ChecksumType::Sha256, d.as_ref()).map(|s| s.to_string())
    });
    let fmt = |d: Option<glib::DateTime>| d.and_then(|d| d.format_iso8601().ok()).map(|s| s.to_string());
    json!({
        "subject": subject,
        "issuer": issuer,
        "not_valid_before": fmt(nb),
        "not_valid_after": fmt(na),
        "sha256": fp,
        "der_len": der.as_ref().map(|d| d.len()),
    })
}

fn flags_str(f: gio::TlsCertificateFlags) -> String {
    format!("{f:?}")
}

fn gs(s: Option<glib::GString>) -> Option<String> {
    s.map(|s| s.to_string())
}

fn js_to_json(v: &javascriptcore::Value) -> Value {
    if v.is_undefined() {
        return Value::Null;
    }
    match v.to_json(0) {
        Some(s) => serde_json::from_str(s.as_str()).unwrap_or(Value::String(s.to_string())),
        None => Value::String(v.to_str().to_string()),
    }
}

fn widget_rect(w: &impl IsA<gtk::Widget>, window: &gtk::ApplicationWindow) -> Value {
    let a = w.allocation();
    let (x, y) = w.translate_coordinates(window, 0, 0).unwrap_or((-1, -1));
    json!({"x": x, "y": y, "width": a.width(), "height": a.height()})
}

fn view_info(v: &WebView, window: &gtk::ApplicationWindow) -> Value {
    json!({
        "uri": gs(v.uri()),
        "title": gs(v.title()),
        "visible": v.is_visible(),
        "mapped": v.is_mapped(),
        "has_focus": v.has_focus(),
        "is_focus": v.is_focus(),
        "rect": widget_rect(v, window),
        "loading": v.is_loading(),
        "responsive": v.is_web_process_responsive(),
        "page_id": v.page_id(),
        "controlled_by_automation": v.is_controlled_by_automation(),
    })
}

// ---------------------------------------------------------------------------------------------
// Setup

pub fn setup(app: &mut tauri::App) -> Result<(), Box<dyn std::error::Error>> {
    let handle = app.handle().clone();
    let shell_dir = data_root().join("Shell");
    std::fs::create_dir_all(&shell_dir)?;
    let nav_app = handle.clone();
    let win = tauri::WebviewWindowBuilder::new(app, "main", tauri::WebviewUrl::App("index.html".into()))
        .title("VietBrowser spike")
        .inner_size(1280.0, 800.0)
        .position(0.0, 0.0)
        .data_directory(shell_dir)
        .devtools(false)
        .on_navigation(move |url| {
            // Chrome loads only bundled assets (trust-boundaries: browser chrome isolation).
            let allowed = url.scheme() == "tauri" && url.host_str() == Some("localhost");
            ev("chrome.navigation", json!({"url": url.as_str(), "allowed": allowed}));
            if !allowed {
                ev("security", json!({"kind": "chrome-navigation-cancelled", "url": url.as_str()}));
                let _ = &nav_app;
            }
            allowed
        })
        .on_new_window(|url, _features| {
            ev("security", json!({"kind": "chrome-new-window-denied", "url": url.as_str()}));
            tauri::webview::NewWindowResponse::Deny
        })
        .build()?;
    let w2 = win.clone();
    win.with_webview(move |pw| {
        let chrome = pw.inner();
        let window = w2.gtk_window().expect("gtk window");
        install(handle, window, chrome);
    })?;
    Ok(())
}

fn content_settings() -> Settings {
    let s = Settings::new();
    s.set_enable_developer_extras(false);
    s.set_enable_write_console_messages_to_stdout(false);
    s.set_allow_file_access_from_file_urls(false);
    s.set_allow_universal_access_from_file_urls(false);
    s.set_allow_modal_dialogs(false);
    s.set_enable_javascript(true);
    s.set_javascript_can_open_windows_automatically(
        std::env::var("SPIKE_JS_OPEN_WINDOWS").as_deref() == Ok("1"),
    );
    s.set_enable_back_forward_navigation_gestures(false);
    // D3: media capture enabled only so that requests reach `permission-request` and are denied.
    s.set_enable_media_stream(true);
    if std::env::var("SPIKE_MOCK_CAPTURE").as_deref() == Ok("1") {
        // Test-only: lets getUserMedia reach the permission handler in a machine without devices.
        s.set_enable_mock_capture_devices(true);
    }
    s.set_enable_fullscreen(true);
    s
}

fn chrome_settings() -> Settings {
    let s = Settings::new();
    s.set_enable_developer_extras(false);
    s.set_enable_write_console_messages_to_stdout(false);
    s.set_allow_file_access_from_file_urls(false);
    s.set_allow_universal_access_from_file_urls(false);
    s.set_allow_modal_dialogs(false);
    s.set_javascript_can_open_windows_automatically(false);
    s
}

fn install(app: tauri::AppHandle, window: gtk::ApplicationWindow, chrome: WebView) {
    let t0 = crate::log::t_ms();
    // 1. Wrap the Tauri chrome webview in a GtkOverlay, in place.
    let parent = chrome.parent().and_then(|p| p.downcast::<gtk::Box>().ok()).expect("chrome parent box");
    parent.remove(&chrome);
    let overlay = gtk::Overlay::new();
    overlay.add(&chrome);
    parent.pack_start(&overlay, true, true, 0);
    overlay.connect_get_child_position(|ov, w| child_rect(ov, w));

    // 2. Content environment: its own WebKitWebContext and website data manager directories.
    let engine_dir = data_root().join("Profiles/Default/Engine");
    let content_cache = cache_root().join("content");
    std::fs::create_dir_all(&engine_dir).ok();
    std::fs::create_dir_all(&content_cache).ok();
    let dm = WebsiteDataManager::builder()
        .base_data_directory(engine_dir.to_string_lossy().as_ref())
        .base_cache_directory(content_cache.to_string_lossy().as_ref())
        .build();
    dm.set_tls_errors_policy(TLSErrorsPolicy::Fail);
    if let Some(cm) = dm.cookie_manager() {
        cm.set_persistent_storage(
            engine_dir.join("cookies.sqlite").to_string_lossy().as_ref(),
            webkit2gtk::CookiePersistentStorage::Sqlite,
        );
    }
    let content_ctx = WebContext::builder().website_data_manager(&dm).build();
    content_ctx.set_sandbox_enabled(true);
    content_ctx.set_automation_allowed(false);
    content_ctx.set_preferred_languages(&["vi", "en"]);
    content_ctx.connect_automation_started(|_, _| {
        ev("security", json!({"kind": "content-automation-started"}));
    });
    content_ctx.connect_download_started(on_download_started);

    // 3. Chrome environment: Tauri's context. Register the internal scheme on it only.
    let chrome_ctx = chrome.context().expect("chrome context");
    chrome_ctx.register_uri_scheme("vietbrowser", on_vietbrowser_request);
    if let Some(sm) = chrome_ctx.security_manager() {
        sm.register_uri_scheme_as_secure("vietbrowser");
    }

    // 4. Content container.
    let stack = gtk::Stack::new();
    stack.set_transition_type(gtk::StackTransitionType::None);
    overlay.add_overlay(&stack);
    overlay.set_overlay_pass_through(&stack, false);

    // 5. Overlay view in the chrome context with its own message channel.
    let ucm = UserContentManager::new();
    ucm.register_script_message_handler("vbOverlay");
    ucm.connect_script_message_received(Some("vbOverlay"), |_, jsr| {
        let raw = jsr.js_value().map(|v| v.to_str().to_string()).unwrap_or_default();
        on_overlay_message(&raw);
    });
    let ov_view = WebView::builder()
        .web_context(&chrome_ctx)
        .user_content_manager(&ucm)
        .settings(&chrome_settings())
        .build();
    ov_view.set_can_focus(std::env::var("SPIKE_OVERLAY_FOCUSABLE").as_deref() == Ok("1"));
    ov_view.load_uri("vietbrowser://overlay/index.html");
    overlay.add_overlay(&ov_view);
    overlay.set_overlay_pass_through(&ov_view, false);

    LAYOUT.with(|l| {
        let mut l = l.borrow_mut();
        l.stack = Some(stack.clone().upcast());
        l.ov_view = Some(ov_view.clone().upcast());
    });

    // 6. Shortcuts at the toplevel, before the focused widget sees the key.
    window.connect_key_press_event(on_window_key);

    let downloads_dir = std::env::var_os("XDG_DOWNLOAD_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|| env_path("HOME", "").join("Downloads"));
    std::fs::create_dir_all(&downloads_dir).ok();

    let chrome_dm = chrome_ctx.website_data_manager();
    let paths = json!({
        "chrome_data": chrome_dm.as_ref().and_then(|d| d.base_data_directory()).map(|s| s.to_string()),
        "chrome_cache": chrome_dm.as_ref().and_then(|d| d.base_cache_directory()).map(|s| s.to_string()),
        "content_data": dm.base_data_directory().map(|s| s.to_string()),
        "content_cache": dm.base_cache_directory().map(|s| s.to_string()),
        "downloads": downloads_dir.to_string_lossy(),
    });
    ev("host.paths", paths.clone());

    let start_url = std::env::var("SPIKE_START_URL").unwrap_or_else(|_| "about:blank".into());
    HOST.with(|h| {
        *h.borrow_mut() = Some(Host {
            app,
            window: window.clone(),
            overlay: overlay.clone(),
            chrome: chrome.clone(),
            chrome_ctx,
            content_ctx,
            content_ucm_count: 0,
            content_settings: content_settings(),
            stack,
            tabs: vec![],
            active: None,
            next_id: 1,
            ov_view: ov_view.clone(),
            ov_ready: false,
            ov_pending: None,
            ov_visible: false,
            dialogs: BTreeMap::new(),
            next_dialog: 1,
            dialog_mode: "hold".into(),
            tls_certs: HashMap::new(),
            start_url: start_url.clone(),
            test_origin: std::env::var("SPIKE_TEST_ORIGIN").ok(),
            downloads_dir,
            paths,
        })
    });
    overlay.show_all();
    ov_view.hide();
    let id = new_tab(Some(start_url), None);
    activate(id);
    if let Ok(path) = std::env::var("SPIKE_CONTROL") {
        crate::control::start(path);
    }
    ev("host.installed", json!({"setup_ms": crate::log::t_ms() - t0, "first_tab": id}));
}

/// `get-child-position` for the overlay children: the content rectangle and the overlay rectangle.
fn child_rect(ov: &gtk::Overlay, w: &gtk::Widget) -> Option<gdk::Rectangle> {
    LAYOUT.with(|l| {
        let l = l.try_borrow().ok()?;
        let (aw, ah) = (ov.allocated_width(), ov.allocated_height());
        if l.stack.as_ref() == Some(w) {
            if l.fullscreen {
                return Some(gdk::Rectangle::new(0, 0, aw, ah));
            }
            let i = l.insets;
            let x = i.left.round() as i32;
            let y = i.top.round() as i32;
            let cw = (aw - x - i.right.round() as i32).max(1);
            let ch = (ah - y - i.bottom.round() as i32).max(1);
            return Some(gdk::Rectangle::new(x, y, cw, ch));
        }
        if l.ov_view.as_ref() == Some(w) {
            let r = l.ov_rect;
            let x = r.x.clamp(0, aw.max(1) - 1);
            let y = r.y.clamp(0, ah.max(1) - 1);
            let cw = r.w.clamp(1, (aw - x).max(1));
            let ch = r.h.clamp(1, (ah - y).max(1));
            return Some(gdk::Rectangle::new(x, y, cw, ch));
        }
        None
    })
}

// ---------------------------------------------------------------------------------------------
// Tabs

fn new_content_view(related: Option<&WebView>) -> WebView {
    let view = match related {
        // Related view: same context, same web process, opener preserved (WebKit `create`).
        Some(r) => WebView::builder().related_view(r).build(),
        None => {
            let (ctx, settings) = with(|h| {
                h.content_ucm_count += 1;
                (h.content_ctx.clone(), h.content_settings.clone())
            })
            .expect("host");
            // A fresh user content manager with no script message handlers and no user scripts.
            WebView::builder()
                .web_context(&ctx)
                .user_content_manager(&UserContentManager::new())
                .settings(&settings)
                .build()
        }
    };
    view
}

fn tab_id_of(view: &WebView) -> Option<u32> {
    HOST.with(|h| h.borrow().as_ref()?.tabs.iter().find(|t| &t.view == view).map(|t| t.id))
}

fn view_of(id: Option<u32>) -> Option<WebView> {
    HOST.with(|h| {
        let h = h.borrow();
        let h = h.as_ref()?;
        let id = id.or(h.active)?;
        h.tabs.iter().find(|t| t.id == id).map(|t| t.view.clone())
    })
}

pub fn new_tab(url: Option<String>, opener: Option<(u32, WebView)>) -> u32 {
    let view = new_content_view(opener.as_ref().map(|(_, v)| v));
    connect_content_signals(&view);
    let (id, stack, start) = with(|h| {
        let id = h.next_id;
        h.next_id += 1;
        h.tabs.push(Tab { id, view: view.clone(), opener: opener.as_ref().map(|(i, _)| *i), last_committed: None, crashed: false });
        (id, h.stack.clone(), h.start_url.clone())
    })
    .expect("host");
    stack.add_named(&view, &format!("tab{id}"));
    view.show();
    let same_ctx = HOST.with(|h| h.borrow().as_ref().map(|h| view.context().as_ref() == Some(&h.content_ctx)));
    ev("tab.created", json!({"tab": id, "opener": opener.as_ref().map(|(i, _)| *i), "content_context": same_ctx}));
    if opener.is_none() {
        let u = url.unwrap_or(start);
        view.load_uri(&u);
    }
    emit_tabs();
    id
}

fn activate(id: u32) {
    let Some((stack, view)) = with(|h| {
        let t = h.tabs.iter().find(|t| t.id == id)?;
        h.active = Some(id);
        Some((h.stack.clone(), t.view.clone()))
    })
    .flatten() else {
        return;
    };
    stack.set_visible_child(&view);
    ev("tab.activated", json!({"tab": id}));
    emit_tabs();
}

fn close_tab(id: u32) {
    let Some((stack, view, next)) = with(|h| {
        let idx = h.tabs.iter().position(|t| t.id == id)?;
        let t = h.tabs.remove(idx);
        let next = if h.active == Some(id) {
            h.tabs.get(idx.min(h.tabs.len().saturating_sub(1))).map(|t| t.id)
        } else {
            h.active
        };
        h.active = next;
        Some((h.stack.clone(), t.view, next))
    })
    .flatten() else {
        return;
    };
    stack.remove(&view);
    drop(view);
    ev("tab.closed", json!({"tab": id}));
    if let Some(n) = next {
        activate(n);
    } else {
        emit_tabs();
    }
}

fn tabs_payload() -> Option<(tauri::AppHandle, Value)> {
    HOST.with(|h| {
        let h = h.borrow();
        let h = h.as_ref()?;
        let tabs: Vec<Value> = h
            .tabs
            .iter()
            .map(|t| json!({"id": t.id, "uri": gs(t.view.uri()), "title": gs(t.view.title()), "crashed": t.crashed, "opener": t.opener}))
            .collect();
        Some((h.app.clone(), json!({"kind": "tabs", "tabs": tabs, "active": h.active})))
    })
}

fn emit_tabs() {
    if let Some((app, p)) = tabs_payload() {
        let _ = app.emit_to("main", "vb://event", p);
    }
}

fn emit_chrome(p: Value) {
    if let Some(app) = HOST.with(|h| h.borrow().as_ref().map(|h| h.app.clone())) {
        let _ = app.emit_to("main", "vb://event", p);
    }
}

fn hide_overlay(reason: &str) {
    let Some(ov) = with(|h| {
        let was = h.ov_visible;
        h.ov_visible = false;
        was.then(|| h.ov_view.clone())
    })
    .flatten() else {
        return;
    };
    ov.hide();
    ev("overlay.hidden", json!({"reason": reason}));
    emit_chrome(json!({"kind": "overlay-hidden", "reason": reason}));
}

fn connect_content_signals(view: &WebView) {
    view.connect_load_changed(|v, e| {
        let id = tab_id_of(v);
        let uri = v.uri().map(|s| s.to_string());
        let mut extra = json!({});
        if e == webkit2gtk::LoadEvent::Committed {
            with(|h| {
                if let Some(t) = h.tabs.iter_mut().find(|t| Some(t.id) == id) {
                    t.last_committed = uri.clone();
                    t.crashed = false;
                }
            });
            if let Some((_c, f)) = v.tls_info() {
                extra = json!({"tls_errors": flags_str(f)});
            }
        }
        ev("content.load", json!({"tab": id, "event": format!("{e:?}"), "uri": uri, "extra": extra}));
        if e == webkit2gtk::LoadEvent::Finished || e == webkit2gtk::LoadEvent::Committed {
            emit_tabs();
        }
    });
    view.connect_load_failed(|v, e, uri, err| {
        ev("content.load-failed", json!({"tab": tab_id_of(v), "event": format!("{e:?}"), "uri": uri, "error": err.to_string()}));
        false
    });
    view.connect_load_failed_with_tls_errors(|v, uri, cert, flags| {
        let host = host_of(uri);
        with(|h| h.tls_certs.insert(host.clone(), cert.clone()));
        ev("content.tls-error", json!({"tab": tab_id_of(v), "uri": uri, "host": host, "errors": flags_str(flags), "errors_bits": flags.bits(), "cert": cert_info(cert)}));
        ev("security", json!({"kind": "certificate-error", "host": host, "errors": flags_str(flags)}));
        true
    });
    view.connect_title_notify(|v| {
        ev("content.title", json!({"tab": tab_id_of(v), "title": gs(v.title())}));
        emit_tabs();
    });
    #[allow(deprecated)]
    view.connect_insecure_content_detected(|v, e| {
        ev("content.insecure-content", json!({"tab": tab_id_of(v), "event": format!("{e:?}"), "uri": gs(v.uri())}));
    });
    // Candidate replacement for the deprecated signal: watch subresource loads of an HTTPS page.
    view.connect_resource_load_started(|v, _res, req| {
        let page = gs(v.uri());
        let uri = req.uri().map(|s| s.to_string()).unwrap_or_default();
        if page.as_deref().map(|p| p.starts_with("https://")).unwrap_or(false) && (uri.starts_with("http://") || uri.starts_with("ws://")) {
            ev("content.mixed-resource", json!({"tab": tab_id_of(v), "uri": uri, "page": page}));
        }
    });
    view.connect_decide_policy(on_decide_policy);
    view.connect_create(|v, action| {
        let action = action.clone();
        let uri = action.request().and_then(|r| r.uri()).map(|s| s.to_string()).unwrap_or_default();
        let gesture = action.is_user_gesture();
        let parent = tab_id_of(v);
        ev("content.create", json!({"tab": parent, "uri": uri, "user_gesture": gesture, "nav_type": format!("{:?}", action.navigation_type())}));
        if !uri.is_empty() && !content_scheme_allowed(&uri) {
            ev("security", json!({"kind": "content-new-window-blocked", "uri": uri}));
            return None;
        }
        let id = new_tab(None, parent.map(|p| (p, v.clone())));
        let nv = view_of(Some(id))?;
        nv.connect_ready_to_show(move |_| {
            ev("content.ready-to-show", json!({"tab": id}));
            activate(id);
        });
        Some(nv.upcast())
    });
    view.connect_close(|v| {
        if let Some(id) = tab_id_of(v) {
            ev("content.close-request", json!({"tab": id}));
            close_tab(id);
        }
    });
    view.connect_permission_request(on_permission_request);
    view.connect_script_dialog(on_script_dialog);
    view.connect_web_process_terminated(|v, reason| {
        let id = tab_id_of(v);
        with(|h| {
            if let Some(t) = h.tabs.iter_mut().find(|t| Some(t.id) == id) {
                t.crashed = true;
            }
        });
        ev("content.web-process-terminated", json!({"tab": id, "reason": format!("{reason:?}")}));
        emit_tabs();
    });
    view.connect_is_web_process_responsive_notify(|v| {
        ev("content.responsive", json!({"tab": tab_id_of(v), "responsive": v.is_web_process_responsive()}));
    });
    view.connect_enter_fullscreen(|v| {
        // SPIKE_FULLSCREEN_MODE (investigation of the L9 fullscreen abort):
        //   "layout" (default): grow the content view to the window, let WebKit fullscreen the window;
        //   "engine-only": leave the layout alone, let WebKit fullscreen the window;
        //   "handled": grow the content view and return TRUE (WebKit does not touch the window).
        let mode = std::env::var("SPIKE_FULLSCREEN_MODE").unwrap_or_else(|_| "layout".into());
        ev("content.enter-fullscreen", json!({"tab": tab_id_of(v), "origin": v.uri().map(|u| origin_of(&u)), "mode": mode}));
        if mode != "engine-only" {
            LAYOUT.with(|l| l.borrow_mut().fullscreen = true);
            if let Some(o) = HOST.with(|h| h.borrow().as_ref().map(|h| h.overlay.clone())) {
                o.queue_resize();
            }
        }
        mode == "handled"
    });
    view.connect_leave_fullscreen(|v| {
        ev("content.leave-fullscreen", json!({"tab": tab_id_of(v)}));
        LAYOUT.with(|l| l.borrow_mut().fullscreen = false);
        if let Some(o) = HOST.with(|h| h.borrow().as_ref().map(|h| h.overlay.clone())) {
            o.queue_resize();
        }
        false
    });
    view.connect_focus_in_event(|v, _| {
        ev("focus.content-in", json!({"tab": tab_id_of(v)}));
        hide_overlay("content-focus");
        glib::Propagation::Proceed
    });
    view.connect_show_notification(|v, _| {
        ev("security", json!({"kind": "notification-shown", "tab": tab_id_of(v)}));
        true
    });
    view.connect_authenticate(|v, req| {
        ev("content.authenticate", json!({"tab": tab_id_of(v)}));
        req.cancel();
        true
    });
    view.connect_user_message_received(|v, _| {
        ev("security", json!({"kind": "content-user-message", "tab": tab_id_of(v)}));
        false
    });
    view.connect_run_file_chooser(|v, req| {
        ev("content.file-chooser", json!({"tab": tab_id_of(v)}));
        req.cancel();
        true
    });
}

fn on_decide_policy(v: &WebView, decision: &webkit2gtk::PolicyDecision, t: PolicyDecisionType) -> bool {
    let id = tab_id_of(v);
    match t {
        PolicyDecisionType::NavigationAction | PolicyDecisionType::NewWindowAction => {
            let Some(nd) = decision.downcast_ref::<NavigationPolicyDecision>() else { return false };
            let Some(mut action) = nd.navigation_action() else { return false };
            let uri = action.request().and_then(|r| r.uri()).map(|s| s.to_string()).unwrap_or_default();
            let gesture = action.is_user_gesture();
            let info = json!({
                "tab": id,
                "type": format!("{t:?}"),
                "uri": uri,
                "user_gesture": gesture,
                "is_redirect": action.is_redirect(),
                "nav_type": format!("{:?}", action.navigation_type()),
                "frame_name": action.frame_name().map(|s| s.to_string()),
                "page_uri": v.uri().map(|s| s.to_string()),
            });
            ev("content.policy", info.clone());
            if !content_scheme_allowed(&uri) {
                decision.ignore();
                if is_internal_scheme(&uri) {
                    ev("security", json!({"kind": "content-internal-scheme-blocked", "uri": uri, "type": format!("{t:?}")}));
                } else {
                    // External protocol: the product asks the user (with gesture) in browser UI; the
                    // spike never launches anything.
                    ev("content.external-scheme", json!({"tab": id, "uri": uri, "user_gesture": gesture, "origin": v.uri().map(|u| origin_of(&u))}));
                }
                return true;
            }
            false
        }
        PolicyDecisionType::Response => {
            let Some(rd) = decision.downcast_ref::<ResponsePolicyDecision>() else { return false };
            let supported = rd.is_mime_type_supported();
            let uri = rd.request().and_then(|r| r.uri()).map(|s| s.to_string());
            let mime = rd.response().and_then(|r| r.mime_type()).map(|s| s.to_string());
            ev("content.response-policy", json!({"tab": id, "uri": uri, "mime": mime, "supported": supported, "main_frame": rd.is_main_frame_main_resource()}));
            if !supported {
                decision.download();
                return true;
            }
            false
        }
        _ => false,
    }
}

fn on_permission_request(v: &WebView, req: &PermissionRequest) -> bool {
    let type_name = req.type_().name().to_string();
    let mut d = json!({"tab": tab_id_of(v), "type": type_name, "origin": v.uri().map(|u| origin_of(&u))});
    if let Some(um) = req.downcast_ref::<webkit2gtk::UserMediaPermissionRequest>() {
        d["audio"] = json!(um.is_for_audio_device());
        d["video"] = json!(um.is_for_video_device());
        d["display"] = json!(crate::ffi::user_media_is_for_display(um));
    }
    if let Some(ms) = req.downcast_ref::<webkit2gtk::MediaKeySystemPermissionRequest>() {
        d["key_system"] = json!(crate::ffi::media_key_system_name(ms));
    }
    req.deny();
    d["decision"] = json!("deny");
    ev("content.permission", d);
    true
}

fn on_script_dialog(v: &WebView, dialog: &ScriptDialog) -> bool {
    let dialog = dialog.clone();
    let kind = dialog.dialog_type();
    let message = dialog.message().map(|s| s.to_string());
    let id = tab_id_of(v);
    let origin = v.uri().map(|u| origin_of(&u));
    let mode = with(|h| h.dialog_mode.clone()).unwrap_or_else(|| "hold".into());
    let did = with(|h| {
        let d = h.next_dialog;
        h.next_dialog += 1;
        d
    })
    .unwrap_or(0);
    ev("content.script-dialog", json!({"tab": id, "dialog": did, "kind": format!("{kind:?}"), "message": message, "origin": origin, "mode": mode}));
    match mode.as_str() {
        "hold" => {
            // Asynchronous: keep a reference and answer later (webkit_script_dialog_ref/close).
            with(|h| h.dialogs.insert(did, (id.unwrap_or(0), dialog)));
        }
        "accept" => {
            match kind {
                ScriptDialogType::Confirm | ScriptDialogType::BeforeUnloadConfirm => dialog.confirm_set_confirmed(true),
                ScriptDialogType::Prompt => dialog.prompt_set_text("accepted"),
                _ => {}
            }
        }
        _ => {
            if matches!(kind, ScriptDialogType::Confirm | ScriptDialogType::BeforeUnloadConfirm) {
                dialog.confirm_set_confirmed(false);
            }
        }
    }
    true
}

fn on_download_started(_ctx: &WebContext, dl: &webkit2gtk::Download) {
    let uri = dl.request().and_then(|r| r.uri()).map(|s| s.to_string());
    let tab = dl.web_view().and_then(|v| tab_id_of(&v));
    ev("download.started", json!({"uri": uri, "tab": tab}));
    dl.connect_decide_destination(|dl, suggested| {
        let dir = with(|h| h.downloads_dir.clone()).unwrap_or_else(|| PathBuf::from("/tmp"));
        let name: String = suggested
            .chars()
            .map(|c| if c == '/' || c == '\0' { '_' } else { c })
            .collect();
        let name = if name.is_empty() || name.starts_with('.') { format!("download{name}") } else { name };
        let dest = dir.join(name);
        let uri = glib::filename_to_uri(&dest, None).map(|s| s.to_string()).unwrap_or_default();
        dl.set_destination(&uri);
        ev("download.destination", json!({"suggested": suggested, "destination": uri}));
        true
    });
    dl.connect_finished(|dl| {
        ev("download.finished", json!({"destination": dl.destination().map(|s| s.to_string()), "bytes": dl.received_data_length()}));
    });
    dl.connect_failed(|_dl, err| {
        ev("download.failed", json!({"error": err.to_string()}));
    });
}

// ---------------------------------------------------------------------------------------------
// Overlay

const OVERLAY_HTML: &[u8] = include_bytes!("../overlay/index.html");
const OVERLAY_JS: &[u8] = include_bytes!("../overlay/overlay.js");
const OVERLAY_CSS: &[u8] = include_bytes!("../overlay/overlay.css");

fn on_vietbrowser_request(req: &URISchemeRequest) {
    let uri = req.uri().map(|s| s.to_string()).unwrap_or_default();
    let requester = req.web_view().map(|v| {
        HOST.with(|h| {
            let h = h.borrow();
            match h.as_ref() {
                Some(h) if h.ov_view == v => "overlay".to_string(),
                Some(h) if h.chrome == v => "chrome".to_string(),
                Some(h) if h.tabs.iter().any(|t| t.view == v) => "content".to_string(),
                _ => "unknown".to_string(),
            }
        })
    });
    ev("scheme.vietbrowser", json!({"uri": uri, "requester": requester}));
    let (body, mime): (&'static [u8], &str) = match uri.as_str() {
        "vietbrowser://overlay/index.html" | "vietbrowser://overlay/" => (OVERLAY_HTML, "text/html"),
        "vietbrowser://overlay/overlay.js" => (OVERLAY_JS, "text/javascript"),
        "vietbrowser://overlay/overlay.css" => (OVERLAY_CSS, "text/css"),
        _ => {
            let mut e = glib::Error::new(glib::FileError::Noent, "not found");
            req.finish_error(&mut e);
            return;
        }
    };
    let stream = gio::MemoryInputStream::from_bytes(&glib::Bytes::from_static(body));
    req.finish(&stream, body.len() as i64, Some(mime));
}

fn on_overlay_message(raw: &str) {
    let msg: Value = serde_json::from_str(raw).unwrap_or(Value::Null);
    // Caller context comes from the delivering view (this handler exists only on the overlay's
    // user content manager), never from the payload.
    ev("overlay.message", json!({"caller": "overlay", "msg": msg}));
    match msg["type"].as_str() {
        Some("ready") => {
            let pending = with(|h| {
                h.ov_ready = true;
                h.ov_pending.take().map(|p| (h.ov_view.clone(), p))
            })
            .flatten();
            if let Some((ov, items)) = pending {
                render_overlay(&ov, &items);
            }
        }
        Some("activate") => {
            let url = msg["url"].as_str().unwrap_or("").to_string();
            if !(url.starts_with("http://") || url.starts_with("https://")) {
                ev("security", json!({"kind": "overlay-command-rejected", "reason": "url"}));
                return;
            }
            hide_overlay("activated");
            emit_chrome(json!({"kind": "overlay-activated", "url": url}));
            if let Some(v) = view_of(None) {
                v.load_uri(&url);
            }
        }
        _ => ev("security", json!({"kind": "overlay-command-rejected", "reason": "unknown type"})),
    }
}

fn render_overlay(ov: &WebView, items: &Value) {
    let script = format!("window.vbOverlay.render({})", items);
    ov.evaluate_javascript(&script, None, None, None::<&gio::Cancellable>, |r| {
        if let Err(e) = r {
            ev("overlay.render-error", json!({"error": e.to_string()}));
        }
    });
}

pub fn overlay_show(rect: Rect, items: Value) {
    LAYOUT.with(|l| l.borrow_mut().ov_rect = rect);
    let Some((ov, overlay, ready)) = with(|h| {
        h.ov_visible = true;
        if !h.ov_ready {
            h.ov_pending = Some(items.clone());
        }
        (h.ov_view.clone(), h.overlay.clone(), h.ov_ready)
    }) else {
        return;
    };
    if ready {
        render_overlay(&ov, &items);
    }
    ov.show();
    overlay.queue_resize();
    ev("overlay.shown", json!({"rect": [rect.x, rect.y, rect.w, rect.h], "items": items.as_array().map(|a| a.len())}));
}

pub fn overlay_select(index: i64) {
    if let Some(ov) = with(|h| h.ov_view.clone()) {
        ov.evaluate_javascript(&format!("window.vbOverlay.select({index})"), None, None, None::<&gio::Cancellable>, |_| {});
    }
}

pub fn overlay_hide(reason: &str) {
    hide_overlay(reason);
}

pub fn set_insets(top: f64, left: f64, right: f64, bottom: f64) -> Result<Value, String> {
    let (w, h) = HOST
        .with(|h| h.borrow().as_ref().map(|h| (h.overlay.allocated_width() as f64, h.overlay.allocated_height() as f64)))
        .ok_or("no host")?;
    let ok = [top, left, right, bottom].iter().all(|v| v.is_finite() && *v >= 0.0)
        && (w <= 1.0 || left + right < w)
        && (h <= 1.0 || top + bottom < h);
    if !ok {
        ev("security", json!({"kind": "layout-rejected", "insets": [top, left, right, bottom]}));
        return Err("invalid insets".into());
    }
    LAYOUT.with(|l| l.borrow_mut().insets = Insets { top, left, right, bottom });
    if let Some(o) = HOST.with(|h| h.borrow().as_ref().map(|h| h.overlay.clone())) {
        o.queue_resize();
    }
    ev("layout.insets", json!({"top": top, "left": left, "right": right, "bottom": bottom, "window": [w, h]}));
    Ok(json!({"ok": true}))
}

pub fn chrome_navigate(url: &str) -> Result<(), String> {
    let v = view_of(None).ok_or("no tab")?;
    let u = url.trim();
    let target = if u.starts_with("http://") || u.starts_with("https://") || u == "about:blank" {
        u.to_string()
    } else {
        let origin = with(|h| h.test_origin.clone()).flatten().unwrap_or_else(|| "http://127.0.0.1".into());
        format!("{origin}/probes/basic.html?q={}", glib::Uri::escape_string(u, None, false))
    };
    ev("chrome.navigate", json!({"url": target}));
    v.load_uri(&target);
    Ok(())
}

pub fn chrome_new_tab(url: Option<String>) -> u32 {
    let id = new_tab(url, None);
    activate(id);
    id
}

pub fn chrome_activate(id: u32) {
    activate(id)
}

pub fn chrome_go_back() {
    if let Some(v) = view_of(None) {
        v.go_back();
    }
}

pub fn chrome_reload() {
    if let Some(v) = view_of(None) {
        v.reload();
    }
}

pub fn config() -> Value {
    with(|h| json!({"test_origin": h.test_origin, "start_url": h.start_url, "e2e": cfg!(feature = "e2e")})).unwrap_or(Value::Null)
}

// ---------------------------------------------------------------------------------------------
// Shortcuts

fn focus_owner() -> Value {
    HOST.with(|h| {
        let h = h.borrow();
        let Some(h) = h.as_ref() else { return Value::Null };
        let Some(f) = h.window.focused_widget() else { return json!("none") };
        if f == h.chrome.clone().upcast::<gtk::Widget>() {
            return json!("chrome");
        }
        if f == h.ov_view.clone().upcast::<gtk::Widget>() {
            return json!("overlay");
        }
        if let Some(t) = h.tabs.iter().find(|t| t.view.clone().upcast::<gtk::Widget>() == f) {
            return json!(format!("content:{}", t.id));
        }
        json!(f.type_().name())
    })
}

fn focus_omnibox() {
    if let Some(c) = HOST.with(|h| h.borrow().as_ref().map(|h| h.chrome.clone())) {
        c.grab_focus();
    }
    emit_chrome(json!({"kind": "focus-omnibox"}));
}

fn on_window_key(_w: &gtk::ApplicationWindow, e: &gdk::EventKey) -> glib::Propagation {
    use gdk::keys::constants as k;
    let ctrl = e.state().contains(gdk::ModifierType::CONTROL_MASK);
    let key = e.keyval().to_lower();
    let action = if ctrl && key == k::t {
        Some("new-tab")
    } else if ctrl && key == k::l {
        Some("focus-omnibox")
    } else if ctrl && key == k::w {
        Some("close-tab")
    } else if !ctrl && key == k::F6 {
        Some("cycle-focus")
    } else {
        None
    };
    let Some(action) = action else { return glib::Propagation::Proceed };
    ev("shortcut", json!({"action": action, "focus_before": focus_owner()}));
    match action {
        "new-tab" => {
            chrome_new_tab(None);
            focus_omnibox();
        }
        "focus-omnibox" => focus_omnibox(),
        "close-tab" => {
            if let Some(id) = with(|h| h.active).flatten() {
                close_tab(id);
            }
        }
        "cycle-focus" => {
            let in_content = focus_owner().as_str().map(|s| s.starts_with("content")).unwrap_or(false);
            if in_content {
                focus_omnibox();
            } else if let Some(v) = view_of(None) {
                v.grab_focus();
            }
        }
        _ => {}
    }
    glib::Propagation::Stop
}

// ---------------------------------------------------------------------------------------------
// Test command channel dispatch (main thread)

fn tab_arg(req: &Value) -> Option<u32> {
    req.get("tab").and_then(Value::as_u64).map(|v| v as u32)
}

fn settings_dump(s: &Settings) -> Value {
    let mut o = serde_json::Map::new();
    for p in s.list_properties().iter() {
        let name = p.name();
        let v = s.property_value(name);
        let jv = if let Ok(b) = v.get::<bool>() {
            json!(b)
        } else if let Ok(Some(st)) = v.get::<Option<String>>() {
            json!(st)
        } else if let Ok(n) = v.get::<u32>() {
            json!(n)
        } else {
            json!(format!("{:?}", v))
        };
        o.insert(name.to_string(), jv);
    }
    Value::Object(o)
}

#[allow(deprecated)]
fn context_info(c: &WebContext) -> Value {
    let dm = c.website_data_manager();
    json!({
        "sandbox_enabled": c.is_sandbox_enabled(),
        "automation_allowed": c.is_automation_allowed(),
        "ephemeral": c.is_ephemeral(),
        "process_model": format!("{:?}", c.process_model()),
        "cache_model": format!("{:?}", c.cache_model()),
        "is_default_context": WebContext::default().as_ref() == Some(c),
        "tls_errors_policy": dm.as_ref().map(|d| format!("{:?}", d.tls_errors_policy())),
        "base_data_directory": dm.as_ref().and_then(|d| d.base_data_directory()).map(|s| s.to_string()),
        "base_cache_directory": dm.as_ref().and_then(|d| d.base_cache_directory()).map(|s| s.to_string()),
        "itp_enabled": dm.as_ref().map(|d| d.is_itp_enabled()),
        "hsts_cache_directory": dm.as_ref().and_then(|d| d.hsts_cache_directory()).map(|s| s.to_string()),
        "local_storage_directory": dm.as_ref().and_then(|d| d.local_storage_directory()).map(|s| s.to_string()),
    })
}

fn eval_in(view: WebView, body: &str, reply: Reply) {
    view.call_async_javascript_function(body, None, None, None, None::<&gio::Cancellable>, move |r| match r {
        Ok(v) => reply(Ok(js_to_json(&v))),
        Err(e) => reply(Err(e.to_string())),
    });
}

pub fn dispatch(req: Value, reply: Reply) {
    let cmd = req["cmd"].as_str().unwrap_or("").to_string();
    match cmd.as_str() {
        "ping" => reply(Ok(json!({"pid": std::process::id(), "t_ms": crate::log::t_ms()}))),
        "events" => reply(Ok(json!({"events": crate::log::since(req["since"].as_u64().unwrap_or(0)), "last": crate::log::last_seq()}))),
        "state" => {
            let r = HOST.with(|h| {
                let h = h.borrow();
                let h = h.as_ref()?;
                let gw = h.window.window();
                let origin = gw.as_ref().map(|w| {
                    let (_, x, y) = w.origin();
                    (x, y)
                });
                let tabs: Vec<Value> = h
                    .tabs
                    .iter()
                    .map(|t| {
                        let mut i = view_info(&t.view, &h.window);
                        i["id"] = json!(t.id);
                        i["opener"] = json!(t.opener);
                        i["crashed"] = json!(t.crashed);
                        i["last_committed"] = json!(t.last_committed);
                        i
                    })
                    .collect();
                let l = LAYOUT.with(|l| {
                    let l = l.borrow();
                    json!({"insets": [l.insets.top, l.insets.left, l.insets.right, l.insets.bottom], "fullscreen": l.fullscreen, "ov_rect": [l.ov_rect.x, l.ov_rect.y, l.ov_rect.w, l.ov_rect.h]})
                });
                Some(json!({
                    "pid": std::process::id(),
                    "window": {"origin": origin, "size": h.window.size(), "scale": h.window.scale_factor(), "is_active": h.window.is_active()},
                    "overlay_rect": widget_rect(&h.overlay, &h.window),
                    "stack_rect": widget_rect(&h.stack, &h.window),
                    "chrome": view_info(&h.chrome, &h.window),
                    "overlay_view": {"visible": h.ov_view.is_visible(), "info": view_info(&h.ov_view, &h.window), "can_focus": h.ov_view.can_focus()},
                    "tabs": tabs,
                    "active": h.active,
                    "layout": l,
                    "toplevels": gtk::Window::list_toplevels().len(),
                    "toplevel_types": gtk::Window::list_toplevels().iter().map(|w| w.type_().name().to_string()).collect::<Vec<_>>(),
                    "content_user_content_managers": h.content_ucm_count,
                    "pending_dialogs": h.dialogs.keys().collect::<Vec<_>>(),
                }))
            });
            let mut r = r.unwrap_or(Value::Null);
            r["focus"] = focus_owner();
            reply(Ok(r))
        }
        "contexts" => {
            let r = with(|h| {
                json!({
                    "chrome": context_info(&h.chrome_ctx),
                    "content": context_info(&h.content_ctx),
                    "same_context": h.chrome_ctx == h.content_ctx,
                    "overlay_view_in_chrome_context": h.ov_view.context().as_ref() == Some(&h.chrome_ctx),
                    "tabs_in_content_context": h.tabs.iter().all(|t| t.view.context().as_ref() == Some(&h.content_ctx)),
                    "paths": h.paths,
                    "webkit_version": crate::ffi::webkit_version(),
                    "gtk_version": [gtk::major_version(), gtk::minor_version(), gtk::micro_version()],
                })
            });
            reply(r.ok_or_else(|| "no host".to_string()))
        }
        "settings" => {
            let r = with(|h| {
                let content = view_of_in(h, tab_arg(&req)).and_then(|v| WebViewExt::settings(&v)).map(|s| settings_dump(&s));
                let overlay = WebViewExt::settings(&h.ov_view).map(|s| settings_dump(&s));
                let chrome = WebViewExt::settings(&h.chrome).map(|s| settings_dump(&s));
                json!({"content": content, "overlay": overlay, "chrome": chrome})
            });
            reply(r.ok_or_else(|| "no host".to_string()))
        }
        "features" => {
            let s = with(|h| h.content_settings.clone());
            reply(s.map(|s| crate::ffi::features(&s)).ok_or_else(|| "no host".to_string()))
        }
        "eval" => match view_of(tab_arg(&req)) {
            Some(v) => eval_in(v, req["js"].as_str().unwrap_or("return null"), reply),
            None => reply(Err("no such tab".into())),
        },
        "chrome_eval" => match with(|h| h.chrome.clone()) {
            Some(v) => eval_in(v, req["js"].as_str().unwrap_or("return null"), reply),
            None => reply(Err("no host".into())),
        },
        "overlay_eval" => match with(|h| h.ov_view.clone()) {
            Some(v) => eval_in(v, req["js"].as_str().unwrap_or("return null"), reply),
            None => reply(Err("no host".into())),
        },
        "navigate" => match view_of(tab_arg(&req)) {
            Some(v) => {
                v.load_uri(req["url"].as_str().unwrap_or("about:blank"));
                reply(Ok(json!({"ok": true})))
            }
            None => reply(Err("no such tab".into())),
        },
        "reload" => match view_of(tab_arg(&req)) {
            Some(v) => {
                if req["bypass_cache"].as_bool().unwrap_or(false) {
                    v.reload_bypass_cache();
                } else {
                    v.reload();
                }
                reply(Ok(json!({"ok": true})))
            }
            None => reply(Err("no such tab".into())),
        },
        "stop" => {
            if let Some(v) = view_of(tab_arg(&req)) {
                v.stop_loading();
            }
            reply(Ok(json!({"ok": true})))
        }
        "go_back" => {
            if let Some(v) = view_of(tab_arg(&req)) {
                v.go_back();
            }
            reply(Ok(json!({"ok": true})))
        }
        "new_tab" => {
            let id = new_tab(req["url"].as_str().map(String::from), None);
            if req["activate"].as_bool().unwrap_or(true) {
                activate(id);
            }
            reply(Ok(json!({"tab": id})))
        }
        "activate" => {
            if let Some(id) = tab_arg(&req) {
                activate(id);
            }
            reply(Ok(json!({"ok": true})))
        }
        "close_tab" => {
            if let Some(id) = tab_arg(&req) {
                close_tab(id);
            }
            reply(Ok(json!({"ok": true})))
        }
        "try_close" => match view_of(tab_arg(&req)) {
            Some(v) => {
                v.try_close();
                reply(Ok(json!({"ok": true})))
            }
            None => reply(Err("no such tab".into())),
        },
        "terminate" => match view_of(tab_arg(&req)) {
            Some(v) => {
                ev("content.terminate-requested", json!({"tab": tab_arg(&req)}));
                v.terminate_web_process();
                reply(Ok(json!({"ok": true})))
            }
            None => reply(Err("no such tab".into())),
        },
        "responsive" => match view_of(tab_arg(&req)) {
            Some(v) => reply(Ok(json!({"responsive": v.is_web_process_responsive()}))),
            None => reply(Err("no such tab".into())),
        },
        "tls" => match view_of(tab_arg(&req)) {
            Some(v) => reply(Ok(match v.tls_info() {
                Some((c, f)) => json!({"cert": cert_info(&c), "errors": flags_str(f), "errors_bits": f.bits(), "uri": gs(v.uri())}),
                None => json!({"cert": null, "uri": gs(v.uri())}),
            })),
            None => reply(Err("no such tab".into())),
        },
        "allow_cert" => {
            let host = req["host"].as_str().unwrap_or("").to_string();
            let r = with(|h| {
                let c = h.tls_certs.get(&host)?.clone();
                h.content_ctx.allow_tls_certificate_for_host(&c, &host);
                Some(cert_info(&c))
            })
            .flatten();
            ev("tls.allowed", json!({"host": host, "ok": r.is_some()}));
            reply(r.map(|c| json!({"allowed": host, "cert": c})).ok_or_else(|| "no certificate recorded for host".into()))
        }
        "website_data" => {
            let which = req["context"].as_str().unwrap_or("content").to_string();
            let types = match req["types"].as_str() {
                Some("hsts") => WebsiteDataTypes::HSTS_CACHE,
                Some("cookies") => WebsiteDataTypes::COOKIES,
                Some("local_storage") => WebsiteDataTypes::LOCAL_STORAGE,
                _ => WebsiteDataTypes::ALL,
            };
            let dm = with(|h| if which == "chrome" { h.chrome_ctx.website_data_manager() } else { h.content_ctx.website_data_manager() }).flatten();
            match dm {
                Some(dm) => dm.fetch(types, None::<&gio::Cancellable>, move |r| match r {
                    Ok(list) => reply(Ok(json!(list
                        .iter()
                        .map(|d| json!({"name": d.clone().name().map(|s| s.to_string()), "types": format!("{:?}", d.clone().types())}))
                        .collect::<Vec<_>>()))),
                    Err(e) => reply(Err(e.to_string())),
                }),
                None => reply(Err("no data manager".into())),
            }
        }
        "dialog_mode" => {
            let m = req["mode"].as_str().unwrap_or("hold").to_string();
            with(|h| h.dialog_mode = m.clone());
            reply(Ok(json!({"mode": m})))
        }
        "dialog_respond" => {
            let did = req["dialog"].as_u64().unwrap_or(0) as u32;
            let accept = req["accept"].as_bool().unwrap_or(false);
            let text = req["text"].as_str().map(String::from);
            let d = with(|h| h.dialogs.remove(&did)).flatten();
            match d {
                Some((_tab, dialog)) => {
                    match dialog.dialog_type() {
                        ScriptDialogType::Confirm | ScriptDialogType::BeforeUnloadConfirm => dialog.confirm_set_confirmed(accept),
                        ScriptDialogType::Prompt => {
                            if accept {
                                dialog.prompt_set_text(text.as_deref().unwrap_or(""));
                            }
                        }
                        _ => {}
                    }
                    dialog.close();
                    ev("content.script-dialog-closed", json!({"dialog": did, "accept": accept}));
                    reply(Ok(json!({"closed": did})))
                }
                None => reply(Err("no such dialog".into())),
            }
        }
        "resize" => {
            let w = req["width"].as_i64().unwrap_or(1280) as i32;
            let hgt = req["height"].as_i64().unwrap_or(800) as i32;
            if let Some(win) = with(|h| h.window.clone()) {
                win.resize(w, hgt);
            }
            reply(Ok(json!({"ok": true})))
        }
        "focus" => {
            match req["target"].as_str() {
                Some("omnibox") => focus_omnibox(),
                Some("content") => {
                    if let Some(v) = view_of(tab_arg(&req)) {
                        v.grab_focus();
                    }
                }
                _ => {}
            }
            reply(Ok(json!({"focus": focus_owner()})))
        }
        "chrome_navigate" => {
            // Programmatic navigation of the chrome webview through Tauri: on_navigation must cancel.
            let url = req["url"].as_str().unwrap_or("").to_string();
            let app = with(|h| h.app.clone());
            let r = app
                .and_then(|a| a.get_webview_window("main"))
                .ok_or("no window".to_string())
                .and_then(|w| url.parse::<tauri::Url>().map_err(|e| e.to_string()).and_then(|u| w.navigate(u).map_err(|e| e.to_string())));
            reply(r.map(|_| json!({"requested": url})))
        }
        "overlay_hide" => {
            hide_overlay("control");
            reply(Ok(json!({"ok": true})))
        }
        "emit_ping" => {
            // core -> chrome event; the chrome answers with the `ack` command (logged as chrome.ack).
            let seq = req["seq"].as_u64().unwrap_or(0);
            ev("core.ping-emitted", json!({"seq": seq}));
            emit_chrome(json!({"kind": "ping", "seq": seq}));
            reply(Ok(json!({"seq": seq})))
        }
        "toplevels" => {
            // Every GTK toplevel in the UI process (engine-created dialogs, popovers' windows, menus).
            let list: Vec<Value> = gtk::Window::list_toplevels()
                .iter()
                .map(|w| {
                    let win = w.downcast_ref::<gtk::Window>();
                    json!({
                        "type": w.type_().name(),
                        "visible": w.is_visible(),
                        "mapped": w.is_mapped(),
                        "title": win.and_then(|x| x.title()).map(|t| t.to_string()),
                        "window_type": win.map(|x| format!("{:?}", x.window_type())),
                    })
                })
                .collect();
            reply(Ok(json!(list)))
        }
        "quit" => {
            let app = with(|h| h.app.clone());
            reply(Ok(json!({"ok": true})));
            if let Some(a) = app {
                a.exit(0);
            }
        }
        _ => reply(Err(format!("unknown command {cmd}"))),
    }
}

fn view_of_in(h: &Host, id: Option<u32>) -> Option<WebView> {
    let id = id.or(h.active)?;
    h.tabs.iter().find(|t| t.id == id).map(|t| t.view.clone())
}

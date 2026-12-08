//! Native browser windows: the Tauri window with the chrome webview (zone Z1).
//!
//! The chrome webview shows only the bundled UI (`tauri://localhost/index.html`, strict CSP from
//! `tauri.conf.json` and the document's own policy), never navigates anywhere else (navigation
//! lock, `trust-boundaries/browser-chrome-isolation`), opens no windows, and has no inspector.
//! Its website data lives in `Shell/` (design D8), apart from the content environment's.

use super::engine::WindowSurface;
use super::{Work, queue, scheme};
use crate::paths::DataDirs;
use crate::policy::{chrome_label, chrome_navigation_allowed};
use gtk::prelude::*;
use std::sync::Arc;
use tauri::webview::NewWindowResponse;
use tauri::{WebviewUrl, WebviewWindowBuilder};
use vb_core::diagnostics::DiagnosticsLog;
use vb_i18n::{Catalog, FluentArgs, Lang};
use vb_protocol::WindowId;
use vb_security::events::{SecurityEvent, SecuritySink};
use vb_security::url_policy::redact;
use webkit2gtk::WebViewExt;

/// Initial size of a new browser window, in logical pixels.
const INITIAL_SIZE: (f64, f64) = (1280.0, 800.0);
/// Smallest window size, in logical pixels (the chrome's narrowest layout).
const MIN_SIZE: (f64, f64) = (500.0, 300.0);

/// Creates the native window and chrome webview of browser window `id`. When the chrome webview
/// exists, it is wrapped in a `GtkOverlay` and [`Work::Attach`] is queued.
pub fn open(
    app: &tauri::AppHandle,
    id: WindowId,
    dirs: &DataDirs,
    log: Arc<DiagnosticsLog>,
) -> tauri::Result<()> {
    let label = chrome_label(id);
    let nav_log = log.clone();
    let window = WebviewWindowBuilder::new(app, &label, WebviewUrl::App("index.html".into()))
        .title("VietBrowser")
        .inner_size(INITIAL_SIZE.0, INITIAL_SIZE.1)
        .min_inner_size(MIN_SIZE.0, MIN_SIZE.1)
        .data_directory(dirs.shell.clone())
        .devtools(false)
        .on_navigation(move |url| {
            let allowed = chrome_navigation_allowed(url);
            if !allowed {
                nav_log.record(SecurityEvent::NavigationBlocked {
                    zone: "chrome",
                    target: redact(url.as_str()),
                    reason: "chrome-navigation-lock",
                });
            }
            allowed
        })
        .on_new_window(move |url, _features| {
            log.record(SecurityEvent::NavigationBlocked {
                zone: "chrome",
                target: redact(url.as_str()),
                reason: "chrome-new-window",
            });
            NewWindowResponse::Deny
        })
        .build()?;
    let handle = window.clone();
    window.with_webview(move |platform| {
        let chrome = platform.inner();
        let Ok(gtk_window) = handle.gtk_window() else {
            return;
        };
        if let Some(surface) = wrap(gtk_window, chrome) {
            queue(Work::Attach(id, surface));
        }
    })
}

/// Puts a `GtkOverlay` where the chrome webview is, with the chrome webview as its main child,
/// and registers the internal scheme on the chrome context.
fn wrap(window: gtk::ApplicationWindow, chrome: webkit2gtk::WebView) -> Option<WindowSurface> {
    let parent = chrome.parent()?.downcast::<gtk::Box>().ok()?;
    parent.remove(&chrome);
    let overlay = gtk::Overlay::new();
    overlay.add(&chrome);
    parent.pack_start(&overlay, true, true, 0);
    overlay.show_all();
    if let Some(context) = chrome.context() {
        scheme::register(&context);
    }
    Some(WindowSurface {
        window,
        overlay,
        chrome,
    })
}

/// Shows a start-up failure (`message` and its `.description` from the error catalog) in a native
/// dialog and waits until the user closes it.
pub fn show_startup_error(lang: Lang, message: &str, args: &[(&'static str, String)]) {
    let catalog = Catalog::embedded(lang);
    let mut fluent = FluentArgs::new();
    for (k, v) in args {
        fluent.set(*k, v.clone());
    }
    let title = catalog
        .format(message, Some(&fluent))
        .unwrap_or_else(|| message.to_owned());
    let body = catalog
        .format(&format!("{message}.description"), Some(&fluent))
        .unwrap_or_default();
    if gtk::init().is_err() {
        // No display: the diagnostics log has the reason.
        return;
    }
    let dialog = gtk::MessageDialog::new(
        None::<&gtk::Window>,
        gtk::DialogFlags::MODAL,
        gtk::MessageType::Error,
        gtk::ButtonsType::Close,
        &title,
    );
    dialog.set_title("VietBrowser");
    dialog.set_secondary_text(Some(&body));
    dialog.run();
    dialog.close();
}

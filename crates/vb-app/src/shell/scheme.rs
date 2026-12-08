//! The internal scheme `vietbrowser:` (zone Z2 internal pages; overlays may use it too).
//!
//! Registered on the chrome environment's `WebKitWebContext` only (the one Tauri created for the
//! chrome webview), so content views, which live in the adapter's separate content context,
//! cannot load it at all. It serves the bundled UI build (the same embedded assets as the chrome)
//! through [`crate::policy::internal_asset`]: a page's document, with `<html lang>` set to the UI
//! language, and the built assets it references. Nothing else resolves; in particular Tauri's
//! fallback to `index.html` for unknown paths never applies, because only known asset paths are
//! looked up.

use crate::policy::{internal_asset, with_document_language};
use std::cell::RefCell;
use std::collections::HashSet;
use url::Url;
use vb_security::url_policy::INTERNAL_SCHEME;
use webkit2gtk::{SecurityManagerExt, URISchemeRequest, URISchemeRequestExt, WebContextExt};

struct State {
    app: Option<tauri::AppHandle>,
    known: HashSet<String>,
    registered: Vec<webkit2gtk::WebContext>,
}

thread_local! {
    static STATE: RefCell<State> = RefCell::new(State {
        app: None,
        known: HashSet::new(),
        registered: Vec::new(),
    });
}

/// Paths of the embedded UI assets, without the leading `/` (`settings.html`, `assets/x.js`).
pub fn known_assets(app: &tauri::AppHandle) -> (tauri::AppHandle, HashSet<String>) {
    let known = app
        .asset_resolver()
        .iter()
        .map(|(key, _)| key.trim_start_matches('/').to_owned())
        .collect();
    (app.clone(), known)
}

/// Stores what [`known_assets`] found, for the request handler.
pub fn set_known_assets((app, known): (tauri::AppHandle, HashSet<String>)) {
    STATE.with(|s| {
        let mut s = s.borrow_mut();
        s.app = Some(app);
        s.known = known;
    });
}

/// Registers the internal scheme on the chrome context `context`, once per context.
pub fn register(context: &webkit2gtk::WebContext) {
    let first = STATE.with(|s| {
        let mut s = s.borrow_mut();
        if s.registered.contains(context) {
            false
        } else {
            s.registered.push(context.clone());
            true
        }
    });
    if !first {
        return;
    }
    context.register_uri_scheme(INTERNAL_SCHEME, handle);
    if let Some(security) = context.security_manager() {
        security.register_uri_scheme_as_secure(INTERNAL_SCHEME);
    }
}

/// Whether `context` has the internal scheme (`e2e` state checks).
#[cfg(feature = "e2e")]
pub fn is_registered(context: &webkit2gtk::WebContext) -> bool {
    STATE.with(|s| s.borrow().registered.contains(context))
}

fn handle(request: &URISchemeRequest) {
    let served = request
        .uri()
        .and_then(|uri| Url::parse(uri.as_str()).ok())
        .and_then(|url| internal_asset(&url))
        .and_then(|asset| {
            let app = STATE.with(|s| {
                let s = s.borrow();
                s.known
                    .contains(&asset.path)
                    .then(|| s.app.clone())
                    .flatten()
            })?;
            let found = app.asset_resolver().get(asset.path.clone())?;
            let bytes = if asset.document {
                with_document_language(&found.bytes, super::ui_language())
            } else {
                found.bytes
            };
            Some((bytes, found.mime_type))
        });
    match served {
        Some((bytes, mime)) => {
            let len = i64::try_from(bytes.len()).unwrap_or(i64::MAX);
            let stream = gio::MemoryInputStream::from_bytes(&glib::Bytes::from_owned(bytes));
            request.finish(&stream, len, Some(&mime));
        }
        None => {
            let mut error = glib::Error::new(gio::IOErrorEnum::NotFound, "not found");
            request.finish_error(&mut error);
        }
    }
}

//! Decisions of the Linux shell that do not need Tauri or GTK, so they are tested on any machine:
//! chrome webview labels, the chrome navigation lock, and what the internal scheme serves.

use url::Url;
use vb_i18n::Lang;
use vb_protocol::{InternalPage, WindowId};
use vb_security::url_policy::INTERNAL_SCHEME;

/// Prefix of a chrome webview's Tauri label; the window id follows (`chrome-1`).
pub const CHROME_LABEL_PREFIX: &str = "chrome-";

/// The Tauri label of the chrome webview (and its native window) of `window`. The core derives
/// the chrome's caller context from it (design D5).
pub fn chrome_label(window: WindowId) -> String {
    format!("{CHROME_LABEL_PREFIX}{}", window.0)
}

/// The window whose chrome webview has `label`, for labels made by [`chrome_label`] only.
pub fn window_of_label(label: &str) -> Option<WindowId> {
    let digits = label.strip_prefix(CHROME_LABEL_PREFIX)?;
    let canonical = !digits.is_empty()
        && digits.bytes().all(|b| b.is_ascii_digit())
        && (digits == "0" || !digits.starts_with('0'));
    if !canonical {
        return None;
    }
    digits.parse().ok().map(WindowId)
}

/// The origin Tauri serves the bundled chrome from on Linux.
pub const CHROME_ORIGIN: &str = "tauri://localhost";

/// The chrome navigation lock (`trust-boundaries/browser-chrome-isolation`): the chrome webview
/// may show only the bundled chrome document, `tauri://localhost`, `tauri://localhost/` or
/// `/index.html` (a fragment is allowed, a query is not). Every other navigation, remote or local,
/// is cancelled.
pub fn chrome_navigation_allowed(url: &Url) -> bool {
    url.scheme() == "tauri"
        && url.host_str() == Some("localhost")
        && url.port().is_none()
        && url.username().is_empty()
        && url.password().is_none()
        && url.query().is_none()
        && matches!(url.path(), "" | "/" | "/index.html")
}

/// What an internal-scheme request resolves to in the application's bundled UI assets.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct InternalAsset {
    /// The internal page the URL belongs to.
    pub page: InternalPage,
    /// Path of the file in the bundle (`settings.html`, `assets/index-1a2b.js`).
    pub path: String,
    /// Whether it is the page's HTML document (the handler sets its `lang`).
    pub document: bool,
}

/// Maps an internal-scheme URL to a bundled file: `vietbrowser://<page>/` to the page's document
/// and `vietbrowser://<page>/assets/<file>` to a built asset. Anything else (another host, a
/// nested or parent path, credentials, a port, the chrome's own document) is not served.
pub fn internal_asset(url: &Url) -> Option<InternalAsset> {
    if url.scheme() != INTERNAL_SCHEME
        || url.port().is_some()
        || !url.username().is_empty()
        || url.password().is_some()
    {
        return None;
    }
    let host = url.host_str()?;
    let page = InternalPage::ALL
        .into_iter()
        .find(|p| p.host().eq_ignore_ascii_case(host))?;
    let path = url.path();
    if path.is_empty() || path == "/" {
        return Some(InternalAsset {
            page,
            path: format!("{}.html", page.host()),
            document: true,
        });
    }
    let file = path.strip_prefix("/assets/")?;
    let plain = !file.is_empty()
        && !file.starts_with('.')
        && file
            .bytes()
            .all(|b| b.is_ascii_alphanumeric() || matches!(b, b'.' | b'-' | b'_'));
    plain.then(|| InternalAsset {
        page,
        path: format!("assets/{file}"),
        document: false,
    })
}

/// The document with its `<html lang="...">` set to `lang` (internal pages take the UI language
/// from the document; `docs/architecture/chrome-ui.md`). A document without the attribute is
/// returned unchanged.
pub fn with_document_language(html: &[u8], lang: Lang) -> Vec<u8> {
    const OPEN: &[u8] = b"<html lang=\"";
    let Some(start) = find(html, OPEN).map(|i| i + OPEN.len()) else {
        return html.to_vec();
    };
    let Some(len) = html[start..].iter().position(|b| *b == b'"') else {
        return html.to_vec();
    };
    let mut out = Vec::with_capacity(html.len() + 8);
    out.extend_from_slice(&html[..start]);
    out.extend_from_slice(lang.tag().as_bytes());
    out.extend_from_slice(&html[start + len..]);
    out
}

fn find(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    haystack.windows(needle.len()).position(|w| w == needle)
}

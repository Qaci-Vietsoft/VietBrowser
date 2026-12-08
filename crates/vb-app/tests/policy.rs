//! Shell decisions that need neither Tauri nor GTK: chrome labels, the chrome navigation lock's
//! URL rule, and the internal-scheme file mapping. These are unit checks of the rules; that the
//! real application applies them is verified at level L4 (`tests/e2e-linux/`).

use url::Url;
use vb_app::policy::{
    InternalAsset, chrome_label, chrome_navigation_allowed, internal_asset, window_of_label,
    with_document_language,
};
use vb_i18n::Lang;
use vb_protocol::{InternalPage, WindowId};

fn url(s: &str) -> Url {
    Url::parse(s).unwrap()
}

#[test]
fn chrome_labels_round_trip_and_reject_other_labels() {
    assert_eq!(chrome_label(WindowId(1)), "chrome-1");
    assert_eq!(window_of_label("chrome-1"), Some(WindowId(1)));
    assert_eq!(
        window_of_label(&chrome_label(WindowId(42))),
        Some(WindowId(42))
    );
    for other in [
        "chrome-",
        "chrome-01",
        "chrome-1a",
        "chrome--1",
        "chrome-+1",
        "Chrome-1",
        "main",
        "overlay-1",
        "chrome-99999999999999999999999",
    ] {
        assert_eq!(window_of_label(other), None, "{other}");
    }
}

#[test]
fn chrome_may_show_only_the_bundled_document() {
    for ok in [
        "tauri://localhost",
        "tauri://localhost/",
        "tauri://localhost/index.html",
        "tauri://localhost/#tab-3",
    ] {
        assert!(chrome_navigation_allowed(&url(ok)), "{ok}");
    }
    for blocked in [
        "https://example.com/",
        "http://localhost/",
        "http://127.0.0.1:8080/",
        "tauri://localhost/settings.html",
        "tauri://localhost/assets/index.js",
        "tauri://localhost/?x=1",
        "tauri://localhost:1430/",
        "tauri://user@localhost/",
        "tauri://evil/",
        "vietbrowser://settings/",
        "file:///etc/passwd",
        "about:blank",
        "data:text/html,hi",
        "javascript:alert(1)",
    ] {
        assert!(!chrome_navigation_allowed(&url(blocked)), "{blocked}");
    }
}

#[test]
fn internal_pages_map_to_their_bundled_documents() {
    assert_eq!(
        internal_asset(&url("vietbrowser://settings/")),
        Some(InternalAsset {
            page: InternalPage::Settings,
            path: "settings.html".into(),
            document: true,
        })
    );
    assert_eq!(
        internal_asset(&url("vietbrowser://newtab")).map(|a| a.path),
        Some("newtab.html".into())
    );
    assert_eq!(
        internal_asset(&url("vietbrowser://history/assets/history-1a2B_c.js")),
        Some(InternalAsset {
            page: InternalPage::History,
            path: "assets/history-1a2B_c.js".into(),
            document: false,
        })
    );
}

#[test]
fn internal_scheme_serves_nothing_else() {
    for refused in [
        "vietbrowser://unknown/",
        "vietbrowser://settings/index.html",
        "vietbrowser://settings/settings.html",
        "vietbrowser://settings/assets/",
        "vietbrowser://settings/assets/.hidden",
        "vietbrowser://settings/assets/a/b.js",
        "vietbrowser://settings/assets/..%2Findex.html",
        "vietbrowser://settings:1/",
        "vietbrowser://u@settings/",
        "tauri://localhost/settings.html",
        "https://settings/",
    ] {
        assert_eq!(internal_asset(&url(refused)), None, "{refused}");
    }
    // Dot segments, encoded or not, are resolved by URL parsing before the mapping: they cannot
    // leave the page.
    assert_eq!(
        internal_asset(&url("vietbrowser://settings/assets/%2e%2e")).map(|a| a.path),
        Some("settings.html".into())
    );
    assert_eq!(
        internal_asset(&url("vietbrowser://settings/assets/../../x")),
        None
    );
}

#[test]
fn document_language_is_replaced_in_the_html_element() {
    let html = br#"<!doctype html><html lang="vi"><head></head></html>"#;
    let en = with_document_language(html, Lang::En);
    assert_eq!(
        String::from_utf8(en).unwrap(),
        r#"<!doctype html><html lang="en"><head></head></html>"#
    );
    let unchanged = br#"<!doctype html><html><body lang="vi"></body></html>"#;
    assert_eq!(
        with_document_language(unchanged, Lang::En),
        unchanged.to_vec()
    );
}

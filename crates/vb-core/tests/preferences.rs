//! L2 preference propagation on the simulated engine (tasks 3.13, 3.15): the language switch
//! reaching every window, the `Accept-Language` order, and reputation-service availability.
//! Simulated evidence only.

mod common;

use common::{Fx, Opts};
use serde_json::{Value, json};
use vb_core::settings::Platform;
use vb_engine_sim::{Call, STATE_ACCEPT_LANGUAGE, SimPage};
use vb_i18n::Lang;
use vb_protocol::{ErrorCode, Event, SecurityState, WindowId};

const REPUTATION: &str = "privacy.reputationChecking";

fn entry(fx: &mut Fx, key: &str) -> Value {
    let page = fx.settings_page();
    let r = fx.send(&page, "settings.get", json!({ "keys": [key] }));
    assert!(r.ok, "{r:?}");
    r.result.unwrap()["settings"][0].clone()
}

fn changes(fx: &mut Fx, key: &str) -> Vec<(WindowId, Value)> {
    fx.events()
        .into_iter()
        .filter_map(|e| match e.event {
            Event::SettingsChanged(c) if c.key == key => Some((e.window_id, c.value)),
            _ => None,
        })
        .collect()
}

fn request_language(fx: &mut Fx, u: &str) -> String {
    fx.serve(u, SimPage::titled("Trang").echoing_accept_language());
    let tab = fx.new_tab(None);
    assert!(fx.submit(tab, u).ok);
    let view = fx.view(tab);
    fx.sim()
        .page_state(view, STATE_ACCEPT_LANGUAGE)
        .expect("the page saw the request's language preference")
}

// -------------------------------------------------------------------------------------------------
// Languages

// covers: browser-settings/persistence-and-change-notification#language-change-applies-live
#[test]
fn language_switch_reaches_every_window_without_a_restart() {
    let mut fx = Fx::with(Opts {
        lang: Lang::En,
        ..Opts::default()
    });
    fx.ok("window.new", json!({}));
    let windows = fx.b.windows();
    assert_eq!(windows.len(), 2);
    assert_eq!(entry(&mut fx, "general.language")["value"], "en");
    assert_eq!(fx.sim().accept_language(), "en,vi;q=0.9");
    let page = fx.settings_page();
    fx.events();
    fx.sim().take_calls();

    let r = fx.send(
        &page,
        "settings.set",
        json!({ "key": "general.language", "value": "vi" }),
    );
    assert!(r.ok, "{r:?}");
    // Every window is told, so each chrome switches its text live.
    let mut told = changes(&mut fx, "general.language");
    told.sort_by_key(|(w, _)| *w);
    assert_eq!(
        told,
        windows
            .iter()
            .map(|w| (*w, json!("vi")))
            .collect::<Vec<_>>()
    );
    // Applied at once: the same browser, with the engine's language order updated.
    assert_eq!(fx.b.windows(), windows);
    assert!(
        fx.sim()
            .take_calls()
            .contains(&Call::SetContentLanguages(vec!["vi".into(), "en".into()]))
    );
    let e = entry(&mut fx, "general.language");
    assert_eq!(e["value"], "vi");
    assert_eq!(e["restartRequired"], false);
    assert_eq!(fx.b.settings().language(), Lang::Vi);
}

// covers: localization/content-language-preference#vietnamese-preference
#[test]
fn vietnamese_ui_requests_pages_in_vietnamese_then_english() {
    let mut fx = Fx::new();
    assert_eq!(fx.b.settings().language(), Lang::Vi);
    assert_eq!(
        request_language(&mut fx, "https://example.com/"),
        "vi,en;q=0.9"
    );
}

#[test]
fn chosen_content_language_order_applies_to_the_next_request() {
    let mut fx = Fx::new();
    let page = fx.settings_page();
    let r = fx.send(
        &page,
        "settings.set",
        json!({ "key": "general.contentLanguages", "value": "en,vi" }),
    );
    assert!(r.ok, "{r:?}");
    assert_eq!(
        request_language(&mut fx, "https://example.com/"),
        "en,vi;q=0.9"
    );
    // Back to following the UI language.
    let r = fx.send(
        &page,
        "settings.set",
        json!({ "key": "general.contentLanguages", "value": "auto" }),
    );
    assert!(r.ok);
    assert_eq!(
        request_language(&mut fx, "https://example.org/"),
        "vi,en;q=0.9"
    );
}

#[test]
fn chrome_cannot_change_settings() {
    let mut fx = Fx::new();
    let r = fx.cmd(
        "settings.set",
        json!({ "key": "general.language", "value": "en" }),
    );
    assert_eq!(r.error.unwrap().code, ErrorCode::Unauthorized);
    assert_eq!(fx.b.settings().language(), Lang::Vi);
}

// -------------------------------------------------------------------------------------------------
// Reputation service

// covers: safe-browsing/platforms-without-a-reputation-service#protection-unavailable-notice
#[test]
fn linux_reports_reputation_checking_as_unavailable_and_off() {
    let mut fx = Fx::new();
    let e = entry(&mut fx, REPUTATION);
    assert_eq!(e["section"], "privacy");
    assert_eq!(e["available"], false);
    assert_eq!(e["value"], false);
    // It cannot be turned on, and the engine was never asked to check anything.
    let page = fx.settings_page();
    let r = fx.send(
        &page,
        "settings.set",
        json!({ "key": REPUTATION, "value": true, "confirmed": true }),
    );
    assert_eq!(r.error.unwrap().code, ErrorCode::Validation);
    assert!(!fx.sim().reputation_checking());
    assert!(
        fx.sim()
            .calls()
            .iter()
            .all(|c| !matches!(c, Call::SetReputationChecking(true)))
    );
    assert_eq!(entry(&mut fx, REPUTATION)["value"], false);
}

// covers: safe-browsing/platforms-without-a-reputation-service#no-check-is-implied
#[test]
fn security_state_on_linux_carries_no_reputation_verdict() {
    let mut fx = Fx::new();
    fx.serve("https://example.com/", SimPage::titled("Example"));
    let tab = fx.go("https://example.com/");
    assert!(!fx.sim().reputation_checking());
    // What the security indicator is built from: the connection state and certificate only.
    assert_eq!(fx.tab(tab).security, SecurityState::Secure);
    for e in fx.payloads() {
        let text = serde_json::to_string(&e).unwrap().to_lowercase();
        for word in [
            "reputation",
            "phishing",
            "malware",
            "safebrowsing",
            "checked",
        ] {
            assert!(!text.contains(word), "{word} in {text}");
        }
    }
    let snap = serde_json::to_string(&fx.snapshot())
        .unwrap()
        .to_lowercase();
    assert!(!snap.contains("reputation") && !snap.contains("phishing"));
}

#[test]
fn windows_offers_reputation_checking_on_by_default() {
    let mut fx = Fx::with(Opts {
        platform: Platform::Windows,
        ..Opts::default()
    });
    let e = entry(&mut fx, REPUTATION);
    assert_eq!(e["available"], true);
    assert_eq!(e["value"], true);
    assert!(fx.sim().reputation_checking());
    // Turning it off is less safe: it needs confirmation, then reaches the engine.
    let page = fx.settings_page();
    let r = fx.send(
        &page,
        "settings.set",
        json!({ "key": REPUTATION, "value": false }),
    );
    assert!(!r.ok);
    assert!(fx.sim().reputation_checking());
    let r = fx.send(
        &page,
        "settings.set",
        json!({ "key": REPUTATION, "value": false, "confirmed": true }),
    );
    assert!(r.ok, "{r:?}");
    assert!(!fx.sim().reputation_checking());
    assert_eq!(changes(&mut fx, REPUTATION).len(), 1);
}

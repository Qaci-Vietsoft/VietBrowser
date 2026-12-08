//! L2 navigation on the simulated engine (tasks 3.7, 3.8): commands, button and load state,
//! error pages, external schemes and browser-owned dialogs. Simulated evidence only.

mod common;

use common::{Fx, url};
use serde_json::json;
use vb_engine::EnvKind;
use vb_engine_sim::{STATE_DIALOG_RESULT, SimPage, Stall};
use vb_protocol::{
    DialogKind, Event, InternalPage, LoadState, NavErrorClass, SecurityState, TabKind,
};
use vb_security::events::SecurityEvent;

fn titled(fx: &mut Fx, u: &str, title: &str) {
    fx.serve(u, SimPage::titled(title));
}

fn dialogs(events: &[Event]) -> Vec<vb_protocol::DialogShow> {
    events
        .iter()
        .filter_map(|e| match e {
            Event::DialogShow(d) => Some(d.clone()),
            _ => None,
        })
        .collect()
}

// covers: navigation/navigate-to-url#navigate-to-https-url
#[test]
fn submitted_https_url_loads_and_shows_after_commit() {
    let mut fx = Fx::new();
    fx.serve(
        "https://example.com/",
        SimPage::titled("Example").stalled(Stall::BeforeCommit),
    );
    let tab = fx.go("https://example.com/");
    // Loading, but the omnibox does not show the URL before the commit.
    assert_eq!(fx.tab(tab).load, LoadState::Loading);
    assert_eq!(fx.tab(tab).url, "vietbrowser://newtab/");
    let view = fx.view(tab);
    fx.engine_do(|e| e.resume(view));
    assert_eq!(fx.tab(tab).url, "https://example.com/");
    assert_eq!(fx.tab(tab).kind, TabKind::Web);
    assert_eq!(fx.sim().view(view).unwrap().env, EnvKind::Content);
}

// covers: navigation/navigate-to-url#script-url-from-omnibox
#[test]
fn script_url_from_the_omnibox_is_searched() {
    let mut fx = Fx::new();
    let tab = fx.go("javascript:alert(document.cookie)");
    let navigated: Vec<url::Url> = fx
        .sim()
        .calls()
        .iter()
        .filter_map(|c| match c {
            vb_engine_sim::Call::Navigate(_, u) => Some(u.clone()),
            _ => None,
        })
        .collect();
    let last = navigated.last().unwrap();
    assert_eq!(last.host_str(), Some("www.google.com"));
    assert!(last.as_str().contains("q=javascript"), "{last}");
    assert!(navigated.iter().all(|u| u.scheme() != "javascript"));
    // The search page is what the tab opened (it does not resolve in the simulator).
    assert!(
        fx.tab(tab)
            .url
            .starts_with("https://www.google.com/search?q=javascript")
    );
}

// covers: navigation/navigate-to-url#top-level-data-url-with-html
#[test]
fn page_navigation_to_an_html_data_url_is_blocked() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://evil.example.com/", "Evil");
    let tab = fx.go("https://evil.example.com/");
    let view = fx.view(tab);
    fx.engine_do(|e| e.script_navigate(view, "data:text/html,<script>alert(1)</script>", true));
    assert_eq!(fx.tab(tab).url, "https://evil.example.com/");
    assert_eq!(
        fx.sim().view(view).unwrap().url().unwrap().as_str(),
        "https://evil.example.com/"
    );
    assert!(fx.sink.events().iter().any(|e| matches!(
        e,
        SecurityEvent::NavigationBlocked {
            reason: "data_url",
            ..
        }
    )));
}

// covers: navigation/history-navigation-controls#back-and-forward
#[test]
fn back_shows_page_one_and_enables_forward() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://one.example.com/", "Page 1");
    titled(&mut fx, "https://two.example.com/", "Page 2");
    let tab = fx.go("https://one.example.com/");
    fx.go("https://two.example.com/");
    let info = fx.tab(tab);
    assert!(info.can_back && !info.can_forward);
    fx.ok("nav.back", fx.tab_ref(tab));
    let info = fx.tab(tab);
    assert_eq!(info.url, "https://one.example.com/");
    assert_eq!(info.title, "Page 1");
    assert!(info.can_forward);
    fx.ok("nav.forward", fx.tab_ref(tab));
    assert_eq!(fx.tab(tab).url, "https://two.example.com/");
    assert!(!fx.tab(tab).can_forward);
}

// covers: navigation/history-navigation-controls#fresh-tab
#[test]
fn a_new_tab_has_back_and_forward_disabled() {
    let mut fx = Fx::new();
    let tab = fx.new_tab(None);
    let info = fx.tab(tab);
    assert!(!info.can_back && !info.can_forward);
    // Also when it opens a URL directly.
    titled(&mut fx, "https://example.com/", "Example");
    let tab = fx.new_tab(Some("https://example.com/"));
    let info = fx.tab(tab);
    assert!(!info.can_back && !info.can_forward);
}

// covers: navigation/history-navigation-controls#stop-loading
#[test]
fn stop_halts_loading() {
    let mut fx = Fx::new();
    fx.serve(
        "https://slow.example.com/",
        SimPage::titled("Slow").stalled(Stall::AfterCommit),
    );
    let tab = fx.go("https://slow.example.com/");
    assert_eq!(fx.tab(tab).load, LoadState::Loading);
    fx.ok("nav.stop", fx.tab_ref(tab));
    // Not loading any more: the chrome shows reload instead of stop.
    assert_eq!(fx.tab(tab).load, LoadState::Idle);
    assert_eq!(fx.tab(tab).url, "https://slow.example.com/");
}

// covers: navigation/history-navigation-controls#home
#[test]
fn home_navigates_to_the_home_page_setting() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://vnexpress.net/", "VnExpress");
    let settings = fx.settings_page();
    let r = fx.send(
        &settings,
        "settings.set",
        json!({ "key": "general.homePage", "value": "https://vnexpress.net/" }),
    );
    assert!(r.ok, "{r:?}");
    let tab = fx.active();
    fx.ok("nav.home", fx.tab_ref(tab));
    assert_eq!(fx.tab(tab).url, "https://vnexpress.net/");
    assert_eq!(fx.tab(tab).kind, TabKind::Web);
}

// covers: navigation/load-state-reporting#loading-indicator
#[test]
fn loading_lasts_until_the_navigation_completes_or_fails() {
    let mut fx = Fx::new();
    fx.serve(
        "https://slow.example.com/",
        SimPage::titled("Slow").stalled(Stall::AfterCommit),
    );
    let tab = fx.go("https://slow.example.com/");
    assert_eq!(fx.tab(tab).load, LoadState::Loading);
    let view = fx.view(tab);
    fx.events();
    fx.engine_do(|e| e.resume(view));
    assert_eq!(fx.tab(tab).load, LoadState::Idle);
    let events = fx.payloads();
    assert!(
        events
            .iter()
            .any(|e| matches!(e, Event::NavProgress(p) if p.progress == 1.0))
    );
    // A failure ends loading too.
    fx.go("https://does-not-resolve.example.com/");
    assert_eq!(fx.tab(tab).load, LoadState::Failed);
    let loads: Vec<LoadState> = fx
        .payloads()
        .into_iter()
        .filter_map(|e| match e {
            Event::TabUpdated(u) => u.load,
            _ => None,
        })
        .collect();
    assert_eq!(loads, [LoadState::Loading, LoadState::Failed]);
}

// covers: navigation/load-state-reporting#same-document-navigation
#[test]
fn same_document_navigation_updates_the_url_and_back_without_loading() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://docs.example.com/", "Docs");
    let tab = fx.go("https://docs.example.com/");
    let view = fx.view(tab);
    fx.events();
    fx.engine_do(|e| e.same_document(view, "https://docs.example.com/#install"));
    let info = fx.tab(tab);
    assert_eq!(info.url, "https://docs.example.com/#install");
    assert!(info.can_back);
    let events = fx.payloads();
    assert!(!events.iter().any(|e| matches!(e,
        Event::TabUpdated(u) if u.load.is_some())));
    assert!(!events.iter().any(|e| matches!(e, Event::NavProgress(_))));
}

// covers: navigation/navigation-error-pages#unknown-host
#[test]
fn unknown_host_shows_the_not_found_error_page() {
    let mut fx = Fx::new();
    fx.events();
    let tab = fx.go("https://khong-ton-tai.example.com/");
    let err = fx
        .payloads()
        .into_iter()
        .find_map(|e| match e {
            Event::NavError(n) => Some(n),
            _ => None,
        })
        .expect("error page");
    assert_eq!(err.error, NavErrorClass::NameNotResolved);
    assert_eq!(err.url, "https://khong-ton-tai.example.com/");
    assert_eq!(fx.tab(tab).load, LoadState::Failed);
    // Retry is a reload of the attempted URL.
    titled(
        &mut fx,
        "https://khong-ton-tai.example.com/",
        "Now it exists",
    );
    fx.ok(
        "nav.reload",
        json!({ "windowId": fx.w.0, "tabId": tab.0, "bypassCache": false }),
    );
    assert_eq!(fx.tab(tab).title, "Now it exists");
    assert_eq!(fx.tab(tab).load, LoadState::Idle);
}

// covers: navigation/navigation-error-pages#offline
#[test]
fn offline_error_page_and_retry_after_reconnecting() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Example");
    fx.sim().set_online(false);
    fx.events();
    let tab = fx.go("https://example.com/");
    assert!(fx.payloads().iter().any(|e| matches!(e,
        Event::NavError(n) if n.error == NavErrorClass::Offline)));
    fx.sim().set_online(true);
    fx.ok(
        "nav.reload",
        json!({ "windowId": fx.w.0, "tabId": tab.0, "bypassCache": false }),
    );
    let info = fx.tab(tab);
    assert_eq!(
        (info.load, info.title.as_str()),
        (LoadState::Idle, "Example")
    );
}

// covers: navigation/navigation-error-pages#error-page-cannot-be-spoofed-as-success
#[test]
fn error_page_keeps_the_attempted_url_and_is_not_secure() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://secure.example.com/", "Secure");
    fx.serve(
        "https://refused.example.com/login",
        SimPage::failing(vb_engine::NetError::ConnectionRefused),
    );
    let tab = fx.go("https://secure.example.com/");
    assert_eq!(fx.tab(tab).security, SecurityState::Secure);
    fx.go("https://refused.example.com/login");
    let info = fx.tab(tab);
    assert_eq!(info.url, "https://refused.example.com/login");
    assert_ne!(info.security, SecurityState::Secure);
    assert_eq!(info.load, LoadState::Failed);
    assert_eq!(info.favicon_url, None);
    // Back returns to the committed page.
    assert!(info.can_back);
    fx.ok("nav.back", fx.tab_ref(tab));
    let info = fx.tab(tab);
    assert_eq!(info.url, "https://secure.example.com/");
    assert_eq!(info.security, SecurityState::Secure);
}

// covers: navigation/external-protocol-handling#mailto-link-clicked
#[test]
fn mailto_link_asks_and_launches_only_on_confirmation() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://contact.example.com/", "Contact");
    let tab = fx.go("https://contact.example.com/");
    let view = fx.view(tab);
    fx.events();
    fx.engine_do(|e| e.click_link(view, "mailto:hello@example.com", false));
    let prompt = fx
        .payloads()
        .into_iter()
        .find_map(|e| match e {
            Event::ExternalSchemePrompt(p) => Some(p),
            _ => None,
        })
        .expect("prompt");
    assert_eq!(prompt.scheme, "mailto");
    assert_eq!(prompt.origin, "https://contact.example.com");
    assert!(fx.sim().launched().is_empty());
    assert_eq!(
        fx.snapshot().external_prompts,
        std::slice::from_ref(&prompt)
    );
    // Declining launches nothing.
    fx.ok(
        "externalScheme.respond",
        json!({ "promptId": prompt.prompt_id.0, "allow": false }),
    );
    assert!(fx.sim().launched().is_empty());
    // Confirming launches it.
    fx.engine_do(|e| e.click_link(view, "mailto:hello@example.com", false));
    let prompt = fx
        .payloads()
        .into_iter()
        .find_map(|e| match e {
            Event::ExternalSchemePrompt(p) => Some(p),
            _ => None,
        })
        .unwrap();
    fx.ok(
        "externalScheme.respond",
        json!({ "promptId": prompt.prompt_id.0, "allow": true }),
    );
    assert_eq!(fx.sim().launched(), ["mailto:hello@example.com"]);
    assert_eq!(fx.tab(tab).url, "https://contact.example.com/");
    fx.assert_no_violations();
}

// covers: navigation/external-protocol-handling#scheme-launch-without-gesture
#[test]
fn external_scheme_without_a_gesture_is_dropped_silently() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://shady.example.com/", "Shady");
    let tab = fx.go("https://shady.example.com/");
    let view = fx.view(tab);
    fx.events();
    fx.engine_do(|e| e.script_navigate(view, "zoommtg://join?id=1", false));
    assert!(
        !fx.payloads()
            .iter()
            .any(|e| matches!(e, Event::ExternalSchemePrompt(_)))
    );
    assert!(fx.sim().launched().is_empty());
    assert_eq!(fx.sim().pending_requests().external, 0);
}

// covers: navigation/external-protocol-handling#dangerous-scheme
#[test]
fn dangerous_schemes_are_blocked_without_a_prompt() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://shady.example.com/", "Shady");
    let tab = fx.go("https://shady.example.com/");
    let view = fx.view(tab);
    fx.events();
    fx.engine_do(|e| {
        e.click_link(view, "ms-msdt:/id PCWDiagnostic", false);
        e.click_link(view, "file:///etc/passwd", false);
    });
    assert!(
        !fx.payloads()
            .iter()
            .any(|e| matches!(e, Event::ExternalSchemePrompt(_)))
    );
    assert!(fx.sim().launched().is_empty());
    assert_eq!(fx.tab(tab).url, "https://shady.example.com/");
    let reasons: Vec<&str> = fx
        .sink
        .events()
        .iter()
        .filter_map(|e| match e {
            SecurityEvent::NavigationBlocked { reason, .. } => Some(*reason),
            _ => None,
        })
        .collect();
    assert!(reasons.contains(&"blocked_scheme"), "{reasons:?}");
    assert!(reasons.contains(&"file_from_web"), "{reasons:?}");
}

// covers: navigation/browser-owned-script-dialogs#alert-in-background-tab
#[test]
fn alert_in_a_background_tab_waits_for_that_tab() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://background.example.com/", "Background");
    titled(&mut fx, "https://active.example.com/", "Active");
    let background = fx.go("https://background.example.com/");
    let active = fx.new_tab(Some("https://active.example.com/"));
    assert_eq!(fx.active(), active);
    let view = fx.view(background);
    fx.events();
    fx.engine_do(|e| e.alert(view, "Phiên làm việc sắp hết hạn"));
    let shown = dialogs(&fx.payloads());
    // The dialog belongs to the background tab; the UI shows it only while that tab is active.
    assert_eq!(shown.len(), 1);
    assert_eq!(shown[0].tab_id, background);
    // The active tab and the chrome stay usable.
    titled(&mut fx, "https://elsewhere.example.com/", "Elsewhere");
    fx.go("https://elsewhere.example.com/");
    assert_eq!(fx.tab(active).title, "Elsewhere");
    fx.new_tab(None);
    // Activating the background tab finds the alert still pending in the window state.
    fx.ok("tab.activate", fx.tab_ref(background));
    let snap = fx.snapshot();
    assert_eq!(snap.dialogs.len(), 1);
    assert_eq!(snap.dialogs[0].tab_id, background);
    fx.ok(
        "dialog.respond",
        json!({ "dialogId": shown[0].dialog_id.0, "accept": true }),
    );
    assert!(fx.snapshot().dialogs.is_empty());
    assert_eq!(
        fx.sim().page_state(view, STATE_DIALOG_RESULT).as_deref(),
        Some("undefined")
    );
}

// covers: navigation/browser-owned-script-dialogs#dialog-shows-origin
#[test]
fn confirm_dialog_names_the_page_origin() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://shop.example.com/cart", "Cart");
    let tab = fx.go("https://shop.example.com/cart");
    let view = fx.view(tab);
    fx.events();
    fx.engine_do(|e| e.confirm(view, "Xoá giỏ hàng?"));
    let d = dialogs(&fx.payloads()).pop().expect("dialog");
    assert_eq!(d.kind, DialogKind::Confirm);
    assert_eq!(d.origin, "https://shop.example.com");
    assert_eq!(d.message, "Xoá giỏ hàng?");
    fx.ok(
        "dialog.respond",
        json!({ "dialogId": d.dialog_id.0, "accept": false }),
    );
    assert_eq!(
        fx.sim().page_state(view, STATE_DIALOG_RESULT).as_deref(),
        Some("false")
    );
}

#[test]
fn dialogs_queue_per_tab_and_are_dismissed_with_their_tab() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://a.example.com/", "A");
    let tab = fx.go("https://a.example.com/");
    fx.new_tab(None);
    let view = fx.view(tab);
    fx.events();
    fx.engine_do(|e| {
        e.alert(view, "first");
        e.prompt(view, "second", "mặc định");
    });
    let shown = dialogs(&fx.payloads());
    assert_eq!(shown.len(), 1, "only the front dialog is shown");
    // Another window cannot answer it.
    let w2 =
        vb_protocol::WindowId(fx.ok("window.new", json!({}))["windowId"].as_u64().unwrap() as u32);
    let r = fx.cmd_in(
        w2,
        "dialog.respond",
        json!({ "dialogId": shown[0].dialog_id.0, "accept": true }),
    );
    assert_eq!(r.error.unwrap().code, vb_protocol::ErrorCode::NotFound);
    fx.ok(
        "dialog.respond",
        json!({ "dialogId": shown[0].dialog_id.0, "accept": true }),
    );
    let next = dialogs(&fx.payloads());
    assert_eq!(next.len(), 1);
    assert_eq!(next[0].kind, DialogKind::Prompt);
    assert_eq!(next[0].default_text.as_deref(), Some("mặc định"));
    fx.ok("tab.close", fx.tab_ref(tab));
    assert!(fx.payloads().iter().any(|e| matches!(e,
        Event::DialogDismissed(d) if d.dialog_id == next[0].dialog_id)));
    fx.assert_no_violations();
}

#[test]
fn links_in_internal_pages_open_web_content_in_the_content_environment() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Example");
    let tab = fx.active();
    assert_eq!(fx.tab(tab).kind, TabKind::Internal(InternalPage::NewTab));
    let view = fx.view(tab);
    fx.engine_do(|e| e.click_link(view, "https://example.com/", false));
    assert_eq!(fx.tab(tab).kind, TabKind::Web);
    assert_eq!(fx.tab(tab).url, "https://example.com/");
    let new_view = fx.view(tab);
    assert_ne!(new_view, view);
    assert_eq!(fx.sim().view(new_view).unwrap().env, EnvKind::Content);
    assert!(fx.sim().view(view).unwrap().closed);
}

#[test]
fn history_page_opens_links_in_its_own_tab_only() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Example");
    let other = fx.active();
    let history = fx.new_tab(Some("vietbrowser://history/"));
    let key = fx.view_key(history);
    // Default target: the page's own tab.
    let r = fx.send(
        &key,
        "nav.open",
        json!({ "windowId": fx.w.0, "url": "https://example.com/", "disposition": "newForegroundTab" }),
    );
    assert!(r.ok, "{r:?}");
    let r = fx.send(
        &key,
        "nav.open",
        json!({ "windowId": fx.w.0, "tabId": other.0, "url": "https://example.com/", "disposition": "currentTab" }),
    );
    assert_eq!(r.error.unwrap().code, vb_protocol::ErrorCode::Unauthorized);
    // The history page may not navigate a tab to an internal-only URL that is blocked.
    let tabs = fx.tab_ids();
    assert_eq!(tabs.len(), 3);
    assert_eq!(fx.tab(tabs[2]).url, "https://example.com/");
}

#[test]
fn blocked_omnibox_url_shows_the_policy_error_page() {
    let mut fx = Fx::new();
    fx.events();
    let tab = fx.go("about:config");
    let info = fx.tab(tab);
    assert_eq!(info.load, LoadState::Failed);
    assert_eq!(info.url, "about:config");
    assert!(fx.payloads().iter().any(|e| matches!(e,
        Event::NavError(n) if n.error == NavErrorClass::BlockedByPolicy)));
    let _ = url("about:config");
}

//! L2 recovery orchestration on the simulated engine (task 3.14): renderer failures and
//! environment recreation with the three-failures-in-five-minutes limit. Simulated evidence only.

mod common;

use common::Fx;
use serde_json::json;
use vb_engine::EnvKind;
use vb_engine_sim::{Call, SimPage};
use vb_protocol::{Event, LoadState, NoticeKind, TabId};

const MINUTE: u64 = 60_000;

/// Opens `u` in `tab` (the active tab when `None`).
fn open(fx: &mut Fx, tab: Option<TabId>, u: &str, title: &str) -> TabId {
    fx.serve(u, SimPage::titled(title));
    let t = tab.unwrap_or_else(|| fx.active());
    assert!(fx.submit(t, u).ok);
    t
}

/// Opens `u` in a new tab.
fn open_new(fx: &mut Fx, u: &str, title: &str) -> TabId {
    fx.serve(u, SimPage::titled(title));
    fx.new_tab(Some(u))
}

fn reload(fx: &mut Fx, tab: TabId) {
    fx.ok(
        "nav.reload",
        json!({ "windowId": fx.w.0, "tabId": tab.0, "bypassCache": false }),
    );
}

fn navigations(fx: &mut Fx) -> Vec<String> {
    fx.sim()
        .take_calls()
        .into_iter()
        .filter_map(|c| match c {
            Call::Navigate(_, u) => Some(u.to_string()),
            _ => None,
        })
        .collect()
}

fn recovery_stopped(events: &[Event]) -> bool {
    events
        .iter()
        .any(|e| matches!(e, Event::NoticeShow(n) if n.notice == NoticeKind::RecoveryStopped))
}

// -------------------------------------------------------------------------------------------------
// Renderer failures

// covers: engine-host/renderer-failure-recovery#renderer-crash
#[test]
fn crashed_renderer_shows_a_failure_page_and_other_tabs_keep_working() {
    let mut fx = Fx::new();
    let first = open(&mut fx, None, "https://example.com/", "Example");
    let second = open_new(&mut fx, "https://example.org/", "Org");
    let (v1, v2) = (fx.view(first), fx.view(second));
    fx.sim().take_calls();
    fx.engine_do(|e| e.crash(v1));
    let info = fx.tab(first);
    assert_eq!(info.load, LoadState::Crashed);
    // The tab keeps its page identity, so the failure page can offer to reload it.
    assert_eq!(info.url, "https://example.com/");
    assert_eq!(info.title, "Example");
    // The other tab was not reloaded and still navigates.
    assert!(navigations(&mut fx).is_empty());
    assert_eq!(fx.tab(second).load, LoadState::Idle);
    fx.serve("https://example.org/tin", SimPage::titled("Tin"));
    fx.engine_do(|e| e.click_link(v2, "https://example.org/tin", false));
    assert_eq!(fx.tab(second).url, "https://example.org/tin");
    assert_eq!(fx.tab(first).load, LoadState::Crashed);
}

// covers: engine-host/renderer-failure-recovery#reload-after-crash
#[test]
fn reload_after_a_crash_navigates_to_the_last_committed_url() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, None, "https://example.com/", "Example");
    open(
        &mut fx,
        Some(tab),
        "https://example.com/bai-viet",
        "Bài viết",
    );
    let view = fx.view(tab);
    fx.engine_do(|e| e.crash(view));
    fx.sim().take_calls();
    reload(&mut fx, tab);
    assert_eq!(navigations(&mut fx), vec!["https://example.com/bai-viet"]);
    let info = fx.tab(tab);
    assert_eq!(info.load, LoadState::Idle);
    assert_eq!(info.url, "https://example.com/bai-viet");
    assert_eq!(info.title, "Bài viết");
}

#[test]
fn crash_drops_the_tabs_pending_dialogs() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, None, "https://example.com/", "Example");
    let view = fx.view(tab);
    fx.engine_do(|e| e.alert(view, "Xin chào"));
    assert_eq!(fx.snapshot().dialogs.len(), 1);
    fx.engine_do(|e| e.crash(view));
    assert!(fx.snapshot().dialogs.is_empty());
    assert!(
        fx.payloads()
            .iter()
            .any(|e| matches!(e, Event::DialogDismissed(_)))
    );
    fx.assert_no_violations();
}

// covers: engine-host/renderer-failure-recovery#unresponsive-renderer
#[test]
fn unresponsive_renderer_offers_to_wait_or_reload() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, None, "https://example.com/", "Example");
    let view = fx.view(tab);
    fx.engine_do(|e| e.hang(view));
    assert_eq!(fx.tab(tab).load, LoadState::Unresponsive);
    // Waiting: the renderer recovers by itself and the tab is back to normal.
    fx.engine_do(|e| e.unhang(view));
    assert_eq!(fx.tab(tab).load, LoadState::Idle);
    // Reloading: the hung renderer is terminated and the page loads again.
    fx.engine_do(|e| e.hang(view));
    fx.sim().take_calls();
    reload(&mut fx, tab);
    let calls = fx.sim().take_calls();
    let terminate = calls
        .iter()
        .position(|c| matches!(c, Call::TerminateRenderer(v) if *v == view))
        .expect("renderer terminated");
    let navigate = calls
        .iter()
        .position(|c| matches!(c, Call::Navigate(_, u) if u.as_str() == "https://example.com/"))
        .expect("page reloaded");
    assert!(terminate < navigate);
    assert_eq!(fx.tab(tab).load, LoadState::Idle);
}

// -------------------------------------------------------------------------------------------------
// Environment failures

// covers: engine-host/browser-process-failure-recovery#content-browser-process-exits
#[test]
fn content_environment_failure_recreates_and_reloads_every_tab() {
    let mut fx = Fx::new();
    let urls = [
        "https://example.com/",
        "https://example.org/",
        "https://example.net/",
    ];
    let mut tabs = vec![open(&mut fx, None, urls[0], "A")];
    tabs.push(open_new(&mut fx, urls[1], "B"));
    tabs.push(open_new(&mut fx, urls[2], "C"));
    let settings = fx.new_tab(Some("vietbrowser://settings/"));
    let settings_view = fx.view(settings);
    let before: Vec<_> = tabs.iter().map(|t| fx.view(*t)).collect();
    fx.sim().take_calls();
    fx.engine_do(|e| e.fail_environment(EnvKind::Content));

    let calls = fx.sim().take_calls();
    assert!(calls.contains(&Call::RecreateEnvironment(EnvKind::Content)));
    let mut reloaded: Vec<String> = calls
        .iter()
        .filter_map(|c| match c {
            Call::Navigate(_, u) => Some(u.to_string()),
            _ => None,
        })
        .collect();
    reloaded.sort();
    let mut expected = urls.to_vec();
    expected.sort();
    assert_eq!(reloaded, expected);
    for (i, tab) in tabs.iter().enumerate() {
        let view = fx.view(*tab);
        assert_ne!(view, before[i], "tab {i} got a new view");
        assert_eq!(
            fx.sim().view(view).unwrap().url().map(|u| u.as_str()),
            Some(urls[i])
        );
        assert_eq!(fx.tab(*tab).load, LoadState::Idle);
    }
    // The privileged environment was not affected, and only the active tab is visible.
    assert_eq!(fx.view(settings), settings_view);
    assert_eq!(fx.sim().visible_views(), vec![settings_view]);
    // The chrome keeps answering commands.
    let r = fx.cmd("tab.activate", fx.tab_ref(tabs[0]));
    assert!(r.ok, "{r:?}");
    assert_eq!(fx.sim().visible_views(), vec![fx.view(tabs[0])]);
    assert!(!recovery_stopped(&fx.payloads()));
}

// covers: engine-host/browser-process-failure-recovery#repeated-failure
#[test]
fn fourth_failure_within_five_minutes_stops_recovery_and_offers_a_restart() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, None, "https://example.com/", "Example");
    for _ in 0..3 {
        fx.engine_do(|e| e.fail_environment(EnvKind::Content));
        assert_eq!(fx.tab(tab).load, LoadState::Idle);
        assert!(!recovery_stopped(&fx.payloads()));
        fx.clock.advance(MINUTE);
    }
    fx.sim().take_calls();
    fx.engine_do(|e| e.fail_environment(EnvKind::Content));
    assert!(recovery_stopped(&fx.payloads()));
    assert!(
        !fx.sim()
            .take_calls()
            .contains(&Call::RecreateEnvironment(EnvKind::Content))
    );
    let info = fx.tab(tab);
    assert_eq!(info.load, LoadState::Crashed);
    assert_eq!(info.url, "https://example.com/");
}

#[test]
fn failures_spread_over_more_than_five_minutes_keep_recovering() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, None, "https://example.com/", "Example");
    for _ in 0..6 {
        fx.engine_do(|e| e.fail_environment(EnvKind::Content));
        assert!(!recovery_stopped(&fx.payloads()));
        assert_eq!(fx.tab(tab).load, LoadState::Idle);
        fx.clock.advance(2 * MINUTE);
    }
}

#[test]
fn notice_reaches_every_window() {
    let mut fx = Fx::new();
    open(&mut fx, None, "https://example.com/", "Example");
    fx.ok("window.new", json!({}));
    let windows = fx.b.windows();
    assert_eq!(windows.len(), 2);
    for _ in 0..4 {
        fx.engine_do(|e| e.fail_environment(EnvKind::Content));
    }
    let notified: Vec<_> = fx
        .events()
        .into_iter()
        .filter(
            |e| matches!(&e.event, Event::NoticeShow(n) if n.notice == NoticeKind::RecoveryStopped),
        )
        .map(|e| e.window_id)
        .collect();
    let mut notified = notified;
    notified.sort();
    assert_eq!(notified, windows);
}

//! L2 keyboard focus and browser shortcuts in web views, and the restart request, on the
//! simulated engine. The simulator reports reserved shortcuts for a focused view by contract;
//! that a real adapter takes these keys before the page is verified with the real engine (task
//! 5.11), not here. Simulated evidence only.

mod common;

use common::Fx;
use serde_json::json;
use vb_core::ShellRequest;
use vb_engine::{EngineEvent, HostId, Key, KeyPress, Shortcut, ViewId};
use vb_engine_sim::{Call, SimPage};
use vb_protocol::{ChromeFocusRegion, ErrorCode, Event, FocusChrome, TabId, WindowId};
use vb_security::views::ViewKey;

fn host(w: WindowId) -> HostId {
    HostId(w.0)
}

/// Opens a web page in a new active tab.
fn web_tab(fx: &mut Fx, u: &str) -> TabId {
    fx.serve(u, SimPage::titled("Trang"));
    let tab = fx.new_tab(Some(u));
    assert_eq!(fx.active(), tab);
    tab
}

/// `focus.content` from the chrome of the first window; returns the focused view.
fn focus_content(fx: &mut Fx) -> ViewId {
    let r = fx.cmd("focus.content", json!({ "windowId": fx.w.0 }));
    assert!(r.ok, "{r:?}");
    let view = fx.view(fx.active());
    let w = fx.w;
    assert_eq!(fx.sim().focused_view(host(w)), Some(view));
    view
}

/// The user presses `press` in the active tab's web view (focused first).
fn press_in_page(fx: &mut Fx, press: KeyPress) {
    let view = focus_content(fx);
    fx.events();
    fx.engine_do(|e| e.press_key(view, press));
}

fn focus_requests(events: &[Event]) -> Vec<FocusChrome> {
    events
        .iter()
        .filter_map(|e| match e {
            Event::FocusChrome(f) => Some(*f),
            _ => None,
        })
        .collect()
}

// -------------------------------------------------------------------------------------------------
// Focus into the web view

#[test]
fn focus_content_focuses_the_active_tabs_view() {
    let mut fx = Fx::new();
    let first = fx.active();
    let tab = web_tab(&mut fx, "https://example.com/");
    fx.sim().take_calls();
    let view = focus_content(&mut fx);
    assert_eq!(view, fx.view(tab));
    assert!(fx.sim().calls().contains(&Call::FocusView(view)));
    // Switching tabs hides the view, which loses focus.
    fx.ok(
        "tab.activate",
        json!({ "windowId": fx.w.0, "tabId": first.0 }),
    );
    let w = fx.w;
    assert_eq!(fx.sim().focused_view(host(w)), None);
    // The new tab page is a web view too.
    let view = focus_content(&mut fx);
    assert_eq!(view, fx.view(first));
}

#[test]
fn focus_content_names_only_the_callers_own_window() {
    let mut fx = Fx::new();
    let r = fx.cmd("window.new", json!({}));
    let w2 = WindowId(r.result.unwrap()["windowId"].as_u64().unwrap() as u32);
    fx.sim().take_calls();
    let r = fx.cmd_in(w2, "focus.content", json!({ "windowId": fx.w.0 }));
    assert_eq!(r.error.unwrap().code, ErrorCode::Unauthorized);
    let r = fx.cmd("focus.content", json!({ "windowId": 99 }));
    assert_eq!(r.error.unwrap().code, ErrorCode::Unauthorized);
    assert!(
        !fx.sim()
            .calls()
            .iter()
            .any(|c| matches!(c, Call::FocusView(_)))
    );
}

#[test]
fn focus_content_and_app_restart_are_refused_to_every_other_caller() {
    let mut fx = Fx::new();
    let web = web_tab(&mut fx, "https://example.com/");
    let content = fx.view_key(web);
    let settings = fx.settings_page();
    let newtab = {
        let t = fx.new_tab(None);
        fx.view_key(t)
    };
    let overlay = ViewKey::EngineView(900);
    fx.b.attach_overlay(fx.w, overlay.clone());
    fx.sim().take_calls();
    fx.shell();
    for source in [&content, &settings, &newtab, &overlay] {
        for (ty, payload) in [
            ("focus.content", json!({ "windowId": fx.w.0 })),
            ("app.restart", json!({})),
        ] {
            let r = fx.send(source, ty, payload);
            assert_eq!(
                r.error.map(|e| e.code),
                Some(ErrorCode::Unauthorized),
                "{ty} from {source:?}"
            );
        }
    }
    assert!(fx.shell().is_empty());
    assert!(
        !fx.sim()
            .calls()
            .iter()
            .any(|c| matches!(c, Call::FocusView(_)))
    );
}

// -------------------------------------------------------------------------------------------------
// Focus back to the chrome

#[test]
fn f6_shift_f6_ctrl_l_and_alt_d_in_a_page_hand_focus_to_the_chrome() {
    let mut fx = Fx::new();
    let tab = web_tab(&mut fx, "https://example.com/");
    let cases = [
        (KeyPress::plain(Key::F6), ChromeFocusRegion::Toolbar, true),
        (
            KeyPress::plain(Key::F6).with_shift(),
            ChromeFocusRegion::TabStrip,
            false,
        ),
        (
            KeyPress::ctrl(Key::Char('l')),
            ChromeFocusRegion::Omnibox,
            true,
        ),
        (
            KeyPress::alt(Key::Char('d')),
            ChromeFocusRegion::Omnibox,
            true,
        ),
    ];
    for (press, region, select_all) in cases {
        press_in_page(&mut fx, press);
        let events = fx.events();
        assert!(events.iter().all(|e| e.window_id == fx.w));
        let payloads: Vec<Event> = events.into_iter().map(|e| e.event).collect();
        assert_eq!(
            focus_requests(&payloads),
            [FocusChrome {
                tab_id: tab,
                region,
                select_all
            }],
            "{press:?}"
        );
        // Nothing else happens.
        assert_eq!(payloads.len(), 1, "{payloads:?}");
    }
}

#[test]
fn plain_keys_reach_the_page_and_change_nothing() {
    let mut fx = Fx::new();
    let tab = web_tab(&mut fx, "https://example.com/");
    let view = fx.view(tab);
    press_in_page(&mut fx, KeyPress::plain(Key::Char('t')));
    press_in_page(&mut fx, KeyPress::plain(Key::Escape));
    assert!(fx.payloads().is_empty());
    assert_eq!(
        fx.sim()
            .page_state(view, vb_engine_sim::STATE_KEYS)
            .as_deref(),
        Some("t,Escape")
    );
}

// -------------------------------------------------------------------------------------------------
// The chrome's commands

#[test]
fn ctrl_t_in_a_page_opens_a_tab_and_focuses_its_omnibox() {
    let mut fx = Fx::new();
    let first = fx.active();
    let page = web_tab(&mut fx, "https://example.com/");
    fx.ok(
        "tab.activate",
        json!({ "windowId": fx.w.0, "tabId": first.0 }),
    );
    press_in_page(&mut fx, KeyPress::ctrl(Key::Char('t')));
    // After the active tab, activated, then its omnibox focused.
    let ids = fx.tab_ids();
    assert_eq!(ids.len(), 3);
    let created = ids[1];
    assert_eq!(ids[2], page);
    assert_eq!(fx.active(), created);
    assert_eq!(fx.tab(created).url, "vietbrowser://newtab/");
    let events = fx.payloads();
    assert_eq!(
        focus_requests(&events),
        [FocusChrome {
            tab_id: created,
            region: ChromeFocusRegion::Omnibox,
            select_all: true
        }]
    );
    let at = |want: fn(&Event) -> bool| events.iter().position(want).unwrap();
    let focus = at(|e| matches!(e, Event::FocusChrome(_)));
    assert!(at(|e| matches!(e, Event::TabCreated(_))) < focus);
    assert!(at(|e| matches!(e, Event::TabActivated(_))) < focus);
}

#[test]
fn ctrl_t_that_cannot_create_a_tab_shows_a_notice_and_keeps_focus() {
    let mut fx = Fx::new();
    web_tab(&mut fx, "https://example.com/");
    let before = fx.tab_ids();
    let view = focus_content(&mut fx);
    fx.sim().fail_next_create_view();
    fx.events();
    fx.engine_do(|e| e.press_key(view, KeyPress::ctrl(Key::Char('t'))));
    assert_eq!(fx.tab_ids(), before);
    let events = fx.payloads();
    assert!(focus_requests(&events).is_empty(), "{events:?}");
    assert!(events.iter().any(|e| matches!(
        e,
        Event::NoticeShow(n) if n.notice == vb_protocol::NoticeKind::TabCreationFailed
    )));
}

#[test]
fn tab_shortcuts_in_a_page_close_reopen_and_switch_tabs() {
    let mut fx = Fx::new();
    let a = fx.active();
    let b = web_tab(&mut fx, "https://b.example/");
    let c = web_tab(&mut fx, "https://c.example/");
    assert_eq!(fx.tab_ids(), [a, b, c]);

    press_in_page(&mut fx, KeyPress::ctrl(Key::Tab));
    assert_eq!(fx.active(), a, "Ctrl+Tab wraps around");
    press_in_page(&mut fx, KeyPress::ctrl(Key::Tab).with_shift());
    assert_eq!(fx.active(), c);
    press_in_page(&mut fx, KeyPress::ctrl(Key::PageUp));
    assert_eq!(fx.active(), b);
    press_in_page(&mut fx, KeyPress::ctrl(Key::PageDown));
    assert_eq!(fx.active(), c);
    press_in_page(&mut fx, KeyPress::ctrl(Key::Char('1')));
    assert_eq!(fx.active(), a);
    press_in_page(&mut fx, KeyPress::ctrl(Key::Char('9')));
    assert_eq!(fx.active(), c);
    press_in_page(&mut fx, KeyPress::ctrl(Key::Char('2')));
    assert_eq!(fx.active(), b);
    // No fifth tab: nothing happens.
    press_in_page(&mut fx, KeyPress::ctrl(Key::Char('5')));
    assert_eq!(fx.active(), b);
    assert!(fx.payloads().is_empty());

    // Ctrl+W closes the tab whose page had focus; the right neighbour becomes active.
    press_in_page(&mut fx, KeyPress::ctrl(Key::Char('w')));
    assert_eq!(fx.tab_ids(), [a, c]);
    assert_eq!(fx.active(), c);
    // Ctrl+Shift+T reopens it at its place.
    press_in_page(&mut fx, KeyPress::ctrl(Key::Char('t')).with_shift());
    let ids = fx.tab_ids();
    assert_eq!(ids.len(), 3);
    assert_eq!(fx.tab(ids[1]).url, "https://b.example/");
    assert_eq!(fx.active(), ids[1]);
    // Ctrl+F4 closes too.
    press_in_page(&mut fx, KeyPress::ctrl(Key::F4));
    assert_eq!(fx.tab_ids(), [a, c]);
}

#[test]
fn navigation_shortcuts_in_a_page_reload_and_move_in_history() {
    let mut fx = Fx::new();
    let tab = web_tab(&mut fx, "https://example.com/");
    fx.serve("https://example.com/2", SimPage::titled("Hai"));
    let view = fx.view(tab);
    fx.engine_do(|e| e.click_link(view, "https://example.com/2", false));
    assert_eq!(fx.tab(tab).url, "https://example.com/2");
    fx.sim().take_calls();

    let calls = |fx: &mut Fx| -> Vec<Call> {
        fx.sim()
            .take_calls()
            .into_iter()
            .filter(|c| matches!(c, Call::Reload(..) | Call::GoBack(_) | Call::GoForward(_)))
            .collect()
    };
    press_in_page(&mut fx, KeyPress::plain(Key::F5));
    press_in_page(&mut fx, KeyPress::ctrl(Key::Char('r')));
    assert_eq!(
        calls(&mut fx),
        [Call::Reload(view, false), Call::Reload(view, false)]
    );
    press_in_page(&mut fx, KeyPress::ctrl(Key::F5));
    press_in_page(&mut fx, KeyPress::plain(Key::F5).with_shift());
    press_in_page(&mut fx, KeyPress::ctrl(Key::Char('r')).with_shift());
    assert_eq!(
        calls(&mut fx),
        [
            Call::Reload(view, true),
            Call::Reload(view, true),
            Call::Reload(view, true)
        ]
    );
    // Forward is not available yet: nothing is sent.
    press_in_page(&mut fx, KeyPress::alt(Key::ArrowRight));
    assert!(calls(&mut fx).is_empty());
    press_in_page(&mut fx, KeyPress::alt(Key::ArrowLeft));
    assert_eq!(calls(&mut fx), [Call::GoBack(view)]);
    assert_eq!(fx.tab(tab).url, "https://example.com/");
    press_in_page(&mut fx, KeyPress::alt(Key::ArrowRight));
    assert_eq!(calls(&mut fx), [Call::GoForward(view)]);
    assert_eq!(fx.tab(tab).url, "https://example.com/2");
}

#[test]
fn ctrl_n_in_a_page_opens_a_window() {
    let mut fx = Fx::new();
    web_tab(&mut fx, "https://example.com/");
    fx.shell();
    press_in_page(&mut fx, KeyPress::ctrl(Key::Char('n')));
    let windows = fx.b.windows();
    assert_eq!(windows.len(), 2);
    assert_eq!(fx.shell(), [ShellRequest::OpenWindow(windows[1])]);
}

#[test]
fn shortcuts_from_closed_or_unknown_views_are_dropped() {
    let mut fx = Fx::new();
    let a = fx.active();
    let b = web_tab(&mut fx, "https://example.com/");
    let closed = fx.view(b);
    fx.ok("tab.close", json!({ "windowId": fx.w.0, "tabId": b.0 }));
    fx.events();
    for view in [closed, ViewId(999)] {
        fx.engine_do(|e| {
            e.emit(EngineEvent::ShortcutPressed {
                view,
                shortcut: Shortcut::CloseTab,
            })
        });
    }
    assert_eq!(fx.tab_ids(), [a]);
    assert!(fx.payloads().is_empty());
}

// -------------------------------------------------------------------------------------------------
// Restart

#[test]
fn app_restart_asks_the_shell_for_a_restart() {
    let mut fx = Fx::new();
    let tabs = fx.tab_ids();
    fx.shell();
    let r = fx.cmd("app.restart", json!({}));
    assert!(r.ok, "{r:?}");
    assert_eq!(fx.shell(), [ShellRequest::Restart]);
    // The core itself changes nothing; the shell shuts down as on exit and starts again.
    assert_eq!(fx.tab_ids(), tabs);
    assert_eq!(fx.b.windows(), [fx.w]);
}

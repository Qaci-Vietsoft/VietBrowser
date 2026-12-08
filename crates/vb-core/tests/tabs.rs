//! L2 tab management on the simulated engine (tasks 3.4-3.6). No real engine is needed; the
//! results are simulated evidence of the core's tab logic.

mod common;

use common::{Fx, url};
use serde_json::json;
use vb_engine::{EngineEvent, EnvKind, Frame, NavId, PermissionKind};
use vb_engine_sim::{STATE_MESSAGE, SimPage, Stall};
use vb_protocol::{
    ErrorCode, Event, InternalPage, LoadState, NoticeKind, SecurityState, TabId, TabKind, WindowId,
};

fn titled(fx: &mut Fx, u: &str, title: &str) {
    fx.serve(u, SimPage::titled(title));
}

// covers: tab-management/create-tab#new-tab-command
// covers: engine-host/engine-abstraction-for-testing#tab-behavior-tested-without-the-real-engine
#[test]
fn new_tab_opens_after_the_active_tab_and_is_activated() {
    let mut fx = Fx::new();
    let a = fx.active();
    let b = fx.new_tab(None);
    fx.ok("tab.activate", fx.tab_ref(a));
    fx.events();
    let new = fx.new_tab(None);
    assert_eq!(fx.tab_ids(), [a, new, b]);
    assert_eq!(fx.active(), new);
    let info = fx.tab(new);
    assert_eq!(info.kind, TabKind::Internal(InternalPage::NewTab));
    assert_eq!(info.url, "vietbrowser://newtab/");
    let events = fx.payloads();
    assert!(matches!(&events[0], Event::TabCreated(c) if c.index == 1 && c.tab.tab_id == new));
    assert!(
        events
            .iter()
            .any(|e| matches!(e, Event::TabActivated(t) if t.tab_id == new))
    );
    fx.assert_no_violations();
}

// covers: tab-management/create-tab#new-tab-creation-fails
#[test]
fn failed_view_creation_leaves_no_tab_and_shows_a_notice() {
    let mut fx = Fx::new();
    let before = fx.tab_ids();
    fx.events();
    fx.sim().fail_next_create_view();
    let r = fx.cmd("tab.create", json!({ "windowId": fx.w.0 }));
    assert!(!r.ok);
    assert_eq!(r.error.unwrap().code, ErrorCode::Engine);
    assert_eq!(fx.tab_ids(), before);
    let events = fx.payloads();
    assert!(
        events.iter().any(
            |e| matches!(e, Event::NoticeShow(n) if n.notice == NoticeKind::TabCreationFailed)
        )
    );
    assert!(!events.iter().any(|e| matches!(e, Event::TabCreated(_))));
}

// covers: tab-management/tab-identity-and-state#state-updates-on-navigation
#[test]
fn finished_load_updates_title_favicon_url_and_security() {
    let mut fx = Fx::new();
    fx.serve(
        "https://example.com/",
        SimPage::titled("Example Domain").with_favicon(url("https://example.com/favicon.ico")),
    );
    let tab = fx.go("https://example.com/");
    let info = fx.tab(tab);
    assert_eq!(info.url, "https://example.com/");
    assert_eq!(info.title, "Example Domain");
    assert_eq!(
        info.favicon_url.as_deref(),
        Some("https://example.com/favicon.ico")
    );
    assert_eq!(info.security, SecurityState::Secure);
    assert_eq!(info.load, LoadState::Idle);
    assert_eq!(info.kind, TabKind::Web);
    // The chrome learned all of it from events.
    let updates: Vec<_> = fx
        .payloads()
        .into_iter()
        .filter_map(|e| match e {
            Event::TabUpdated(u) if u.tab_id == tab => Some(u),
            _ => None,
        })
        .collect();
    assert!(
        updates
            .iter()
            .any(|u| u.url.as_deref() == Some("https://example.com/"))
    );
    assert!(
        updates
            .iter()
            .any(|u| u.title.as_deref() == Some("Example Domain"))
    );
    assert!(updates.iter().any(|u| u.favicon_url.is_some()));
    assert!(
        updates
            .iter()
            .any(|u| u.security == Some(SecurityState::Secure))
    );
    assert_eq!(updates.last().unwrap().load, Some(LoadState::Idle));
}

// covers: tab-management/tab-identity-and-state#missing-title
#[test]
fn page_without_title_shows_its_host() {
    let mut fx = Fx::new();
    fx.serve("https://no-title.example.com/page", SimPage::untitled());
    let tab = fx.go("https://no-title.example.com/page");
    assert_eq!(fx.tab(tab).title, "no-title.example.com");
}

// covers: tab-management/activate-tab#switch-tab-preserves-omnibox-edits
#[test]
fn omnibox_draft_survives_switching_tabs() {
    let mut fx = Fx::new();
    let a = fx.active();
    let b = fx.new_tab(None);
    fx.ok("tab.activate", fx.tab_ref(a));
    fx.ok(
        "omnibox.query",
        json!({ "windowId": fx.w.0, "tabId": a.0, "queryId": 1, "text": "thời tiết", "cursor": 9, "allowInline": true }),
    );
    fx.ok("tab.activate", fx.tab_ref(b));
    assert_eq!(fx.tab(b).omnibox_draft, None);
    fx.ok("tab.activate", fx.tab_ref(a));
    assert_eq!(fx.tab(a).omnibox_draft.as_deref(), Some("thời tiết"));
    assert_eq!(fx.active(), a);
}

// covers: engine-host/web-view-per-tab#only-active-tab-is-visible
#[test]
fn only_the_active_tab_view_is_visible() {
    let mut fx = Fx::new();
    let first = fx.active();
    let second = fx.new_tab(None);
    let third = fx.new_tab(None);
    assert_eq!(fx.tab_ids(), [first, second, third]);
    fx.ok("tab.activate", fx.tab_ref(second));
    let visible = fx.sim().visible_views();
    assert_eq!(visible, [fx.view(second)]);
}

// covers: tab-management/reorder-tabs#drag-reorder
#[test]
fn moving_a_tab_keeps_the_active_tab() {
    let mut fx = Fx::new();
    let a = fx.active();
    let b = fx.new_tab(None);
    let c = fx.new_tab(None);
    fx.ok("tab.activate", fx.tab_ref(b));
    fx.events();
    fx.ok(
        "tab.move",
        json!({ "windowId": fx.w.0, "tabId": c.0, "toIndex": 0 }),
    );
    assert_eq!(fx.tab_ids(), [c, a, b]);
    assert_eq!(fx.active(), b);
    assert!(matches!(&fx.payloads()[..], [Event::TabMoved(m)] if m.tab_id == c && m.to_index == 0));
    let r = fx.cmd(
        "tab.move",
        json!({ "windowId": fx.w.0, "tabId": c.0, "toIndex": 3 }),
    );
    assert_eq!(r.error.unwrap().field.as_deref(), Some("toIndex"));
}

fn three_tabs(fx: &mut Fx) -> (TabId, TabId, TabId) {
    let a = fx.active();
    let b = fx.new_tab(None);
    let c = fx.new_tab(None);
    (a, b, c)
}

// covers: tab-management/close-tab#close-active-middle-tab
#[test]
fn closing_the_active_middle_tab_activates_its_right_neighbour() {
    let mut fx = Fx::new();
    let (a, b, c) = three_tabs(&mut fx);
    fx.ok("tab.activate", fx.tab_ref(b));
    fx.ok("tab.close", fx.tab_ref(b));
    assert_eq!(fx.tab_ids(), [a, c]);
    assert_eq!(fx.active(), c);
}

// covers: tab-management/close-tab#close-rightmost-active-tab
#[test]
fn closing_the_rightmost_active_tab_activates_its_left_neighbour() {
    let mut fx = Fx::new();
    let (a, b, c) = three_tabs(&mut fx);
    assert_eq!(fx.active(), c);
    fx.ok("tab.close", fx.tab_ref(c));
    assert_eq!(fx.tab_ids(), [a, b]);
    assert_eq!(fx.active(), b);
    // Closing an inactive tab leaves the active one alone.
    fx.ok("tab.close", fx.tab_ref(a));
    assert_eq!(fx.active(), b);
}

// covers: browser-shell/browser-windows#close-last-tab
#[test]
fn closing_the_last_tab_closes_the_window() {
    let mut fx = Fx::new();
    let tab = fx.active();
    fx.events();
    fx.shell();
    fx.ok("tab.close", fx.tab_ref(tab));
    let events = fx.payloads();
    assert!(matches!(events.last(), Some(Event::WindowClosing(_))));
    assert_eq!(fx.shell(), [vb_core::ShellRequest::CloseWindow(fx.w)]);
    assert!(fx.b.windows().is_empty());
    // The closed window's chrome can no longer send commands.
    let r = fx.cmd("window.snapshot", json!({ "windowId": fx.w.0 }));
    assert_eq!(r.error.unwrap().code, ErrorCode::Unauthorized);
}

// covers: browser-shell/browser-windows#open-new-window
#[test]
fn new_window_command_opens_a_window_with_a_new_tab_page() {
    let mut fx = Fx::new();
    fx.shell();
    let r = fx.ok("window.new", json!({}));
    let w = WindowId(r["windowId"].as_u64().unwrap() as u32);
    assert_eq!(fx.shell(), [vb_core::ShellRequest::OpenWindow(w)]);
    let snap = fx.snapshot_of(w);
    assert_eq!(snap.tabs.len(), 1);
    assert_eq!(snap.tabs[0].kind, TabKind::Internal(InternalPage::NewTab));
    assert_eq!(snap.active_tab_id, snap.tabs[0].tab_id);
    assert_eq!(fx.b.windows(), [fx.w, w]);
}

// covers: tab-management/reopen-closed-tab#reopen
#[test]
fn closed_tab_reopens_at_its_page_and_position() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://p.example.com/", "P");
    let (a, b, c) = three_tabs(&mut fx);
    fx.ok("tab.activate", fx.tab_ref(b));
    fx.go("https://p.example.com/");
    fx.ok("tab.close", fx.tab_ref(b));
    assert_eq!(fx.tab_ids(), [a, c]);
    let r = fx.ok("tab.reopenClosed", json!({ "windowId": fx.w.0 }));
    let reopened = TabId(r["tabId"].as_u64().unwrap() as u32);
    assert_eq!(fx.tab_ids(), [a, reopened, c]);
    assert_eq!(fx.active(), reopened);
    let info = fx.tab(reopened);
    assert_eq!(info.url, "https://p.example.com/");
    assert_eq!(info.title, "P");
}

// covers: tab-management/reopen-closed-tab#nothing-to-reopen
#[test]
fn reopen_with_nothing_closed_does_nothing() {
    let mut fx = Fx::new();
    let before = fx.tab_ids();
    fx.events();
    let r = fx.cmd("tab.reopenClosed", json!({ "windowId": fx.w.0 }));
    assert!(r.ok && r.error.is_none());
    assert_eq!(fx.tab_ids(), before);
    assert!(fx.payloads().is_empty());
}

// covers: tab-management/reopen-closed-tab#internal-page-in-closed-list
#[test]
fn closed_settings_page_reopens_in_the_privileged_environment() {
    let mut fx = Fx::new();
    let settings = fx.new_tab(Some("vietbrowser://settings/"));
    assert_eq!(
        fx.tab(settings).kind,
        TabKind::Internal(InternalPage::Settings)
    );
    fx.ok("tab.close", fx.tab_ref(settings));
    let r = fx.ok("tab.reopenClosed", json!({ "windowId": fx.w.0 }));
    let reopened = TabId(r["tabId"].as_u64().unwrap() as u32);
    assert_eq!(
        fx.tab(reopened).kind,
        TabKind::Internal(InternalPage::Settings)
    );
    assert_eq!(fx.tab(reopened).url, "vietbrowser://settings/");
    let view = fx.view(reopened);
    assert_eq!(fx.sim().view(view).unwrap().env, EnvKind::Chrome);
    // Its caller context is the settings page.
    let ctx = fx.b.views().context_for(&fx.view_key(reopened)).unwrap();
    assert_eq!(ctx.page, Some(InternalPage::Settings));
}

#[test]
fn closed_list_keeps_twenty_five_tabs() {
    let mut fx = Fx::new();
    for i in 0..30 {
        let u = format!("https://site{i}.example.com/");
        titled(&mut fx, &u, "x");
        let t = fx.new_tab(Some(&u));
        fx.ok("tab.close", fx.tab_ref(t));
    }
    let mut reopened = Vec::new();
    loop {
        let r = fx.ok("tab.reopenClosed", json!({ "windowId": fx.w.0 }));
        if r.is_null() {
            break;
        }
        reopened.push(fx.tab(TabId(r["tabId"].as_u64().unwrap() as u32)).url);
    }
    assert_eq!(reopened.len(), 25);
    assert_eq!(reopened[0], "https://site29.example.com/");
}

// covers: tab-management/new-window-requests-from-pages#link-with-new-window-target
#[test]
fn link_with_new_window_target_opens_a_tab_to_the_right() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://a.example.com/", "A");
    titled(&mut fx, "https://b.example.com/", "B");
    let first = fx.active();
    let opener = fx.new_tab(Some("https://a.example.com/"));
    let last = fx.new_tab(None);
    fx.ok("tab.activate", fx.tab_ref(opener));
    let view = fx.view(opener);
    fx.engine_do(|e| e.click_link(view, "https://b.example.com/", true));
    let ids = fx.tab_ids();
    assert_eq!(ids.len(), 4);
    assert_eq!((ids[0], ids[1], ids[3]), (first, opener, last));
    let popup = ids[2];
    assert_eq!(fx.active(), popup);
    let info = fx.tab(popup);
    assert_eq!(info.url, "https://b.example.com/");
    assert_eq!(info.title, "B");
    assert_eq!(info.opener_tab_id, Some(opener));
    fx.assert_no_violations();
}

// covers: tab-management/new-window-requests-from-pages#opener-relationship-preserved
#[test]
fn popup_keeps_its_opener_relationship() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://app.example.com/", "App");
    titled(&mut fx, "https://login.example.com/", "Sign in");
    let opener = fx.go("https://app.example.com/");
    let view = fx.view(opener);
    // A click runs script that opens the sign-in popup.
    fx.engine_do(|e| e.window_open(view, "https://login.example.com/", true));
    let popup = fx.active();
    assert_ne!(popup, opener);
    assert_eq!(fx.tab(popup).opener_tab_id, Some(opener));
    let popup_view = fx.view(popup);
    fx.engine_do(|e| e.post_message_to_opener(popup_view, "signed-in"));
    assert_eq!(
        fx.sim().page_state(view, STATE_MESSAGE).as_deref(),
        Some("signed-in")
    );
    // Closing the opener ends the relationship.
    fx.ok("tab.close", fx.tab_ref(opener));
    assert_eq!(fx.tab(popup).opener_tab_id, None);
    fx.assert_no_violations();
}

// covers: tab-management/new-window-requests-from-pages#popup-without-user-gesture
#[test]
fn popup_without_gesture_is_blocked_with_an_indicator() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://ads.example.com/", "Ads");
    let tab = fx.go("https://ads.example.com/");
    let before = fx.tab_ids();
    let view = fx.view(tab);
    fx.events();
    fx.engine_do(|e| e.window_open(view, "https://popup.example.com/", false));
    assert_eq!(fx.tab_ids(), before);
    assert!(fx.tab(tab).popup_blocked);
    let events = fx.payloads();
    assert!(
        events
            .iter()
            .any(|e| matches!(e, Event::PopupBlocked(t) if t.tab_id == tab))
    );
    assert_eq!(fx.sim().pending_requests().new_windows, 0);
    assert_eq!(
        fx.sim()
            .page_state(view, vb_engine_sim::STATE_POPUP)
            .as_deref(),
        Some("blocked")
    );
    // The indicator belongs to the page: a new document clears it.
    fx.go("https://ads.example.com/");
    assert!(!fx.tab(tab).popup_blocked);
}

// covers: tab-management/close-tab#page-blocks-unload
#[test]
fn before_unload_confirmation_gates_closing() {
    let mut fx = Fx::new();
    fx.serve(
        "https://form.example.com/",
        SimPage::titled("Form").with_before_unload(),
    );
    let tab = fx.go("https://form.example.com/");
    fx.new_tab(None);
    fx.events();
    fx.ok("tab.close", fx.tab_ref(tab));
    // A browser-owned confirmation, and the tab is still open.
    let dialog = fx
        .payloads()
        .into_iter()
        .find_map(|e| match e {
            Event::DialogShow(d) => Some(d),
            _ => None,
        })
        .expect("dialog shown");
    assert_eq!(dialog.kind, vb_protocol::DialogKind::BeforeUnload);
    assert_eq!(dialog.tab_id, tab);
    assert!(fx.tab_ids().contains(&tab));
    // Stay: the tab remains.
    fx.ok(
        "dialog.respond",
        json!({ "dialogId": dialog.dialog_id.0, "accept": false }),
    );
    assert!(fx.tab_ids().contains(&tab));
    // Close again and leave: the tab closes.
    fx.ok("tab.close", fx.tab_ref(tab));
    let dialog = fx
        .payloads()
        .into_iter()
        .find_map(|e| match e {
            Event::DialogShow(d) => Some(d),
            _ => None,
        })
        .expect("dialog shown again");
    fx.ok(
        "dialog.respond",
        json!({ "dialogId": dialog.dialog_id.0, "accept": true }),
    );
    assert!(!fx.tab_ids().contains(&tab));
    fx.assert_no_violations();
}

// covers: engine-host/engine-events-are-normalized#title-change-reaches-the-tab-model
#[test]
fn title_change_reaches_the_tab_model() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Before");
    let tab = fx.go("https://example.com/");
    let view = fx.view(tab);
    fx.events();
    fx.engine_do(|e| e.set_title(view, "Sau khi đổi"));
    let events = fx.payloads();
    assert!(matches!(
        &events[..],
        [Event::TabUpdated(u)] if u.tab_id == tab && u.title.as_deref() == Some("Sau khi đổi")
    ));
    assert_eq!(fx.tab(tab).title, "Sau khi đổi");
}

// covers: engine-host/engine-events-are-normalized#event-after-tab-closure-is-dropped
#[test]
fn late_event_after_tab_closure_is_dropped() {
    let mut fx = Fx::new();
    fx.serve(
        "https://slow.example.com/",
        SimPage::titled("Slow").stalled(Stall::BeforeCommit),
    );
    let keep = fx.active();
    let tab = fx.new_tab(None);
    fx.go("https://slow.example.com/");
    assert_eq!(fx.tab(tab).load, LoadState::Loading);
    let view = fx.view(tab);
    fx.ok("tab.close", fx.tab_ref(tab));
    let before = fx.snapshot();
    fx.events();
    // The engine delivers late events for the closed view.
    fx.engine_do(|e| {
        e.emit(EngineEvent::NavigationCommitted {
            view,
            nav: NavId(99),
            url: url("https://slow.example.com/"),
            frame: Frame::Main,
            is_same_document: false,
        });
        e.emit(EngineEvent::TitleChanged {
            view,
            title: "late".into(),
        });
        e.emit(EngineEvent::PermissionRequested {
            view,
            request: vb_engine::RequestId(500),
            origin: "https://slow.example.com".into(),
            embedding_origin: None,
            kind: PermissionKind::Camera,
        });
    });
    assert!(fx.payloads().is_empty());
    let after = fx.snapshot();
    assert_eq!(after.tabs, before.tabs);
    assert_eq!(fx.tab_ids(), [keep]);
}

// covers: engine-host/web-view-per-tab#view-released-on-close
#[test]
fn closing_a_tab_releases_its_view() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Example");
    fx.new_tab(None);
    let tab = fx.go("https://example.com/");
    let view = fx.view(tab);
    fx.ok("tab.close", fx.tab_ref(tab));
    assert!(fx.sim().view(view).unwrap().closed);
    assert!(!fx.sim().live_views().contains(&view));
    assert_eq!(fx.b.view_tab(view), None);
    // Nothing more is delivered for it: page actions on the released view produce no events.
    fx.events();
    fx.engine_do(|e| {
        e.set_title(view, "ghost");
        e.alert(view, "ghost");
    });
    assert!(fx.payloads().is_empty());
    assert!(
        fx.b.views()
            .context_for(&vb_security::views::ViewKey::EngineView(view.0))
            .is_none()
    );
}

#[test]
fn events_carry_increasing_seq_and_the_snapshot_reports_the_last() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Example");
    fx.go("https://example.com/");
    fx.new_tab(None);
    // Fx::collect asserts that every window's seq increases by one; the snapshot names the last.
    let snap = fx.ok("window.snapshot", json!({ "windowId": fx.w.0 }));
    let last = fx.events().last().map(|e| e.seq);
    assert_eq!(snap["seq"].as_u64(), last);
    let w2 = fx.ok("window.new", json!({}));
    let w2 = WindowId(w2["windowId"].as_u64().unwrap() as u32);
    let first_w2 = fx.events().into_iter().find(|e| e.window_id == w2).unwrap();
    assert_eq!(first_w2.seq, 1, "each window has its own sequence");
}

#[test]
fn window_close_closes_every_tab() {
    let mut fx = Fx::new();
    fx.new_tab(None);
    fx.new_tab(None);
    let w2 = WindowId(fx.ok("window.new", json!({}))["windowId"].as_u64().unwrap() as u32);
    fx.shell();
    fx.ok("window.close", json!({ "windowId": fx.w.0 }));
    assert_eq!(fx.b.windows(), [w2]);
    assert_eq!(fx.shell(), [vb_core::ShellRequest::CloseWindow(fx.w)]);
}

#[test]
fn commands_naming_other_windows_or_unknown_tabs_are_rejected() {
    let mut fx = Fx::new();
    let tab = fx.active();
    let w2 = WindowId(fx.ok("window.new", json!({}))["windowId"].as_u64().unwrap() as u32);
    // The first window's chrome cannot target the second window.
    let r = fx.cmd("tab.create", json!({ "windowId": w2.0 }));
    assert_eq!(r.error.unwrap().code, ErrorCode::Unauthorized);
    // A tab of another window, named through the right window id, is not found.
    let r = fx.cmd_in(
        w2,
        "tab.activate",
        json!({ "windowId": w2.0, "tabId": tab.0 }),
    );
    assert_eq!(r.error.unwrap().code, ErrorCode::NotFound);
    let r = fx.cmd("tab.close", json!({ "windowId": fx.w.0, "tabId": 999 }));
    assert_eq!(r.error.unwrap().code, ErrorCode::NotFound);
    // Web content has no command channel at all.
    let tab = fx.new_tab(Some("https://example.com/"));
    let content = fx.view_key(tab);
    let r = fx.send(&content, "tab.create", json!({ "windowId": fx.w.0 }));
    assert_eq!(r.error.unwrap().code, ErrorCode::Unauthorized);
}

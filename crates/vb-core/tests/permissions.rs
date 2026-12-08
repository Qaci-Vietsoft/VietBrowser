//! L2 site permissions on the simulated engine (task 3.12): deny by default, the blocked
//! indicator and origin scoping. Simulated evidence only.

mod common;

use common::Fx;
use vb_engine::PermissionDecision;
use vb_engine_sim::{Call, SimPage, state_permission};
use vb_protocol::{BlockedPermission, ErrorCode, Event, PermissionKind, TabId};

const ALL_KINDS: [PermissionKind; 9] = [
    PermissionKind::Camera,
    PermissionKind::Microphone,
    PermissionKind::Geolocation,
    PermissionKind::Notifications,
    PermissionKind::ClipboardRead,
    PermissionKind::MidiSysex,
    PermissionKind::WindowManagement,
    PermissionKind::LocalFonts,
    PermissionKind::Other,
];

fn open(fx: &mut Fx, u: &str) -> TabId {
    fx.serve(u, SimPage::titled("Trang"));
    fx.go(u)
}

fn blocked_events(events: &[Event]) -> Vec<BlockedPermission> {
    events
        .iter()
        .filter_map(|e| match e {
            Event::PermissionBlocked(b) => Some(b.permission.clone()),
            _ => None,
        })
        .collect()
}

fn page_result(fx: &mut Fx, tab: TabId, kind: PermissionKind) -> Option<String> {
    let view = fx.view(tab);
    fx.sim().page_state(view, &state_permission(kind))
}

fn blocked(origin: &str, kind: PermissionKind) -> BlockedPermission {
    BlockedPermission {
        kind,
        origin: origin.to_owned(),
        embedding_origin: None,
    }
}

// covers: site-permissions/deny-sensitive-permissions-by-default#camera-request
#[test]
fn camera_request_is_denied_with_the_standard_result() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, "https://example.com/");
    let view = fx.view(tab);
    fx.sim().take_calls();
    fx.engine_do(|e| e.request_permission(view, PermissionKind::Camera));
    assert_eq!(
        page_result(&mut fx, tab, PermissionKind::Camera).as_deref(),
        Some("denied")
    );
    assert!(
        fx.sim()
            .take_calls()
            .iter()
            .any(|c| matches!(c, Call::RespondPermission(_, PermissionDecision::Deny)))
    );
    fx.assert_no_violations();
}

#[test]
fn every_sensitive_kind_is_denied() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, "https://example.com/");
    let view = fx.view(tab);
    for kind in ALL_KINDS {
        fx.engine_do(|e| e.request_permission(view, kind));
        assert_eq!(
            page_result(&mut fx, tab, kind).as_deref(),
            Some("denied"),
            "{kind:?}"
        );
    }
    assert_eq!(fx.tab(tab).blocked.len(), ALL_KINDS.len());
}

// covers: site-permissions/deny-sensitive-permissions-by-default#unknown-permission-kind
#[test]
fn unrecognized_permission_kind_is_denied() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, "https://example.com/");
    let view = fx.view(tab);
    fx.engine_do(|e| e.request_permission(view, PermissionKind::Other));
    assert_eq!(
        page_result(&mut fx, tab, PermissionKind::Other).as_deref(),
        Some("denied")
    );
    assert_eq!(
        fx.tab(tab).blocked,
        vec![blocked("https://example.com", PermissionKind::Other)]
    );
}

// covers: site-permissions/deny-sensitive-permissions-by-default#no-engine-default-prompt
#[test]
fn every_request_is_answered_by_the_browser_so_no_engine_prompt_appears() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, "https://example.com/");
    let view = fx.view(tab);
    for kind in ALL_KINDS {
        fx.engine_do(|e| e.request_permission(view, kind));
        // Answered while the core handled the event: nothing is left for the engine's own UI.
        assert_eq!(fx.sim().pending_requests().permissions, 0, "{kind:?}");
    }
    // The browser shows no prompt of its own either: only the blocked indicator.
    let events = fx.payloads();
    assert!(events.iter().all(|e| !matches!(
        e,
        Event::DialogShow(_) | Event::ExternalSchemePrompt(_) | Event::InterstitialShow(_)
    )));
    assert_eq!(blocked_events(&events).len(), ALL_KINDS.len());
}

// covers: site-permissions/denied-permission-indicator#indicator-after-denial
#[test]
fn denied_geolocation_shows_a_blocked_indicator_for_the_tab() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, "https://example.com/");
    let other = fx.new_tab(None);
    let view = fx.view(tab);
    fx.events();
    fx.engine_do(|e| e.request_permission(view, PermissionKind::Geolocation));
    let expected = blocked("https://example.com", PermissionKind::Geolocation);
    let events = fx.payloads();
    assert_eq!(blocked_events(&events), vec![expected.clone()]);
    assert!(events.iter().any(|e| matches!(e,
        Event::PermissionBlocked(b) if b.tab_id == tab)));
    assert_eq!(fx.tab(tab).blocked, vec![expected.clone()]);
    assert!(fx.tab(other).blocked.is_empty());
    // Asking again does not repeat the entry.
    fx.engine_do(|e| e.request_permission(view, PermissionKind::Geolocation));
    assert_eq!(fx.tab(tab).blocked, vec![expected]);
}

// covers: site-permissions/denied-permission-indicator#indicator-cleared-on-navigation
#[test]
fn navigating_to_another_site_removes_the_indicator() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, "https://example.com/");
    let view = fx.view(tab);
    fx.engine_do(|e| e.request_permission(view, PermissionKind::Geolocation));
    assert_eq!(fx.tab(tab).blocked.len(), 1);
    // Same-document navigation keeps the page, and the indicator.
    fx.engine_do(|e| e.same_document(view, "https://example.com/#ban-do"));
    assert_eq!(fx.tab(tab).blocked.len(), 1);
    fx.serve("https://example.org/", SimPage::titled("Org"));
    fx.engine_do(|e| e.click_link(view, "https://example.org/", false));
    assert_eq!(fx.tab(tab).url, "https://example.org/");
    assert!(fx.tab(tab).blocked.is_empty());
}

// covers: site-permissions/permissions-never-granted-by-web-content#page-simulates-click-on-prompt
#[test]
fn nothing_the_page_does_grants_a_denied_permission() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, "https://example.com/");
    let view = fx.view(tab);
    fx.sim().take_calls();
    // The page asks, acts as if the user clicked (activation through a gesture), and asks again.
    for _ in 0..3 {
        fx.engine_do(|e| {
            e.request_permission(view, PermissionKind::Microphone);
            e.window_open(view, "https://example.com/popup", true);
            e.request_permission(view, PermissionKind::Microphone);
        });
    }
    assert_eq!(
        page_result(&mut fx, tab, PermissionKind::Microphone).as_deref(),
        Some("denied")
    );
    let answers: Vec<_> = fx
        .sim()
        .take_calls()
        .into_iter()
        .filter_map(|c| match c {
            Call::RespondPermission(_, d) => Some(d),
            _ => None,
        })
        .collect();
    assert_eq!(answers.len(), 6);
    assert!(answers.iter().all(|d| *d == PermissionDecision::Deny));
    // Web content cannot reach browser commands at all.
    let key = fx.view_key(tab);
    let r = fx.send(&key, "tab.activate", fx.tab_ref(tab));
    assert_eq!(r.error.unwrap().code, ErrorCode::Unauthorized);
}

// covers: site-permissions/permission-decisions-are-origin-scoped#embedded-iframe-request
#[test]
fn iframe_request_names_its_origin_and_the_embedding_origin() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, "https://a.example/");
    let view = fx.view(tab);
    fx.engine_do(|e| {
        e.request_permission_from_frame(view, PermissionKind::Microphone, "https://b.example")
    });
    let expected = BlockedPermission {
        kind: PermissionKind::Microphone,
        origin: "https://b.example".into(),
        embedding_origin: Some("https://a.example".into()),
    };
    assert_eq!(fx.tab(tab).blocked, vec![expected.clone()]);
    assert_eq!(blocked_events(&fx.payloads()), vec![expected]);
    assert_eq!(
        page_result(&mut fx, tab, PermissionKind::Microphone).as_deref(),
        Some("denied")
    );
    // The top-level page asking for the same kind is a separate entry.
    fx.engine_do(|e| e.request_permission(view, PermissionKind::Microphone));
    assert_eq!(fx.tab(tab).blocked.len(), 2);
    // A same-origin frame is reported as the page itself.
    fx.engine_do(|e| {
        e.request_permission_from_frame(view, PermissionKind::Camera, "https://a.example")
    });
    assert!(
        fx.tab(tab)
            .blocked
            .contains(&blocked("https://a.example", PermissionKind::Camera))
    );
}

#[test]
fn snapshot_reports_blocked_permissions() {
    let mut fx = Fx::new();
    let tab = open(&mut fx, "https://example.com/");
    let view = fx.view(tab);
    fx.engine_do(|e| e.request_permission(view, PermissionKind::Notifications));
    let snap = fx.snapshot();
    let info = snap.tabs.iter().find(|t| t.tab_id == tab).unwrap();
    assert_eq!(
        info.blocked,
        vec![blocked(
            "https://example.com",
            PermissionKind::Notifications
        )]
    );
}

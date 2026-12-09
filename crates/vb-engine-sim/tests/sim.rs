//! Unit tests of the simulator itself: scripted pages, outcomes and the bookkeeping tests rely on.
//! (The engine contract is checked by `tests/conformance.rs`.)

use vb_engine::{
    CertErrorKind, CertificateInfo, CreateView, DataKinds, DialogResponse, EngineError,
    EngineEvent, EngineHost, EnvKind, Frame, HostId, Key, KeyPress, MixedContent, NavCause,
    NavDecision, NavId, NavOutcome, NetError, NewWindowResponse, PermissionDecision,
    PermissionKind, Rect, RendererFailure, Shortcut, Url, ViewId,
};
use vb_engine_sim::{
    Call, PendingCounts, Renderer, STATE_ACCEPT_LANGUAGE, STATE_DIALOG_RESULT, STATE_KEYS,
    STATE_MESSAGE, STATE_POPUP, SimEngine, SimPage, Stall, state_permission,
};

const HOST: HostId = HostId(1);

fn url(s: &str) -> Url {
    Url::parse(s).unwrap()
}

fn content(e: &mut SimEngine) -> ViewId {
    e.create_view(CreateView {
        env: EnvKind::Content,
        host: HOST,
        popup_for: None,
    })
    .unwrap()
}

/// Allows every main- and subframe navigation until the engine is quiet; returns all events.
fn settle(e: &mut SimEngine) -> Vec<EngineEvent> {
    let mut all = Vec::new();
    loop {
        let batch = e.take_events();
        if batch.is_empty() {
            return all;
        }
        for ev in &batch {
            if let EngineEvent::NavigationStarting { view, nav, .. } = ev {
                e.decide_navigation(*view, *nav, NavDecision::Allow);
            }
        }
        all.extend(batch);
    }
}

fn load(e: &mut SimEngine, view: ViewId, to: &str) -> Vec<EngineEvent> {
    e.navigate(view, &url(to)).unwrap();
    settle(e)
}

fn outcomes(events: &[EngineEvent]) -> Vec<NavOutcome> {
    events
        .iter()
        .filter_map(|ev| match ev {
            EngineEvent::NavigationCompleted { outcome, .. } => Some(*outcome),
            _ => None,
        })
        .collect()
}

fn certificate() -> CertificateInfo {
    CertificateInfo {
        subject: "CN=example.com".into(),
        issuer: "CN=Test CA".into(),
        valid_from_ms: 0,
        valid_to_ms: 1,
        sha256_fingerprint: "AA:BB".into(),
    }
}

#[test]
fn scripted_page_commits_with_title_favicon_and_security_in_order() {
    let mut e = SimEngine::new();
    e.serve(
        "https://example.com/",
        SimPage::titled("Example")
            .with_favicon(url("https://example.com/icon.png"))
            .with_certificate(certificate()),
    );
    let v = content(&mut e);
    e.navigate(v, &url("https://example.com/")).unwrap();
    let started = e.take_events();
    let nav = match started.as_slice() {
        [
            EngineEvent::NavigationStarting {
                nav,
                frame: Frame::Main,
                cause: NavCause::Browser,
                is_redirect: false,
                ..
            },
        ] => *nav,
        other => panic!("{other:?}"),
    };
    // Nothing happens until the core decides.
    assert!(!e.has_events());
    e.decide_navigation(v, nav, NavDecision::Allow);
    let names: Vec<&str> = e
        .take_events()
        .iter()
        .map(|ev| match ev {
            EngineEvent::NavigationCommitted { .. } => "committed",
            EngineEvent::HistoryAvailability { .. } => "history",
            EngineEvent::SecurityStateChanged { info, .. } => {
                assert_eq!(info.certificate, Some(certificate()));
                assert!(!info.certificate_errors);
                "security"
            }
            EngineEvent::TitleChanged { title, .. } => {
                assert_eq!(title, "Example");
                "title"
            }
            EngineEvent::FaviconChanged { .. } => "favicon",
            EngineEvent::LoadProgress { .. } => "progress",
            EngineEvent::NavigationCompleted {
                outcome: NavOutcome::Succeeded,
                ..
            } => "completed",
            other => panic!("{other:?}"),
        })
        .collect();
    assert_eq!(
        names,
        [
            "committed",
            "history",
            "security",
            "title",
            "favicon",
            "progress",
            "progress",
            "completed"
        ]
    );
    assert_eq!(e.view(v).unwrap().url(), Some(&url("https://example.com/")));
}

#[test]
fn unscripted_web_urls_do_not_resolve_and_offline_loads_fail_disconnected() {
    let mut e = SimEngine::new();
    let v = content(&mut e);
    let events = load(&mut e, v, "https://unknown.example/");
    assert_eq!(
        outcomes(&events),
        [NavOutcome::Failed(NetError::NameNotResolved)]
    );
    assert_eq!(e.view(v).unwrap().url(), None, "a failure commits nothing");

    e.serve("https://example.com/", SimPage::titled("Example"));
    e.set_online(false);
    let events = load(&mut e, v, "https://example.com/");
    assert_eq!(
        outcomes(&events),
        [NavOutcome::Failed(NetError::InternetDisconnected)]
    );
    // Non-web schemes still load offline.
    let events = load(&mut e, v, "about:blank");
    assert_eq!(outcomes(&events), [NavOutcome::Succeeded]);
}

#[test]
fn internal_pages_load_only_in_the_chrome_environment() {
    let mut e = SimEngine::new();
    let chrome = e
        .create_view(CreateView {
            env: EnvKind::Chrome,
            host: HOST,
            popup_for: None,
        })
        .unwrap();
    let web = content(&mut e);
    let events = load(&mut e, chrome, "vietbrowser://settings/");
    assert_eq!(outcomes(&events), [NavOutcome::Succeeded]);
    assert!(
        events
            .iter()
            .any(|ev| matches!(ev, EngineEvent::TitleChanged { title, .. } if title == "settings"))
    );
    let events = load(&mut e, web, "vietbrowser://settings/");
    assert_eq!(outcomes(&events), [NavOutcome::Failed(NetError::Other)]);
}

#[test]
fn redirect_restarts_the_same_navigation_for_a_new_decision() {
    let mut e = SimEngine::new();
    e.serve(
        "http://example.com/",
        SimPage::redirect(url("https://example.com/")),
    );
    e.serve("https://example.com/", SimPage::titled("Secure"));
    let v = content(&mut e);
    let events = load(&mut e, v, "http://example.com/");
    let starts: Vec<(NavId, String, bool)> = events
        .iter()
        .filter_map(|ev| match ev {
            EngineEvent::NavigationStarting {
                nav,
                url,
                is_redirect,
                ..
            } => Some((*nav, url.to_string(), *is_redirect)),
            _ => None,
        })
        .collect();
    assert_eq!(starts.len(), 2);
    assert_eq!(
        starts[0].0, starts[1].0,
        "a redirect keeps its navigation id"
    );
    assert_eq!(
        (starts[1].1.as_str(), starts[1].2),
        ("https://example.com/", true)
    );
    assert_eq!(e.view(v).unwrap().url(), Some(&url("https://example.com/")));
}

#[test]
fn stalls_pause_before_or_after_commit_until_resumed() {
    let mut e = SimEngine::new();
    e.serve(
        "https://slow.example/",
        SimPage::titled("Slow").stalled(Stall::BeforeCommit),
    );
    e.serve(
        "https://images.example/",
        SimPage::titled("Images").stalled(Stall::AfterCommit),
    );
    let v = content(&mut e);
    let events = load(&mut e, v, "https://slow.example/");
    assert!(outcomes(&events).is_empty());
    assert_eq!(
        e.view(v).unwrap().pending_url(),
        Some(&url("https://slow.example/"))
    );
    e.resume(v);
    let events = settle(&mut e);
    assert_eq!(outcomes(&events), [NavOutcome::Succeeded]);

    let events = load(&mut e, v, "https://images.example/");
    assert!(
        events
            .iter()
            .any(|ev| matches!(ev, EngineEvent::NavigationCommitted { .. }))
    );
    assert!(outcomes(&events).is_empty());
    e.resume(v);
    assert_eq!(outcomes(&settle(&mut e)), [NavOutcome::Succeeded]);
}

#[test]
fn a_new_navigation_or_stop_cancels_the_one_in_progress() {
    let mut e = SimEngine::new();
    e.serve(
        "https://slow.example/",
        SimPage::titled("Slow").stalled(Stall::BeforeCommit),
    );
    e.serve("https://fast.example/", SimPage::titled("Fast"));
    let v = content(&mut e);
    load(&mut e, v, "https://slow.example/");
    let events = load(&mut e, v, "https://fast.example/");
    assert_eq!(
        outcomes(&events),
        [NavOutcome::Cancelled, NavOutcome::Succeeded]
    );

    load(&mut e, v, "https://slow.example/");
    e.stop(v);
    assert_eq!(outcomes(&settle(&mut e)), [NavOutcome::Cancelled]);
    assert_eq!(
        e.view(v).unwrap().url(),
        Some(&url("https://fast.example/"))
    );
}

#[test]
fn back_forward_and_reload_move_through_session_history() {
    let mut e = SimEngine::new();
    e.serve("https://a.example/", SimPage::titled("A"));
    e.serve("https://b.example/", SimPage::titled("B"));
    let v = content(&mut e);
    load(&mut e, v, "https://a.example/");
    let events = load(&mut e, v, "https://b.example/");
    assert!(events.iter().any(|ev| matches!(
        ev,
        EngineEvent::HistoryAvailability {
            can_back: true,
            can_forward: false,
            ..
        }
    )));
    e.go_back(v);
    let events = settle(&mut e);
    assert!(events.iter().any(|ev| matches!(
        ev,
        EngineEvent::HistoryAvailability {
            can_back: false,
            can_forward: true,
            ..
        }
    )));
    assert_eq!(e.view(v).unwrap().url(), Some(&url("https://a.example/")));
    e.reload(v, false);
    settle(&mut e);
    assert_eq!(e.view(v).unwrap().entries.len(), 2, "reload adds no entry");
    e.go_forward(v);
    settle(&mut e);
    assert_eq!(e.view(v).unwrap().url(), Some(&url("https://b.example/")));
    // A new navigation from the middle drops the forward entries.
    e.go_back(v);
    settle(&mut e);
    load(&mut e, v, "about:blank");
    assert_eq!(e.view(v).unwrap().entries.len(), 2);
}

#[test]
fn certificate_errors_fail_until_the_host_is_allowed() {
    let mut e = SimEngine::new();
    e.serve(
        "https://bad.example/",
        SimPage::certificate_error(CertErrorKind::Expired, Some(false)),
    );
    let v = content(&mut e);
    let events = load(&mut e, v, "https://bad.example/");
    assert!(events.iter().any(|ev| matches!(
        ev,
        EngineEvent::CertificateError {
            host,
            error: CertErrorKind::Expired,
            is_hsts: Some(false),
            top_level: true,
            nav: Some(_),
            ..
        } if host == "bad.example"
    )));
    assert_eq!(
        outcomes(&events),
        [NavOutcome::Failed(NetError::Certificate)]
    );
    e.allow_certificate("BAD.example");
    assert_eq!(e.allowed_certificate_hosts(), ["bad.example"]);
    let events = load(&mut e, v, "https://bad.example/");
    assert_eq!(outcomes(&events), [NavOutcome::Succeeded]);
    assert!(events.iter().any(|ev| matches!(
        ev,
        EngineEvent::SecurityStateChanged { info, .. } if info.certificate_errors
    )));
}

#[test]
fn mixed_content_and_subresource_certificate_errors_are_reported_after_commit() {
    let mut e = SimEngine::new();
    e.serve(
        "https://shop.example/",
        SimPage::titled("Shop").with_mixed_content(MixedContent::Displayed),
    );
    let v = content(&mut e);
    let events = load(&mut e, v, "https://shop.example/");
    assert!(events.iter().any(|ev| matches!(
        ev,
        EngineEvent::SecurityStateChanged { info, .. }
            if info.mixed_content == MixedContent::Displayed
    )));
    e.load_mixed_content(v, MixedContent::Ran);
    e.subresource_certificate_error(
        v,
        "https://cdn.example/x.js",
        CertErrorKind::UntrustedIssuer,
    );
    let events = e.take_events();
    assert!(matches!(
        &events[..],
        [
            EngineEvent::SecurityStateChanged { info, .. },
            EngineEvent::CertificateError {
                top_level: false,
                nav: None,
                ..
            },
        ] if info.mixed_content == MixedContent::Ran
    ));
}

#[test]
fn page_requests_wait_for_answers_and_record_results() {
    let mut e = SimEngine::new();
    e.serve("https://example.com/", SimPage::titled("Example"));
    let v = content(&mut e);
    load(&mut e, v, "https://example.com/");
    e.request_permission(v, PermissionKind::Camera);
    e.request_permission_from_frame(v, PermissionKind::Geolocation, "https://maps.example");
    e.confirm(v, "Sure?");
    e.script_navigate(v, "mailto:someone@example.com", true);
    e.window_open(v, "https://popup.example/", false);
    assert_eq!(
        e.pending_requests(),
        PendingCounts {
            new_windows: 1,
            permissions: 2,
            dialogs: 1,
            external: 1,
        }
    );
    let events = e.take_events();
    let mut requests = Vec::new();
    for ev in &events {
        match ev {
            EngineEvent::PermissionRequested {
                request,
                origin,
                embedding_origin,
                kind,
                ..
            } => {
                match kind {
                    PermissionKind::Camera => {
                        assert_eq!(
                            (origin.as_str(), embedding_origin),
                            ("https://example.com", &None)
                        );
                    }
                    _ => assert_eq!(
                        (origin.as_str(), embedding_origin.as_deref()),
                        ("https://maps.example", Some("https://example.com"))
                    ),
                }
                e.respond_permission(*request, PermissionDecision::Deny);
            }
            EngineEvent::ScriptDialog { request, .. } => e.respond_dialog(
                *request,
                DialogResponse {
                    accept: true,
                    text: None,
                },
            ),
            EngineEvent::ExternalSchemeRequested {
                request,
                uri,
                user_gesture: true,
                ..
            } => {
                assert_eq!(uri, "mailto:someone@example.com");
                e.respond_external_scheme(*request, true);
            }
            EngineEvent::NewWindowRequested {
                request,
                user_gesture: false,
                ..
            } => e.respond_new_window(*request, NewWindowResponse::Deny),
            other => panic!("{other:?}"),
        }
        requests.push(ev.request().unwrap());
    }
    assert_eq!(requests.len(), 5);
    assert_eq!(e.pending_requests(), PendingCounts::default());
    assert_eq!(
        e.page_state(v, &state_permission(PermissionKind::Camera)),
        Some("denied".into())
    );
    assert_eq!(e.page_state(v, STATE_DIALOG_RESULT), Some("true".into()));
    assert_eq!(e.page_state(v, STATE_POPUP), Some("blocked".into()));
    assert_eq!(e.launched(), ["mailto:someone@example.com"]);
    assert!(e.violations().is_empty());
}

#[test]
fn prompt_and_alert_results_follow_the_answer() {
    let mut e = SimEngine::new();
    let v = content(&mut e);
    load(&mut e, v, "about:blank");
    for (accept, text, expected) in [
        (true, Some("typed"), "typed"),
        (true, None, ""),
        (false, Some("ignored"), "null"),
    ] {
        e.prompt(v, "Name?", "default");
        let request = e.take_events()[0].request().unwrap();
        e.respond_dialog(
            request,
            DialogResponse {
                accept,
                text: text.map(Into::into),
            },
        );
        assert_eq!(
            e.page_state(v, STATE_DIALOG_RESULT).as_deref(),
            Some(expected)
        );
    }
    e.alert(v, "Hi");
    let request = e.take_events()[0].request().unwrap();
    e.respond_dialog(
        request,
        DialogResponse {
            accept: false,
            text: None,
        },
    );
    assert_eq!(
        e.page_state(v, STATE_DIALOG_RESULT).as_deref(),
        Some("undefined")
    );
}

#[test]
fn allowed_popup_must_be_created_for_its_request_and_knows_its_opener() {
    let mut e = SimEngine::new();
    e.serve("https://example.com/", SimPage::titled("Example"));
    e.serve("https://popup.example/", SimPage::titled("Popup"));
    let v = content(&mut e);
    load(&mut e, v, "https://example.com/");
    e.click_link(v, "https://popup.example/", true);
    let request = e.take_events()[0].request().unwrap();
    let popup = e
        .create_view(CreateView {
            env: EnvKind::Content,
            host: HostId(2),
            popup_for: Some(request),
        })
        .unwrap();
    e.respond_new_window(request, NewWindowResponse::Allow(popup));
    let events = settle(&mut e);
    assert!(events.iter().any(|ev| matches!(
        ev,
        EngineEvent::NavigationStarting {
            view,
            cause: NavCause::Link,
            user_gesture: true,
            ..
        } if *view == popup
    )));
    assert_eq!(e.view(popup).unwrap().opener, Some(v));
    assert_eq!(e.page_state(v, STATE_POPUP), Some("opened".into()));
    e.post_message_to_opener(popup, "hello");
    assert_eq!(e.page_state(v, STATE_MESSAGE), Some("hello".into()));

    // Answering with a view not created for the request is a contract violation.
    e.window_open(v, "https://popup.example/", true);
    let request = e.take_events()[0].request().unwrap();
    let stranger = content(&mut e);
    e.respond_new_window(request, NewWindowResponse::Allow(stranger));
    assert_eq!(e.violations().len(), 1);
    assert_eq!(e.page_state(v, STATE_POPUP), Some("blocked".into()));
}

#[test]
fn answers_to_unknown_or_mismatched_requests_are_violations() {
    let mut e = SimEngine::new();
    let v = content(&mut e);
    load(&mut e, v, "about:blank");
    e.respond_new_window(vb_engine::RequestId(99), NewWindowResponse::Deny);
    assert!(
        e.create_view(CreateView {
            env: EnvKind::Content,
            host: HOST,
            popup_for: Some(vb_engine::RequestId(98)),
        })
        .is_err()
    );
    e.alert(v, "Hi");
    let request = e.take_events()[0].request().unwrap();
    e.respond_permission(request, PermissionDecision::Deny);
    e.respond_external_scheme(request, true);
    assert_eq!(e.violations().len(), 4, "{:?}", e.violations());
    // The dialog is still pending and can be answered properly.
    assert_eq!(e.pending_requests().dialogs, 1);
    assert!(e.launched().is_empty());
}

#[test]
fn close_requests_ask_before_unload_handlers_and_close_drops_everything() {
    let mut e = SimEngine::new();
    e.serve(
        "https://form.example/",
        SimPage::titled("Form").with_before_unload(),
    );
    let v = content(&mut e);
    load(&mut e, v, "https://form.example/");
    e.request_close(v);
    let request = match e.take_events().as_slice() {
        [EngineEvent::BeforeUnloadDialog { request, .. }] => *request,
        other => panic!("{other:?}"),
    };
    e.respond_dialog(
        request,
        DialogResponse {
            accept: false,
            text: None,
        },
    );
    assert!(!e.has_events(), "staying on the page approves nothing");
    e.request_close(v);
    let request = e.take_events()[0].request().unwrap();
    e.respond_dialog(
        request,
        DialogResponse {
            accept: true,
            text: None,
        },
    );
    assert!(matches!(
        e.take_events().as_slice(),
        [EngineEvent::CloseApproved { view }] if *view == v
    ));

    // close_view drops queued events and pending requests of the view.
    e.confirm(v, "Pending");
    e.set_title(v, "queued");
    e.close_view(v);
    assert!(!e.has_events());
    assert_eq!(e.pending_requests(), PendingCounts::default());
    assert!(e.view(v).unwrap().closed);
    assert!(e.live_views().is_empty());
    assert_eq!(
        e.navigate(v, &url("about:blank")),
        Err(EngineError::UnknownView(v))
    );
}

#[test]
fn renderer_failures_are_reported_and_a_navigation_starts_a_new_renderer() {
    let mut e = SimEngine::new();
    e.serve("https://example.com/", SimPage::titled("Example"));
    let v = content(&mut e);
    load(&mut e, v, "https://example.com/");
    e.hang(v);
    e.unhang(v);
    e.crash(v);
    let events = e.take_events();
    assert!(matches!(
        events.as_slice(),
        [
            EngineEvent::RendererFailed {
                kind: RendererFailure::Unresponsive,
                ..
            },
            EngineEvent::RendererResponsive { .. },
            EngineEvent::RendererFailed {
                kind: RendererFailure::Crashed,
                ..
            },
        ]
    ));
    // A crashed page cannot act.
    e.alert(v, "Hi");
    assert!(!e.has_events());
    load(&mut e, v, "https://example.com/");
    assert_eq!(e.view(v).unwrap().renderer, Renderer::Alive);

    e.terminate_renderer(v);
    assert!(!e.has_events(), "termination is not reported");
    assert_eq!(e.view(v).unwrap().renderer, Renderer::Terminated);
}

#[test]
fn environment_failure_loses_its_views_until_recreated() {
    let mut e = SimEngine::new();
    let v = content(&mut e);
    let chrome = e
        .create_view(CreateView {
            env: EnvKind::Chrome,
            host: HOST,
            popup_for: None,
        })
        .unwrap();
    e.navigate(v, &url("about:blank")).unwrap();
    e.fail_environment(EnvKind::Content);
    assert!(matches!(
        e.take_events().as_slice(),
        [EngineEvent::EnvironmentFailed {
            env: EnvKind::Content
        }]
    ));
    assert!(e.view(v).unwrap().dead);
    assert_eq!(e.live_views(), [chrome]);
    assert_eq!(
        e.navigate(v, &url("about:blank")),
        Err(EngineError::EnvironmentFailed(EnvKind::Content))
    );
    assert!(
        e.create_view(CreateView {
            env: EnvKind::Content,
            host: HOST,
            popup_for: None,
        })
        .is_err()
    );
    e.recreate_environment(EnvKind::Content).unwrap();
    let fresh = content(&mut e);
    assert_ne!(fresh, v);
}

#[test]
fn same_document_and_subframe_navigations() {
    let mut e = SimEngine::new();
    e.serve("https://example.com/", SimPage::titled("Example"));
    let v = content(&mut e);
    load(&mut e, v, "https://example.com/");
    e.same_document(v, "https://example.com/#part");
    assert!(matches!(
        e.take_events().as_slice(),
        [
            EngineEvent::NavigationCommitted {
                is_same_document: true,
                frame: Frame::Main,
                ..
            },
            EngineEvent::HistoryAvailability { can_back: true, .. },
        ]
    ));
    e.subframe_navigate(v, "https://ads.example/");
    let events = settle(&mut e);
    assert!(events.iter().any(|ev| matches!(
        ev,
        EngineEvent::NavigationCommitted {
            frame: Frame::Sub,
            ..
        }
    )));
    assert_eq!(
        e.view(v).unwrap().url(),
        Some(&url("https://example.com/#part")),
        "subframes do not change the top-level URL"
    );
}

#[test]
fn languages_reputation_fullscreen_bounds_and_data_clearing_are_recorded() {
    let mut e = SimEngine::new();
    e.serve(
        "https://example.com/",
        SimPage::titled("Example").echoing_accept_language(),
    );
    let v = content(&mut e);
    e.set_content_languages(&["vi".into(), "en".into()]);
    assert_eq!(e.accept_language(), "vi,en;q=0.9");
    load(&mut e, v, "https://example.com/");
    assert_eq!(
        e.page_state(v, STATE_ACCEPT_LANGUAGE).as_deref(),
        Some("vi,en;q=0.9")
    );
    e.set_reputation_checking(true);
    assert!(e.reputation_checking());

    e.enter_fullscreen(v);
    e.exit_fullscreen(v);
    assert!(matches!(
        e.take_events().as_slice(),
        [
            EngineEvent::FullscreenChanged {
                fullscreen: true,
                ..
            },
            EngineEvent::FullscreenChanged {
                fullscreen: false,
                ..
            },
        ]
    ));

    let rect = Rect {
        x: 0.0,
        y: 80.0,
        width: 800.0,
        height: 520.0,
    };
    e.set_bounds(HOST, rect);
    assert_eq!(e.bounds(HOST), Some(rect));
    e.set_visible(v, true);
    assert_eq!(e.visible_views(), [v]);

    let kinds = DataKinds {
        history: false,
        cookies: true,
        cache: true,
    };
    let request = e.clear_browsing_data(kinds, Some(5));
    assert!(matches!(
        e.take_events().as_slice(),
        [EngineEvent::BrowsingDataCleared { request: r }] if *r == request
    ));
    assert!(e.calls().contains(&Call::ClearBrowsingData(kinds, Some(5))));
    assert!(e.calls().contains(&Call::SetVisible(v, true)));
}

#[test]
fn create_view_failures_and_call_log() {
    let mut e = SimEngine::new();
    e.fail_next_create_view();
    assert!(matches!(
        e.create_view(CreateView {
            env: EnvKind::Content,
            host: HOST,
            popup_for: None,
        }),
        Err(EngineError::CreateFailed(_))
    ));
    let v = content(&mut e);
    e.emit(EngineEvent::TitleChanged {
        view: ViewId(77),
        title: "late".into(),
    });
    assert!(matches!(
        e.take_events().as_slice(),
        [EngineEvent::TitleChanged {
            view: ViewId(77),
            ..
        }]
    ));
    let calls = e.take_calls();
    assert!(matches!(
        calls.as_slice(),
        [
            Call::CreateView { view: None, .. },
            Call::CreateView { view: Some(id), .. },
        ] if *id == v
    ));
    assert!(e.calls().is_empty());
}

#[test]
fn focus_goes_only_to_a_visible_view_and_is_logged() {
    let mut e = SimEngine::new();
    let a = content(&mut e);
    let b = content(&mut e);
    let other_window = e
        .create_view(CreateView {
            env: EnvKind::Content,
            host: HostId(2),
            popup_for: None,
        })
        .unwrap();
    e.take_calls();
    // Hidden: no focus.
    e.focus_view(a);
    assert_eq!(e.focused_view(HOST), None);
    e.set_visible(a, true);
    e.focus_view(a);
    assert_eq!(e.focused_view(HOST), Some(a));
    // One focused view per window; other windows keep theirs.
    e.set_visible(other_window, true);
    e.focus_view(other_window);
    e.set_visible(b, true);
    e.focus_view(b);
    assert_eq!(e.focused_view(HOST), Some(b));
    assert!(!e.view(a).unwrap().focused);
    assert_eq!(e.focused_view(HostId(2)), Some(other_window));
    // Hiding or closing the focused view takes focus away; unknown views are ignored.
    e.set_visible(b, false);
    assert_eq!(e.focused_view(HOST), None);
    e.focus_view(a);
    e.close_view(a);
    assert_eq!(e.focused_view(HOST), None);
    e.focus_view(ViewId(99));
    assert!(e.calls().contains(&Call::FocusView(a)));
    assert!(e.calls().contains(&Call::FocusView(ViewId(99))));
}

#[test]
fn reserved_shortcuts_are_reported_and_other_keys_reach_the_page() {
    let mut e = SimEngine::new();
    e.serve("https://example.com/", SimPage::titled("Example"));
    let v = content(&mut e);
    e.set_visible(v, true);
    load(&mut e, v, "https://example.com/");
    // Without focus the key goes elsewhere.
    e.press_key(v, KeyPress::ctrl(Key::Char('t')));
    assert!(e.take_events().is_empty());
    e.focus_view(v);
    e.press_key(v, KeyPress::plain(Key::Char('a')));
    e.press_key(v, KeyPress::ctrl(Key::Char('t')));
    e.press_key(v, KeyPress::plain(Key::F6).with_shift());
    e.press_key(v, KeyPress::plain(Key::Escape));
    assert_eq!(
        e.take_events(),
        [
            EngineEvent::ShortcutPressed {
                view: v,
                shortcut: Shortcut::NewTab
            },
            EngineEvent::ShortcutPressed {
                view: v,
                shortcut: Shortcut::PreviousRegion
            },
        ]
    );
    assert_eq!(e.page_state(v, STATE_KEYS).as_deref(), Some("a,Escape"));
    // A hung page receives nothing, but shortcuts are still taken before it.
    e.hang(v);
    e.take_events();
    e.press_key(v, KeyPress::plain(Key::Char('b')));
    e.press_key(v, KeyPress::ctrl(Key::Char('w')));
    assert_eq!(
        e.take_events(),
        [EngineEvent::ShortcutPressed {
            view: v,
            shortcut: Shortcut::CloseTab
        }]
    );
    assert_eq!(e.page_state(v, STATE_KEYS).as_deref(), Some("a,Escape"));
}

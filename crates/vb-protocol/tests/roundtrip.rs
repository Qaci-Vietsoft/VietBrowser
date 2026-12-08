//! Serde round trips and wire shapes (design D7, task 2.1).

use serde_json::{Value, json};
use std::collections::BTreeSet;
use vb_protocol::validate::parse_command;
use vb_protocol::*;

fn w() -> WindowId {
    WindowId(1)
}
fn t() -> TabId {
    TabId(7)
}

/// One sample of every command type.
fn sample_commands() -> Vec<Command> {
    let tab = TabRef {
        window_id: w(),
        tab_id: t(),
    };
    let win = WindowRef { window_id: w() };
    vec![
        Command::WindowNew(Empty {}),
        Command::WindowClose(win),
        Command::WindowSnapshot(win),
        Command::TabCreate(TabCreate {
            window_id: w(),
            after_tab_id: Some(t()),
            url: Some("https://example.com/".into()),
        }),
        Command::TabClose(tab),
        Command::TabActivate(tab),
        Command::TabMove(TabMove {
            window_id: w(),
            tab_id: t(),
            to_index: 0,
        }),
        Command::TabReopenClosed(win),
        Command::NavOpen(NavOpen {
            window_id: w(),
            tab_id: None,
            url: "https://vnexpress.net/".into(),
            disposition: Disposition::CurrentTab,
        }),
        Command::NavBack(tab),
        Command::NavForward(tab),
        Command::NavReload(NavReload {
            window_id: w(),
            tab_id: t(),
            bypass_cache: true,
        }),
        Command::NavStop(tab),
        Command::NavHome(tab),
        Command::OmniboxQuery(OmniboxQuery {
            window_id: w(),
            tab_id: t(),
            query_id: QueryId(3),
            text: "thời tiết".into(),
            cursor: 9,
            allow_inline: true,
        }),
        Command::OmniboxSubmit(OmniboxSubmit {
            window_id: w(),
            tab_id: t(),
            text: "phở bò".into(),
            disposition: Disposition::NewForegroundTab,
        }),
        Command::OmniboxRevert(tab),
        Command::OmniboxRemoveSuggestion(OmniboxRemoveSuggestion {
            url: "https://example.com/".into(),
        }),
        Command::LayoutSetContentInsets(ContentInsets {
            window_id: w(),
            top: 84.0,
            right: 0.0,
            bottom: 0.0,
            left: 0.0,
            scale: 1.5,
        }),
        Command::FocusContent(win),
        Command::FullscreenExit(win),
        Command::DialogRespond(DialogRespond {
            dialog_id: DialogId(2),
            accept: true,
            text: Some("xin chào".into()),
        }),
        Command::InterstitialRespond(InterstitialRespond {
            interstitial_id: InterstitialId(4),
            action: InterstitialAction::GoBack,
        }),
        Command::ExternalSchemeRespond(ExternalSchemeRespond {
            prompt_id: PromptId(5),
            allow: false,
        }),
        Command::HistoryQuery(HistoryQuery {
            text: Some("huong dan".into()),
            before: Some(1_700_000_000_000),
            limit: 100,
        }),
        Command::HistoryDelete(HistoryDelete {
            ids: None,
            host: None,
            range: Some(TimeRange::LastHour),
        }),
        Command::HistoryTop(HistoryTop { limit: 8 }),
        Command::SettingsGet(SettingsGet {
            keys: vec!["search.defaultEngine".into()],
        }),
        Command::SettingsSet(SettingsSet {
            key: "general.homePage".into(),
            value: json!("https://example.com/"),
            confirmed: false,
        }),
        Command::SettingsReset(SettingsReset {
            section: "search".into(),
        }),
        Command::BrowsingDataClear(BrowsingDataClear {
            kinds: DataKinds {
                history: true,
                cookies: true,
                cache: false,
            },
            range: TimeRange::AllTime,
        }),
        Command::AppRestart(Empty {}),
    ]
}

#[test]
fn every_command_type_round_trips_through_the_validator() {
    let samples = sample_commands();
    let covered: BTreeSet<_> = samples.iter().map(Command::command_type).collect();
    let all: BTreeSet<_> = CommandType::ALL.iter().copied().collect();
    assert_eq!(
        covered, all,
        "sample_commands must cover every command type"
    );

    for (i, cmd) in samples.into_iter().enumerate() {
        let env = CommandEnvelope::new(format!("c-{i}"), cmd.clone());
        let text = serde_json::to_string(&env).unwrap();
        let (id, parsed) = parse_command(&text).unwrap_or_else(|r| panic!("{text}: {r:?}"));
        assert_eq!(id, format!("c-{i}"));
        assert_eq!(parsed, cmd);
        // The wire type matches the schema name.
        let v: Value = serde_json::from_str(&text).unwrap();
        assert_eq!(v["type"], cmd.command_type().as_str());
    }
}

#[test]
fn command_wire_names_are_unique_and_namespaced() {
    let mut seen = BTreeSet::new();
    for t in CommandType::ALL {
        assert!(seen.insert(t.as_str()), "duplicate {}", t.as_str());
        assert_eq!(CommandType::from_wire(t.as_str()), Some(*t));
        assert!(t.as_str().contains('.'), "{} has no namespace", t.as_str());
    }
}

#[test]
fn command_shape_matches_design_d7() {
    let env = CommandEnvelope::new(
        "c-184",
        Command::TabClose(TabRef {
            window_id: WindowId(1),
            tab_id: TabId(7),
        }),
    );
    assert_eq!(
        serde_json::to_value(&env).unwrap(),
        json!({ "v": 1, "id": "c-184", "type": "tab.close", "payload": { "windowId": 1, "tabId": 7 } })
    );
}

#[test]
fn response_shapes_match_design_d7() {
    let ok = Response::ok("c-184", Value::Null);
    assert_eq!(
        serde_json::to_value(&ok).unwrap(),
        json!({ "v": 1, "id": "c-184", "ok": true, "result": null })
    );
    let back: Response =
        serde_json::from_value(json!({ "v": 1, "id": "c-184", "ok": true, "result": null }))
            .unwrap();
    assert_eq!(back, ok);

    let err = Response::err(
        "c-184",
        ErrorBody::with_field(ErrorCode::Validation, "tabId required", "tabId"),
    );
    assert_eq!(
        serde_json::to_value(&err).unwrap(),
        json!({ "v": 1, "id": "c-184", "ok": false, "error": { "code": "VALIDATION", "message": "tabId required", "field": "tabId" } })
    );
    let back: Response = serde_json::from_value(serde_json::to_value(&err).unwrap()).unwrap();
    assert_eq!(back, err);
}

#[test]
fn error_codes_use_the_design_names() {
    let names: Vec<_> = [
        ErrorCode::Validation,
        ErrorCode::Unauthorized,
        ErrorCode::UnsupportedVersion,
        ErrorCode::NotFound,
        ErrorCode::Engine,
        ErrorCode::Storage,
        ErrorCode::Conflict,
    ]
    .iter()
    .map(|c| serde_json::to_value(c).unwrap())
    .collect();
    assert_eq!(
        names,
        [
            "VALIDATION",
            "UNAUTHORIZED",
            "UNSUPPORTED_VERSION",
            "NOT_FOUND",
            "ENGINE",
            "STORAGE",
            "CONFLICT"
        ]
        .map(Value::from)
    );
}

fn certificate() -> CertificateInfo {
    CertificateInfo {
        subject: "CN=example.com".into(),
        issuer: "CN=Test CA".into(),
        valid_from_ms: 1_700_000_000_000,
        valid_to_ms: 1_800_000_000_000,
        sha256_fingerprint: "AB:CD".into(),
    }
}

fn tab_info() -> TabInfo {
    TabInfo {
        tab_id: t(),
        kind: TabKind::Web,
        url: "https://vnexpress.net/".into(),
        display: Some(UrlDisplay {
            host: "vnexpress.net".into(),
            registrable_domain: Some("vnexpress.net".into()),
        }),
        title: "Tin tức <b>mới</b>".into(),
        favicon_url: Some("https://vnexpress.net/favicon.ico".into()),
        load: LoadState::Idle,
        can_back: true,
        can_forward: false,
        security: SecurityState::Secure,
        certificate: Some(certificate()),
        blocked: vec![BlockedPermission {
            kind: PermissionKind::Microphone,
            origin: "https://b.example".into(),
            embedding_origin: Some("https://a.example".into()),
        }],
        popup_blocked: false,
        omnibox_draft: Some("thời".into()),
        opener_tab_id: None,
    }
}

fn sample_events() -> Vec<Event> {
    let mut clear = TabUpdate::new(t());
    clear.favicon_url = Some(None);
    clear.omnibox_draft = Some(None);
    clear.opener_tab_id = Some(None);
    let mut set = TabUpdate::new(t());
    set.title = Some("Trang chủ".into());
    set.load = Some(LoadState::Loading);
    set.kind = Some(TabKind::Internal(InternalPage::Settings));
    let mut moved = TabUpdate::new(t());
    moved.url = Some("https://xn--tnmin-hsa0954c.vn/".into());
    moved.display = Some(Some(UrlDisplay {
        host: "tênmiền.vn".into(),
        registrable_domain: Some("tênmiền.vn".into()),
    }));
    let mut hostless = TabUpdate::new(t());
    hostless.url = Some("about:blank".into());
    hostless.display = Some(None);
    vec![
        Event::WindowSnapshot(WindowSnapshot {
            window_id: w(),
            tabs: vec![tab_info()],
            active_tab_id: t(),
            fullscreen: false,
            seq: 41,
            dialogs: vec![],
            interstitials: vec![],
            external_prompts: vec![],
        }),
        Event::WindowSnapshot(WindowSnapshot {
            window_id: w(),
            tabs: vec![tab_info()],
            active_tab_id: t(),
            fullscreen: true,
            seq: 42,
            dialogs: vec![DialogShow {
                dialog_id: DialogId(2),
                tab_id: t(),
                kind: DialogKind::Alert,
                origin: "https://a.example".into(),
                message: "Xin chào".into(),
                default_text: None,
            }],
            interstitials: vec![InterstitialShow {
                interstitial_id: InterstitialId(4),
                tab_id: t(),
                kind: InterstitialKind::HttpsFirst,
                host: "http-only.example".into(),
                error: None,
                can_proceed: true,
            }],
            external_prompts: vec![ExternalSchemePrompt {
                prompt_id: PromptId(5),
                tab_id: t(),
                origin: "https://a.example".into(),
                scheme: "mailto".into(),
                app_name: None,
            }],
        }),
        Event::WindowClosing(Empty {}),
        Event::TabCreated(TabCreatedEvent {
            tab: tab_info(),
            index: 1,
        }),
        Event::TabUpdated(set),
        Event::TabUpdated(clear),
        Event::TabUpdated(moved),
        Event::TabUpdated(hostless),
        Event::TabClosed(TabEvent { tab_id: t() }),
        Event::TabMoved(TabMovedEvent {
            tab_id: t(),
            to_index: 0,
        }),
        Event::TabActivated(TabEvent { tab_id: t() }),
        Event::NavProgress(NavProgress {
            tab_id: t(),
            progress: 0.5,
        }),
        Event::NavError(NavError {
            tab_id: t(),
            url: "https://khong-ton-tai.invalid/".into(),
            error: NavErrorClass::NameNotResolved,
        }),
        Event::SecurityStateChanged(SecurityStateEvent {
            tab_id: t(),
            state: SecurityState::Secure,
            certificate: Some(CertificateInfo {
                subject: "CN=example.com".into(),
                issuer: "CN=Test CA".into(),
                valid_from_ms: 1_700_000_000_000,
                valid_to_ms: 1_800_000_000_000,
                sha256_fingerprint: "AB:CD".into(),
            }),
        }),
        Event::PermissionBlocked(PermissionBlockedEvent {
            tab_id: t(),
            permission: BlockedPermission {
                kind: PermissionKind::Geolocation,
                origin: "https://a.example".into(),
                embedding_origin: None,
            },
        }),
        Event::PopupBlocked(TabEvent { tab_id: t() }),
        Event::OmniboxSuggestions(OmniboxSuggestions {
            tab_id: t(),
            query_id: QueryId(3),
            items: vec![Suggestion {
                kind: SuggestionKind::History,
                url: "https://vnexpress.net/".into(),
                title: "VnExpress".into(),
                removable: true,
            }],
            inline_completion: Some("press.net".into()),
        }),
        Event::FullscreenChanged(FullscreenChanged {
            tab_id: t(),
            fullscreen: true,
            origin: "https://video.example".into(),
        }),
        Event::DialogShow(DialogShow {
            dialog_id: DialogId(2),
            tab_id: t(),
            kind: DialogKind::Prompt,
            origin: "https://a.example".into(),
            message: "Tên?".into(),
            default_text: Some("".into()),
        }),
        Event::DialogDismissed(DialogDismissed {
            dialog_id: DialogId(2),
        }),
        Event::InterstitialShow(InterstitialShow {
            interstitial_id: InterstitialId(4),
            tab_id: t(),
            kind: InterstitialKind::CertificateError,
            host: "expired.example".into(),
            error: Some(CertErrorKind::Expired),
            can_proceed: true,
        }),
        Event::InterstitialDismissed(InterstitialDismissed {
            interstitial_id: InterstitialId(4),
        }),
        Event::ExternalSchemePrompt(ExternalSchemePrompt {
            prompt_id: PromptId(5),
            tab_id: t(),
            origin: "https://a.example".into(),
            scheme: "mailto".into(),
            app_name: None,
        }),
        Event::ExternalSchemeDismissed(ExternalSchemeDismissed {
            prompt_id: PromptId(5),
        }),
        Event::HistoryChanged(Empty {}),
        Event::SettingsChanged(SettingsChanged {
            key: "general.language".into(),
            value: json!("vi"),
        }),
        Event::BrowsingDataCleared(BrowsingDataCleared {
            kinds: DataKinds {
                history: true,
                cookies: false,
                cache: true,
            },
            range: TimeRange::Last7Days,
        }),
        Event::NoticeShow(NoticeShow {
            notice: NoticeKind::SettingsReset,
        }),
        Event::FocusChrome(FocusChrome {
            tab_id: t(),
            region: ChromeFocusRegion::Omnibox,
            select_all: true,
        }),
        Event::FocusChrome(FocusChrome {
            tab_id: t(),
            region: ChromeFocusRegion::TabStrip,
            select_all: false,
        }),
    ]
}

#[test]
fn every_event_round_trips() {
    for (seq, ev) in sample_events().into_iter().enumerate() {
        let env = EventEnvelope::new(w(), seq as u64, ev);
        let text = serde_json::to_string(&env).unwrap();
        let back: EventEnvelope =
            serde_json::from_str(&text).unwrap_or_else(|e| panic!("{text}: {e}"));
        assert_eq!(back, env, "{text}");
    }
}

#[test]
fn event_shape_matches_design_d7() {
    let mut up = TabUpdate::new(TabId(7));
    up.title = Some("…".into());
    up.load = Some(LoadState::Idle);
    let env = EventEnvelope::new(WindowId(1), 9123, Event::TabUpdated(up));
    assert_eq!(
        serde_json::to_value(&env).unwrap(),
        json!({ "v": 1, "type": "tab.updated", "windowId": 1, "seq": 9123, "payload": { "tabId": 7, "title": "…", "load": "idle" } })
    );
}

#[test]
fn partial_update_distinguishes_absent_from_null() {
    let absent: TabUpdate = serde_json::from_value(json!({ "tabId": 7 })).unwrap();
    assert_eq!(absent.favicon_url, None);
    assert!(absent.is_empty());
    let null: TabUpdate =
        serde_json::from_value(json!({ "tabId": 7, "faviconUrl": null })).unwrap();
    assert_eq!(null.favicon_url, Some(None));
    assert_eq!(
        serde_json::to_value(&null).unwrap(),
        json!({ "tabId": 7, "faviconUrl": null })
    );
}

#[test]
fn page_supplied_text_is_carried_verbatim_as_data() {
    // The protocol carries titles as plain strings; rendering them as text is the UI's job (4.2).
    let info = tab_info();
    let v = serde_json::to_value(&info).unwrap();
    assert_eq!(v["title"], "Tin tức <b>mới</b>");
}

#[test]
fn snapshot_without_pending_ui_omits_the_optional_lists() {
    let snap = WindowSnapshot {
        window_id: w(),
        tabs: vec![],
        active_tab_id: t(),
        fullscreen: false,
        seq: 3,
        dialogs: vec![],
        interstitials: vec![],
        external_prompts: vec![],
    };
    assert_eq!(
        serde_json::to_value(&snap).unwrap(),
        json!({ "windowId": 1, "tabs": [], "activeTabId": 7, "fullscreen": false, "seq": 3 })
    );
    let back: WindowSnapshot = serde_json::from_value(
        json!({ "windowId": 1, "tabs": [], "activeTabId": 7, "fullscreen": false, "seq": 3 }),
    )
    .unwrap();
    assert_eq!(back, snap);
}

#[test]
fn focus_and_restart_commands_have_the_ui_shapes() {
    let focus = CommandEnvelope::new("c-1", Command::FocusContent(WindowRef { window_id: w() }));
    assert_eq!(
        serde_json::to_value(&focus).unwrap(),
        json!({ "v": 1, "id": "c-1", "type": "focus.content", "payload": { "windowId": 1 } })
    );
    let restart = CommandEnvelope::new("c-2", Command::AppRestart(Empty {}));
    assert_eq!(
        serde_json::to_value(&restart).unwrap(),
        json!({ "v": 1, "id": "c-2", "type": "app.restart", "payload": {} })
    );
}

#[test]
fn focus_chrome_event_has_the_ui_shape() {
    let env = EventEnvelope::new(
        w(),
        5,
        Event::FocusChrome(FocusChrome {
            tab_id: t(),
            region: ChromeFocusRegion::TabStrip,
            select_all: false,
        }),
    );
    let wire = json!({ "v": 1, "type": "focus.chrome", "windowId": 1, "seq": 5, "payload": { "tabId": 7, "region": "tabStrip", "selectAll": false } });
    assert_eq!(serde_json::to_value(&env).unwrap(), wire);
    assert_eq!(serde_json::from_value::<EventEnvelope>(wire).unwrap(), env);
    for (region, name) in [
        (ChromeFocusRegion::Toolbar, "toolbar"),
        (ChromeFocusRegion::TabStrip, "tabStrip"),
        (ChromeFocusRegion::Omnibox, "omnibox"),
    ] {
        assert_eq!(serde_json::to_value(region).unwrap(), name);
    }
}

#[test]
fn url_display_comes_with_the_url_and_null_clears_it() {
    let mut up = TabUpdate::new(t());
    up.url = Some("https://accounts.example.com.vn/login?x=1".into());
    up.display = Some(Some(UrlDisplay {
        host: "accounts.example.com.vn".into(),
        registrable_domain: Some("example.com.vn".into()),
    }));
    assert_eq!(
        serde_json::to_value(&up).unwrap(),
        json!({ "tabId": 7, "url": "https://accounts.example.com.vn/login?x=1", "display": { "host": "accounts.example.com.vn", "registrableDomain": "example.com.vn" } })
    );
    // An IP address has no registrable domain; the field is omitted.
    up.url = Some("http://192.168.1.1/".into());
    up.display = Some(Some(UrlDisplay {
        host: "192.168.1.1".into(),
        registrable_domain: None,
    }));
    assert_eq!(
        serde_json::to_value(&up).unwrap()["display"],
        json!({ "host": "192.168.1.1" })
    );
    // A URL without a host clears the display form with `null`.
    let cleared: TabUpdate =
        serde_json::from_value(json!({ "tabId": 7, "url": "about:blank", "display": null }))
            .unwrap();
    assert_eq!(cleared.display, Some(None));
    assert_eq!(
        serde_json::to_value(&cleared).unwrap(),
        json!({ "tabId": 7, "url": "about:blank", "display": null })
    );
    let absent: TabUpdate = serde_json::from_value(json!({ "tabId": 7, "title": "x" })).unwrap();
    assert_eq!(absent.display, None);
}

#[test]
fn tab_info_carries_display_and_certificate_details_for_the_snapshot() {
    let v = serde_json::to_value(tab_info()).unwrap();
    assert_eq!(
        v["display"],
        json!({ "host": "vnexpress.net", "registrableDomain": "vnexpress.net" })
    );
    assert_eq!(
        v["certificate"],
        json!({ "subject": "CN=example.com", "issuer": "CN=Test CA", "validFromMs": 1_700_000_000_000i64, "validToMs": 1_800_000_000_000i64, "sha256Fingerprint": "AB:CD" })
    );
    // Without details (not HTTPS, or the engine provides none) both fields are omitted.
    let bare = TabInfo {
        display: None,
        certificate: None,
        ..tab_info()
    };
    let v = serde_json::to_value(&bare).unwrap();
    assert!(
        v.get("display").is_none() && v.get("certificate").is_none(),
        "{v}"
    );
    assert_eq!(serde_json::from_value::<TabInfo>(v).unwrap(), bare);
}

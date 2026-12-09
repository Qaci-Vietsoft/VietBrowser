//! The grant matrix (design D5) as an exhaustive table test.

use vb_protocol::{Command, CommandType, Empty, InternalPage, TabId, WindowId, WindowRef};
use vb_security::grants::{Denial, authorize_command, authorize_type, is_granted};
use vb_security::views::{ViewKey, ViewRegistry, ViewRole};
use vb_security::{CallerContext, Grantee, Zone};

/// Expected grants per command, columns: chrome, overlay, settings, history, new-tab, content.
fn expected(c: CommandType) -> [bool; 6] {
    use CommandType as C;
    const Y: bool = true;
    const N: bool = false;
    match c {
        // window.*, tab.*, nav.*, layout.*: chrome yes; overlay tab.activate only; history and
        // new-tab nav.open only.
        C::WindowNew | C::WindowClose | C::WindowSnapshot => [Y, N, N, N, N, N],
        C::TabCreate | C::TabClose | C::TabMove | C::TabReopenClosed => [Y, N, N, N, N, N],
        C::TabActivate => [Y, Y, N, N, N, N],
        C::NavOpen => [Y, N, N, Y, Y, N],
        C::NavBack | C::NavForward | C::NavReload | C::NavStop | C::NavHome => [Y, N, N, N, N, N],
        C::LayoutSetContentInsets => [Y, N, N, N, N, N],
        // omnibox.*: chrome, overlay, new-tab.
        C::OmniboxQuery | C::OmniboxSubmit | C::OmniboxRevert | C::OmniboxRemoveSuggestion => {
            [Y, Y, N, N, Y, N]
        }
        // history.query/delete: history page; history.top: new-tab only.
        C::HistoryQuery | C::HistoryDelete => [N, N, N, Y, N, N],
        C::HistoryTop => [N, N, N, N, Y, N],
        // settings.get: chrome, settings, new-tab (subset); settings.set and reset: settings only.
        C::SettingsGet => [Y, N, Y, N, Y, N],
        C::SettingsSet | C::SettingsReset => [N, N, Y, N, N, N],
        // browsingData.clear: settings and history pages.
        C::BrowsingDataClear => [N, N, Y, Y, N, N],
        // Browser-owned UI answers, not in the D5 table: chrome only.
        C::FullscreenExit
        | C::DialogRespond
        | C::InterstitialRespond
        | C::ExternalSchemeRespond => [Y, N, N, N, N, N],
        // Focus into the web view and restarting the browser, not in the D5 table: chrome only.
        C::FocusContent | C::AppRestart => [Y, N, N, N, N, N],
    }
}

#[test]
fn grant_matrix_matches_design_d5() {
    for &c in CommandType::ALL {
        let row: Vec<bool> = Grantee::ALL.iter().map(|&g| is_granted(g, c)).collect();
        assert_eq!(row, expected(c), "{}", c.as_str());
    }
}

// covers: trust-boundaries/trust-zones#operation-authorized-by-caller-zone
#[test]
fn web_content_is_granted_nothing() {
    let ctx = CallerContext {
        zone: Zone::Content,
        window_id: Some(WindowId(1)),
        tab_id: Some(vb_protocol::TabId(1)),
        page: None,
        origin: "https://evil.example".into(),
    };
    for &c in CommandType::ALL {
        assert!(!is_granted(Grantee::Content, c));
        assert_eq!(authorize_type(&ctx, c), Err(Denial::NoGrants));
    }
}

#[test]
fn focus_content_and_app_restart_are_chrome_only() {
    let w = WindowId(1);
    let mut reg = ViewRegistry::new();
    let chrome = ViewKey::Webview("chrome-1".into());
    reg.register(chrome.clone(), ViewRole::Chrome { window: w });
    let overlay = ViewKey::EngineView(10);
    reg.register(overlay.clone(), ViewRole::Overlay { window: w });
    let mut others = vec![(overlay, Denial::NotGranted)];
    for (i, page) in InternalPage::ALL.into_iter().enumerate() {
        let key = ViewKey::EngineView(20 + i as u64);
        reg.register(
            key.clone(),
            ViewRole::Internal {
                window: w,
                tab: TabId(2 + i as u32),
                page: Some(page),
            },
        );
        others.push((key, Denial::NotGranted));
    }
    let content = ViewKey::EngineView(30);
    reg.register(
        content.clone(),
        ViewRole::Content {
            window: w,
            tab: TabId(9),
            origin: "https://evil.example".into(),
        },
    );
    others.push((content, Denial::NoGrants));

    for c in [CommandType::FocusContent, CommandType::AppRestart] {
        let ctx = reg.context_for(&chrome).unwrap();
        assert_eq!(authorize_type(&ctx, c), Ok(()), "{}", c.as_str());
        for (key, denial) in &others {
            let ctx = reg.context_for(key).unwrap();
            assert_eq!(
                authorize_type(&ctx, c),
                Err(*denial),
                "{} from {key:?}",
                c.as_str()
            );
        }
    }

    // focus.content names a window: the chrome may only name its own.
    let ctx = reg.context_for(&chrome).unwrap();
    let own = Command::FocusContent(WindowRef { window_id: w });
    let other = Command::FocusContent(WindowRef {
        window_id: WindowId(2),
    });
    assert_eq!(authorize_command(&ctx, &own), Ok(()));
    assert_eq!(authorize_command(&ctx, &other), Err(Denial::OtherWindow));
    assert_eq!(
        authorize_command(&ctx, &Command::AppRestart(Empty {})),
        Ok(())
    );
}

#[test]
fn internal_view_without_a_page_has_no_grants() {
    let mut reg = ViewRegistry::new();
    let key = ViewKey::EngineView(9);
    reg.register(
        key.clone(),
        ViewRole::Internal {
            window: WindowId(1),
            tab: vb_protocol::TabId(2),
            page: None,
        },
    );
    let ctx = reg.context_for(&key).unwrap();
    assert_eq!(
        authorize_type(&ctx, CommandType::NavOpen),
        Err(Denial::NoGrants)
    );
    reg.set_internal_page(&key, Some(InternalPage::History));
    let ctx = reg.context_for(&key).unwrap();
    assert_eq!(ctx.origin, "vietbrowser://history");
    assert_eq!(authorize_type(&ctx, CommandType::NavOpen), Ok(()));
    assert_eq!(
        authorize_type(&ctx, CommandType::SettingsSet),
        Err(Denial::NotGranted)
    );
}

#[test]
fn context_comes_only_from_the_registry() {
    let mut reg = ViewRegistry::new();
    let chrome = ViewKey::Webview("main-1".into());
    let content = ViewKey::EngineView(3);
    reg.register(
        chrome.clone(),
        ViewRole::Chrome {
            window: WindowId(1),
        },
    );
    reg.register(
        content.clone(),
        ViewRole::Content {
            window: WindowId(1),
            tab: vb_protocol::TabId(4),
            origin: "https://a.example".into(),
        },
    );
    assert_eq!(reg.context_for(&chrome).unwrap().zone, Zone::Chrome);
    assert_eq!(reg.context_for(&content).unwrap().zone, Zone::Content);
    reg.set_content_origin(&content, "https://b.example");
    assert_eq!(
        reg.context_for(&content).unwrap().origin,
        "https://b.example"
    );
    assert!(
        reg.context_for(&ViewKey::Webview("main-2".into()))
            .is_none()
    );
    reg.unregister(&chrome);
    assert!(reg.context_for(&chrome).is_none());
}

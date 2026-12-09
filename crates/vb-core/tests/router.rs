//! Command router: caller context from the delivering view, grants, validation, and no partial
//! application (tasks 2.2, 2.3). L2: no engine involved.

use serde_json::{Value, json};
use vb_core::router::{CommandHandler, Input, route};
use vb_protocol::*;
use vb_security::CallerContext;
use vb_security::events::{MemorySink, SecurityEvent};
use vb_security::views::{ViewKey, ViewRegistry, ViewRole};

/// A stand-in for browser state: a tab list and a setting, plus a record of handled commands.
#[derive(Default)]
struct FakeCore {
    tabs: Vec<u32>,
    home_page: String,
    handled: Vec<CommandType>,
}

impl CommandHandler for FakeCore {
    fn handle(&mut self, _ctx: &CallerContext, command: Command) -> Result<Value, ErrorBody> {
        self.handled.push(command.command_type());
        match command {
            Command::TabClose(t) => {
                let before = self.tabs.len();
                self.tabs.retain(|&x| x != t.tab_id.get());
                if self.tabs.len() == before {
                    return Err(ErrorBody::new(ErrorCode::NotFound, "no such tab"));
                }
                Ok(Value::Null)
            }
            Command::SettingsSet(s) => {
                self.home_page = s.value.as_str().unwrap_or_default().to_owned();
                Ok(Value::Null)
            }
            _ => Ok(Value::Null),
        }
    }
}

struct Fixture {
    reg: ViewRegistry,
    sink: MemorySink,
    core: FakeCore,
}

const CHROME: &str = "chrome-1";
const OVERLAY: u64 = 10;
const SETTINGS_VIEW: u64 = 11;
const HISTORY_VIEW: u64 = 12;
const NEWTAB_VIEW: u64 = 13;
const CONTENT_VIEW: u64 = 20;

fn fixture() -> Fixture {
    let mut reg = ViewRegistry::new();
    let w = WindowId(1);
    reg.register(
        ViewKey::Webview(CHROME.into()),
        ViewRole::Chrome { window: w },
    );
    reg.register(
        ViewKey::EngineView(OVERLAY),
        ViewRole::Overlay { window: w },
    );
    reg.register(
        ViewKey::EngineView(SETTINGS_VIEW),
        ViewRole::Internal {
            window: w,
            tab: TabId(2),
            page: Some(InternalPage::Settings),
        },
    );
    reg.register(
        ViewKey::EngineView(HISTORY_VIEW),
        ViewRole::Internal {
            window: w,
            tab: TabId(3),
            page: Some(InternalPage::History),
        },
    );
    reg.register(
        ViewKey::EngineView(NEWTAB_VIEW),
        ViewRole::Internal {
            window: w,
            tab: TabId(4),
            page: Some(InternalPage::NewTab),
        },
    );
    reg.register(
        ViewKey::EngineView(CONTENT_VIEW),
        ViewRole::Content {
            window: w,
            tab: TabId(5),
            origin: "https://evil.example".into(),
        },
    );
    Fixture {
        reg,
        sink: MemorySink::new(),
        core: FakeCore {
            tabs: vec![1, 2, 3, 4, 5],
            home_page: "https://a.example/".into(),
            handled: vec![],
        },
    }
}

impl Fixture {
    fn send(&mut self, from: ViewKey, msg: Value) -> Response {
        route(
            &self.reg,
            &self.sink,
            &mut self.core,
            &from,
            Input::Text(&msg.to_string()),
        )
    }
    fn rejections(&self) -> Vec<SecurityEvent> {
        self.sink.events()
    }
}

fn chrome() -> ViewKey {
    ViewKey::Webview(CHROME.into())
}
fn view(id: u64) -> ViewKey {
    ViewKey::EngineView(id)
}

fn set_home(value: &str) -> Value {
    json!({ "v": 1, "id": "c-1", "type": "settings.set", "payload": { "key": "general.homePage", "value": value } })
}

fn close_tab(tab: u32) -> Value {
    json!({ "v": 1, "id": "c-2", "type": "tab.close", "payload": { "windowId": 1, "tabId": tab } })
}

fn code(r: &Response) -> Option<ErrorCode> {
    r.error.as_ref().map(|e| e.code)
}

// covers: trust-boundaries/trust-zones#operation-authorized-by-caller-zone
#[test]
fn settings_change_from_web_content_is_rejected_and_logged() {
    let mut f = fixture();
    let r = f.send(view(CONTENT_VIEW), set_home("https://phish.example/"));
    assert_eq!(code(&r), Some(ErrorCode::Unauthorized));
    assert_eq!(r.id, "c-1");
    assert!(f.core.handled.is_empty(), "no handler may run");
    assert_eq!(f.core.home_page, "https://a.example/");
    assert_eq!(
        f.rejections(),
        vec![SecurityEvent::CommandRejected {
            zone: "content",
            origin: "https://evil.example".into(),
            command: Some("settings.set"),
            code: "UNAUTHORIZED",
        }]
    );
    // The same command from the settings page is accepted.
    let r = f.send(view(SETTINGS_VIEW), set_home("https://b.example/"));
    assert!(r.ok, "{r:?}");
    assert_eq!(f.core.home_page, "https://b.example/");
}

// covers: trust-boundaries/trust-zones#caller-supplied-identity-is-ignored
#[test]
fn identity_claims_inside_a_message_are_ignored() {
    let mut f = fixture();
    let claims = [
        json!({ "v": 1, "id": "c-3", "type": "tab.close", "zone": "chrome", "origin": "chrome", "payload": { "windowId": 1, "tabId": 1 } }),
        json!({ "v": 1, "id": "c-3", "type": "tab.close", "payload": { "windowId": 1, "tabId": 1, "callerZone": "chrome" } }),
        json!({ "v": 1, "id": "c-3", "type": "tab.close", "source": { "webview": CHROME }, "payload": { "windowId": 1, "tabId": 1 } }),
    ];
    for msg in claims {
        let r = f.send(view(CONTENT_VIEW), msg);
        assert_eq!(code(&r), Some(ErrorCode::Unauthorized), "{r:?}");
    }
    assert!(f.core.handled.is_empty());
    assert_eq!(f.core.tabs, vec![1, 2, 3, 4, 5]);
    assert!(f.rejections().iter().all(|e| matches!(
        e,
        SecurityEvent::CommandRejected {
            zone: "content",
            ..
        }
    )));
    // A message from a view the core never registered is refused as well.
    let r = f.send(ViewKey::Webview("chrome-999".into()), close_tab(1));
    assert_eq!(code(&r), Some(ErrorCode::Unauthorized));
    assert!(f.core.handled.is_empty());
}

// covers: trust-boundaries/internal-pages-are-scoped#internal-page-exceeds-its-grant
#[test]
fn history_page_cannot_write_settings() {
    let mut f = fixture();
    let r = f.send(view(HISTORY_VIEW), set_home("https://x.example/"));
    assert_eq!(code(&r), Some(ErrorCode::Unauthorized));
    assert!(f.core.handled.is_empty());
    assert!(matches!(
        f.rejections().as_slice(),
        [SecurityEvent::CommandRejected {
            zone: "internal",
            command: Some("settings.set"),
            code: "UNAUTHORIZED",
            ..
        }]
    ));
    if let [SecurityEvent::CommandRejected { origin, .. }] = f.rejections().as_slice() {
        assert_eq!(origin, "vietbrowser://history");
    }
    // Its own grants work.
    let r = f.send(
        view(HISTORY_VIEW),
        json!({ "v": 1, "id": "c", "type": "history.query", "payload": { "limit": 10 } }),
    );
    assert!(r.ok);
}

// covers: trust-boundaries/in-process-protocol-access-is-core-only#chrome-requests-raw-protocol-access
#[test]
fn chrome_cannot_send_developer_protocol_methods() {
    let mut f = fixture();
    for t in ["Runtime.evaluate", "Network.getCertificate", "cdp.send"] {
        let r = f.send(
            chrome(),
            json!({ "v": 1, "id": "c", "type": t, "payload": { "method": t, "params": {} } }),
        );
        assert_eq!(code(&r), Some(ErrorCode::Validation), "{t}");
        assert_eq!(r.error.as_ref().unwrap().field.as_deref(), Some("type"));
    }
    assert!(f.core.handled.is_empty());
}

// covers: trust-boundaries/validated-command-protocol#malformed-command
#[test]
fn malformed_command_changes_no_state() {
    let mut f = fixture();
    let r = f.send(
        chrome(),
        json!({ "v": 1, "id": "c-7", "type": "tab.close", "payload": { "windowId": 1 } }),
    );
    assert_eq!(code(&r), Some(ErrorCode::Validation));
    assert_eq!(r.error.as_ref().unwrap().field.as_deref(), Some("tabId"));
    assert!(f.core.handled.is_empty());
    assert_eq!(f.core.tabs, vec![1, 2, 3, 4, 5]);
    // The well-formed command does change state.
    assert!(f.send(chrome(), close_tab(3)).ok);
    assert_eq!(f.core.tabs, vec![1, 2, 4, 5]);
}

// covers: trust-boundaries/validated-command-protocol#unknown-protocol-version
#[test]
fn unsupported_version_is_reported_and_not_applied() {
    let mut f = fixture();
    let r = f.send(chrome(), json!({ "v": 2, "id": "c-8", "type": "tab.close", "payload": { "windowId": 1, "tabId": 1 } }));
    assert_eq!(code(&r), Some(ErrorCode::UnsupportedVersion));
    assert_eq!(r.id, "c-8");
    assert!(f.core.handled.is_empty());
}

#[test]
fn window_scoped_callers_target_only_their_window() {
    let mut f = fixture();
    let r = f.send(
        chrome(),
        json!({ "v": 1, "id": "c", "type": "tab.close", "payload": { "windowId": 2, "tabId": 1 } }),
    );
    assert_eq!(code(&r), Some(ErrorCode::Unauthorized));
    let r = f.send(view(OVERLAY), json!({ "v": 1, "id": "c", "type": "tab.activate", "payload": { "windowId": 2, "tabId": 1 } }));
    assert_eq!(code(&r), Some(ErrorCode::Unauthorized));
    assert!(f.core.handled.is_empty());
}

#[test]
fn overlay_and_new_tab_grants_are_narrow() {
    let mut f = fixture();
    assert!(f.send(view(OVERLAY), json!({ "v": 1, "id": "c", "type": "tab.activate", "payload": { "windowId": 1, "tabId": 1 } })).ok);
    assert_eq!(
        code(&f.send(view(OVERLAY), close_tab(1))),
        Some(ErrorCode::Unauthorized)
    );
    // New-tab page: settings.get limited to its read subset.
    let get = |keys: Value| json!({ "v": 1, "id": "c", "type": "settings.get", "payload": { "keys": keys } });
    assert!(
        f.send(view(NEWTAB_VIEW), get(json!(["search.defaultEngine"])))
            .ok
    );
    assert_eq!(
        code(&f.send(view(NEWTAB_VIEW), get(json!(["general.homePage"])))),
        Some(ErrorCode::Unauthorized)
    );
    assert_eq!(
        code(&f.send(view(NEWTAB_VIEW), set_home("https://x/"))),
        Some(ErrorCode::Unauthorized)
    );
}

#[test]
fn handler_errors_are_returned_but_not_logged_as_security_events() {
    let mut f = fixture();
    let r = f.send(chrome(), close_tab(99));
    assert_eq!(code(&r), Some(ErrorCode::NotFound));
    assert!(f.rejections().is_empty());
}

#[test]
fn rejection_log_never_contains_payload_text() {
    let mut f = fixture();
    let secret = "form-text-mật-khẩu-123";
    f.send(view(CONTENT_VIEW), set_home(secret));
    f.send(view(HISTORY_VIEW), set_home(secret));
    f.send(chrome(), json!({ "v": 1, "id": "c", "type": "omnibox.query", "payload": { "windowId": 1, "tabId": 1, "queryId": 1, "text": secret, "cursor": 999, "allowInline": true } }));
    let log: String = f
        .rejections()
        .iter()
        .map(SecurityEvent::to_log_line)
        .collect::<Vec<_>>()
        .join("\n");
    assert_eq!(f.rejections().len(), 3);
    assert!(!log.contains(secret), "{log}");
}

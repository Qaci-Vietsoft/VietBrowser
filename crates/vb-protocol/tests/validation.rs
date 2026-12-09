//! Schema validation (task 2.2): unknown type, unsupported version, missing fields, range checks.
//! Validation is pure, so a rejected command cannot be partially applied; the router tests in
//! vb-core additionally check that browser state is unchanged after a rejection.

use serde_json::{Value, json};
use vb_protocol::validate::{Rejected, parse_command, parse_envelope};
use vb_protocol::*;

fn reject(v: Value) -> Rejected {
    parse_command(&v.to_string()).expect_err(&format!("expected rejection of {v}"))
}

fn assert_validation(v: Value, field: Option<&str>) {
    let r = reject(v.clone());
    assert_eq!(r.error.code, ErrorCode::Validation, "{v}: {r:?}");
    assert_eq!(r.error.field.as_deref(), field, "{v}: {r:?}");
}

// covers: trust-boundaries/validated-command-protocol#malformed-command
#[test]
fn tab_command_without_tab_id_is_a_validation_error() {
    let r =
        reject(json!({ "v": 1, "id": "c-1", "type": "tab.close", "payload": { "windowId": 1 } }));
    assert_eq!(r.id.as_deref(), Some("c-1"));
    assert_eq!(r.error.code, ErrorCode::Validation);
    assert_eq!(r.error.field.as_deref(), Some("tabId"));
}

// covers: trust-boundaries/validated-command-protocol#unknown-protocol-version
#[test]
fn unsupported_versions_are_rejected() {
    for v in [json!(0), json!(2), json!(999), json!(4294967297u64)] {
        let r = reject(
            json!({ "v": v, "id": "c-2", "type": "tab.close", "payload": { "windowId": 1, "tabId": 7 } }),
        );
        assert_eq!(r.error.code, ErrorCode::UnsupportedVersion, "v={v}");
        assert_eq!(r.id.as_deref(), Some("c-2"));
    }
    // A non-integer or missing version is malformed, not merely unsupported.
    assert_validation(
        json!({ "v": "1", "id": "c", "type": "tab.close", "payload": {} }),
        Some("v"),
    );
    assert_validation(
        json!({ "v": 1.5, "id": "c", "type": "tab.close", "payload": {} }),
        Some("v"),
    );
    assert_validation(
        json!({ "id": "c", "type": "tab.close", "payload": {} }),
        Some("v"),
    );
}

// covers: trust-boundaries/validated-command-protocol#malformed-command
#[test]
fn unknown_types_are_rejected() {
    for t in [
        "tab.destroy",
        "",
        "TAB.CLOSE",
        "tab",
        "window.new ",
        "settings.setAll",
    ] {
        assert_validation(
            json!({ "v": 1, "id": "c", "type": t, "payload": {} }),
            Some("type"),
        );
    }
}

// covers: trust-boundaries/in-process-protocol-access-is-core-only#chrome-requests-raw-protocol-access
#[test]
fn raw_developer_protocol_methods_do_not_exist_in_the_schema() {
    for method in [
        "Network.getCertificate",
        "Runtime.evaluate",
        "Page.navigate",
        "Security.enable",
        "cdp.send",
        "devtools.call",
        "engine.callDevToolsProtocolMethod",
    ] {
        assert_validation(
            json!({ "v": 1, "id": "c", "type": method, "payload": { "params": {} } }),
            Some("type"),
        );
    }
    // Smuggling a method into a valid command's payload or envelope is rejected too.
    assert_validation(
        json!({ "v": 1, "id": "c", "type": "tab.close", "payload": { "windowId": 1, "tabId": 7, "method": "Runtime.evaluate" } }),
        Some("method"),
    );
    assert_validation(
        json!({ "v": 1, "id": "c", "type": "tab.close", "method": "Runtime.evaluate", "payload": { "windowId": 1, "tabId": 7 } }),
        Some("method"),
    );
}

#[test]
fn envelope_errors() {
    assert_validation(json!([1, 2]), None);
    assert_validation(json!("tab.close"), None);
    assert_validation(
        json!({ "v": 1, "type": "tab.close", "payload": {} }),
        Some("id"),
    );
    assert_validation(
        json!({ "v": 1, "id": "", "type": "tab.close", "payload": {} }),
        Some("id"),
    );
    assert_validation(
        json!({ "v": 1, "id": "a b", "type": "tab.close", "payload": {} }),
        Some("id"),
    );
    assert_validation(
        json!({ "v": 1, "id": "x".repeat(65), "type": "tab.close", "payload": {} }),
        Some("id"),
    );
    assert_validation(
        json!({ "v": 1, "id": 7, "type": "tab.close", "payload": {} }),
        Some("id"),
    );
    assert_validation(json!({ "v": 1, "id": "c", "payload": {} }), Some("type"));
    assert_validation(
        json!({ "v": 1, "id": "c", "type": 3, "payload": {} }),
        Some("type"),
    );
    assert_validation(
        json!({ "v": 1, "id": "c", "type": "window.new" }),
        Some("payload"),
    );
    assert_validation(
        json!({ "v": 1, "id": "c", "type": "window.new", "payload": null }),
        Some("payload"),
    );
    assert_validation(
        json!({ "v": 1, "id": "c", "type": "window.new", "payload": [] }),
        Some("payload"),
    );

    let r = parse_command("{ not json").unwrap_err();
    assert_eq!((r.error.code, r.id), (ErrorCode::Validation, None));

    let big = format!(
        r#"{{"v":1,"id":"c","type":"omnibox.submit","payload":{{"windowId":1,"tabId":1,"text":"{}","disposition":"currentTab"}}}}"#,
        "a".repeat(limits::MAX_COMMAND_BYTES)
    );
    assert_eq!(
        parse_command(&big).unwrap_err().error.code,
        ErrorCode::Validation
    );
}

#[test]
fn payload_schema_errors_name_the_field() {
    let base =
        |payload: Value| json!({ "v": 1, "id": "c", "type": "tab.move", "payload": payload });
    assert_validation(base(json!({ "windowId": 1, "tabId": 2 })), Some("toIndex"));
    assert_validation(
        base(json!({ "windowId": 1, "tabId": "2", "toIndex": 0 })),
        Some("tabId"),
    );
    assert_validation(
        base(json!({ "windowId": 1, "tabId": -2, "toIndex": 0 })),
        Some("tabId"),
    );
    assert_validation(
        base(json!({ "windowId": 1, "tabId": 2.5, "toIndex": 0 })),
        Some("tabId"),
    );
    assert_validation(
        base(json!({ "windowId": 1, "tabId": 2, "toIndex": 0, "extra": true })),
        Some("extra"),
    );
    assert_validation(
        json!({ "v": 1, "id": "c", "type": "nav.open", "payload": { "windowId": 1, "url": "https://a/", "disposition": "sideways" } }),
        Some("disposition"),
    );
    assert_validation(
        json!({ "v": 1, "id": "c", "type": "browsingData.clear", "payload": { "kinds": { "history": true, "cookies": false }, "range": "allTime" } }),
        Some("kinds.cache"),
    );
}

#[test]
fn range_checks() {
    let cases: Vec<(Value, &str)> = vec![
        (
            json!({ "type": "tab.close", "payload": { "windowId": 1, "tabId": 0 } }),
            "tabId",
        ),
        (
            json!({ "type": "tab.close", "payload": { "windowId": 0, "tabId": 1 } }),
            "windowId",
        ),
        (
            json!({ "type": "tab.move", "payload": { "windowId": 1, "tabId": 1, "toIndex": 10001 } }),
            "toIndex",
        ),
        (
            json!({ "type": "tab.create", "payload": { "windowId": 1, "url": "" } }),
            "url",
        ),
        (
            json!({ "type": "nav.open", "payload": { "windowId": 1, "url": "", "disposition": "currentTab" } }),
            "url",
        ),
        (
            json!({ "type": "nav.open", "payload": { "windowId": 1, "url": "h".repeat(limits::MAX_URL_LEN + 1), "disposition": "currentTab" } }),
            "url",
        ),
        (
            json!({ "type": "nav.open", "payload": { "windowId": 1, "url": "https://a/\u{0}", "disposition": "currentTab" } }),
            "url",
        ),
        (
            json!({ "type": "omnibox.query", "payload": { "windowId": 1, "tabId": 1, "queryId": 1, "text": "phở", "cursor": 4, "allowInline": true } }),
            "cursor",
        ),
        (
            json!({ "type": "omnibox.query", "payload": { "windowId": 1, "tabId": 1, "queryId": 0, "text": "", "cursor": 0, "allowInline": true } }),
            "queryId",
        ),
        (
            json!({ "type": "omnibox.submit", "payload": { "windowId": 1, "tabId": 1, "text": "", "disposition": "currentTab" } }),
            "text",
        ),
        (
            json!({ "type": "layout.setContentInsets", "payload": { "windowId": 1, "top": -1.0, "right": 0, "bottom": 0, "left": 0, "scale": 1 } }),
            "top",
        ),
        (
            json!({ "type": "layout.setContentInsets", "payload": { "windowId": 1, "top": 0, "right": 1e9, "bottom": 0, "left": 0, "scale": 1 } }),
            "right",
        ),
        (
            json!({ "type": "layout.setContentInsets", "payload": { "windowId": 1, "top": 0, "right": 0, "bottom": 0, "left": 0, "scale": 0 } }),
            "scale",
        ),
        (
            json!({ "type": "history.query", "payload": { "limit": 0 } }),
            "limit",
        ),
        (
            json!({ "type": "history.query", "payload": { "limit": 501 } }),
            "limit",
        ),
        (
            json!({ "type": "history.query", "payload": { "limit": 10, "before": -1 } }),
            "before",
        ),
        (json!({ "type": "history.delete", "payload": {} }), "ids"),
        (
            json!({ "type": "history.delete", "payload": { "host": "a.example", "range": "lastHour" } }),
            "ids",
        ),
        (
            json!({ "type": "history.delete", "payload": { "ids": [] } }),
            "ids",
        ),
        (
            json!({ "type": "history.delete", "payload": { "ids": [0] } }),
            "ids",
        ),
        (
            json!({ "type": "history.top", "payload": { "limit": 51 } }),
            "limit",
        ),
        (
            json!({ "type": "settings.get", "payload": { "keys": ["general.home page"] } }),
            "keys",
        ),
        (
            json!({ "type": "settings.set", "payload": { "key": "", "value": 1 } }),
            "key",
        ),
        (
            json!({ "type": "settings.reset", "payload": { "section": "../etc" } }),
            "section",
        ),
        (
            json!({ "type": "browsingData.clear", "payload": { "kinds": { "history": false, "cookies": false, "cache": false }, "range": "allTime" } }),
            "kinds",
        ),
        (
            json!({ "type": "dialog.respond", "payload": { "dialogId": 0, "accept": true } }),
            "dialogId",
        ),
    ];
    for (mut v, field) in cases {
        v["v"] = json!(1);
        v["id"] = json!("c-9");
        assert_validation(v, Some(field));
    }
}

#[test]
fn messages_never_echo_payload_values() {
    let secret = "MẬT-KHẨU-BÍ-MẬT-12345";
    for v in [
        json!({ "v": 1, "id": "c", "type": "tab.close", "payload": { "windowId": 1, "tabId": secret } }),
        json!({ "v": 1, "id": "c", "type": "nav.open", "payload": { "windowId": 1, "url": "x", "disposition": secret } }),
        json!({ "v": 1, "id": "c", "type": "omnibox.query", "payload": { "windowId": 1, "tabId": 1, "queryId": 1, "text": secret, "cursor": 999, "allowInline": false } }),
        json!({ "v": 1, "id": "c", "type": secret, "payload": {} }),
    ] {
        let r = reject(v);
        assert!(!format!("{:?}", r.error).contains(secret), "{:?}", r.error);
    }
}

#[test]
fn envelope_stage_exposes_the_type_before_the_payload_is_checked() {
    // The router authorizes on the type alone; a payload error surfaces only in stage 2.
    let raw = parse_envelope(r#"{"v":1,"id":"c-5","type":"settings.set","payload":{"bogus":1}}"#)
        .unwrap();
    assert_eq!(raw.command_type, CommandType::SettingsSet);
    assert_eq!(raw.id, "c-5");
    let r = raw.into_command().unwrap_err();
    assert_eq!(r.error.field.as_deref(), Some("bogus"));
}

#[test]
fn focus_content_and_app_restart_are_validated() {
    let (_, c) =
        parse_command(r#"{"v":1,"id":"c","type":"focus.content","payload":{"windowId":2}}"#)
            .unwrap();
    assert_eq!(
        c,
        Command::FocusContent(WindowRef {
            window_id: WindowId(2)
        })
    );
    let (_, c) = parse_command(r#"{"v":1,"id":"c","type":"app.restart","payload":{}}"#).unwrap();
    assert_eq!(c, Command::AppRestart(Empty {}));

    let cmd =
        |ty: &str, payload: Value| json!({ "v": 1, "id": "c", "type": ty, "payload": payload });
    assert_validation(cmd("focus.content", json!({})), Some("windowId"));
    assert_validation(
        cmd("focus.content", json!({ "windowId": 0 })),
        Some("windowId"),
    );
    assert_validation(
        cmd("focus.content", json!({ "windowId": "1" })),
        Some("windowId"),
    );
    assert_validation(
        cmd("focus.content", json!({ "windowId": 1, "tabId": 3 })),
        Some("tabId"),
    );
    // app.restart takes nothing: no reason, no delay, no arguments for the new process.
    assert_validation(
        cmd("app.restart", json!({ "args": ["--no-sandbox"] })),
        Some("args"),
    );
    assert_validation(
        json!({ "v": 1, "id": "c", "type": "app.restart", "payload": null }),
        Some("payload"),
    );
}

#[test]
fn optional_fields_may_be_omitted() {
    let (_, c) =
        parse_command(r#"{"v":1,"id":"c","type":"tab.create","payload":{"windowId":2}}"#).unwrap();
    assert_eq!(
        c,
        Command::TabCreate(TabCreate {
            window_id: WindowId(2),
            after_tab_id: None,
            url: None
        })
    );
    let (_, c) = parse_command(
        r#"{"v":1,"id":"c","type":"settings.set","payload":{"key":"a.b","value":null}}"#,
    )
    .unwrap();
    assert_eq!(
        c,
        Command::SettingsSet(SettingsSet {
            key: "a.b".into(),
            value: Value::Null,
            confirmed: false
        })
    );
}

//! Diagnostics log, security event log and timing markers (tasks 2.7, 2.19).

use serde_json::{Value, json};
use std::fs;
use vb_core::diagnostics::{
    DiagnosticsLog, Field, MAX_FILE_BYTES, MAX_FILES, Marker, Markers, RedactedUrl,
};
use vb_core::router::{CommandHandler, Input, route};
use vb_protocol::{Command, ErrorBody, InternalPage, TabId, WindowId};
use vb_security::CallerContext;
use vb_security::events::{SecurityEvent, SecuritySink};
use vb_security::views::{ViewKey, ViewRegistry, ViewRole};

fn all_text(log: &DiagnosticsLog) -> String {
    log.files()
        .iter()
        .map(|p| fs::read_to_string(p).unwrap())
        .collect()
}

// covers: browser-shell/diagnostics-without-personal-data#url-redaction
#[test]
fn navigation_entries_keep_only_scheme_and_host() {
    let dir = tempfile::tempdir().unwrap();
    let log = DiagnosticsLog::open(dir.path()).unwrap();
    let url = "https://user:secret@mail.example.com:8443/inbox?token=ABC123&q=mật+khẩu#frag";
    log.log(
        "navigation",
        &[
            ("event", Field::Static("committed")),
            ("url", Field::Url(RedactedUrl::new(url))),
        ],
    );
    let text = all_text(&log);
    assert!(text.contains("url=\"https://mail.example.com\""), "{text}");
    for leak in [
        "token", "ABC123", "inbox", "secret", "user", "mật", "frag", "8443",
    ] {
        assert!(!text.contains(leak), "leaked {leak}: {text}");
    }
}

/// A handler that must never run: every command sent below is rejected before dispatch.
struct NoDispatch;

impl CommandHandler for NoDispatch {
    fn handle(&mut self, _: &CallerContext, c: Command) -> Result<Value, ErrorBody> {
        panic!("rejected command dispatched: {:?}", c.command_type());
    }
}

// covers: trust-boundaries/security-event-logging#log-contains-no-page-content
#[test]
fn rejected_commands_are_logged_without_page_content() {
    let dir = tempfile::tempdir().unwrap();
    let log = DiagnosticsLog::open(dir.path()).unwrap();
    let mut reg = ViewRegistry::new();
    let content = ViewKey::EngineView(20);
    reg.register(
        content.clone(),
        ViewRole::Content {
            window: WindowId(1),
            tab: TabId(4),
            origin: "https://evil.example".into(),
        },
    );
    let history = ViewKey::EngineView(12);
    reg.register(
        history.clone(),
        ViewRole::Internal {
            window: WindowId(1),
            tab: TabId(3),
            page: Some(InternalPage::History),
        },
    );
    let secret = "ZqvUniquePageText7731 mật khẩu của tôi";
    let sends = [
        // Web content may send nothing: rejected by zone.
        (
            &content,
            json!({ "v": 1, "id": "a", "type": "settings.set",
                    "payload": { "key": "general.homePage", "value": secret } }),
        ),
        // An internal page exceeding its grant, with page text in a URL query.
        (
            &history,
            json!({ "v": 1, "id": "b", "type": "nav.open",
                    "payload": { "windowId": 1, "url": format!("https://mail.example/inbox?q={secret}") } }),
        ),
        // A malformed payload carrying page text in an unknown field.
        (
            &history,
            json!({ "v": 1, "id": "c", "type": "history.query",
                    "payload": { "text": "x", "formField": secret } }),
        ),
    ];
    for (view, msg) in sends {
        let r = route(&reg, &log, &mut NoDispatch, view, Input::Value(&msg));
        assert!(!r.ok, "{msg}");
    }
    let text = all_text(&log);
    assert_eq!(
        text.matches("security command_rejected").count(),
        3,
        "{text}"
    );
    for leak in [
        "ZqvUniquePageText7731",
        "mật khẩu",
        "inbox",
        "mail.example",
        "formField",
    ] {
        assert!(!text.contains(leak), "log contains {leak}: {text}");
    }
    // The raw bytes too (no other encoding of the text).
    for f in log.files() {
        let bytes = fs::read(f).unwrap();
        assert!(!bytes.windows(21).any(|w| w == b"ZqvUniquePageText7731"));
    }
}

#[test]
fn security_event_values_are_escaped_onto_one_line() {
    let dir = tempfile::tempdir().unwrap();
    let log = DiagnosticsLog::open(dir.path()).unwrap();
    log.record(SecurityEvent::EnvironmentVariableIgnored {
        name: "WEBKIT_INSPECTOR_SERVER\nforged line".into(),
    });
    let text = all_text(&log);
    assert_eq!(text.lines().count(), 1, "{text}");
}

#[test]
fn rotation_keeps_at_most_five_files_of_five_megabytes() {
    assert_eq!((MAX_FILE_BYTES, MAX_FILES), (5 * 1024 * 1024, 5));
    let dir = tempfile::tempdir().unwrap();
    let log = DiagnosticsLog::open(dir.path()).unwrap();
    let filler = "x".repeat(1000);
    // ~31 MB of entries: more than the 25 MB the rotation keeps.
    for _ in 0..31_000 {
        log.log(
            "filler",
            &[(
                "pad",
                Field::Static(Box::leak(filler.clone().into_boxed_str())),
            )],
        );
    }
    let files = log.files();
    assert_eq!(files.len(), 5, "{files:?}");
    for f in &files {
        let len = fs::metadata(f).unwrap().len();
        assert!(len <= MAX_FILE_BYTES, "{} is {len} bytes", f.display());
    }
    assert!(!dir.path().join("diagnostics-5.log").exists());
    let total: u64 = files.iter().map(|f| fs::metadata(f).unwrap().len()).sum();
    assert!(
        total > 20 * 1024 * 1024 && total <= 25 * 1024 * 1024,
        "{total}"
    );
}

#[test]
fn rotation_order_is_newest_first() {
    let dir = tempfile::tempdir().unwrap();
    let log = DiagnosticsLog::with_limits(dir.path(), 200, 3).unwrap();
    for i in 0..20 {
        log.log("seq", &[("n", Field::Int(i))]);
    }
    let files = log.files();
    assert_eq!(files.len(), 3);
    let first_n = |p: &std::path::Path| -> i64 {
        let t = fs::read_to_string(p).unwrap();
        t.lines()
            .next()
            .unwrap()
            .rsplit("n=")
            .next()
            .unwrap()
            .parse()
            .unwrap()
    };
    assert!(first_n(&files[0]) > first_n(&files[1]) && first_n(&files[1]) > first_n(&files[2]));
}

#[test]
fn markers_are_monotonic_and_logged() {
    let dir = tempfile::tempdir().unwrap();
    let log = DiagnosticsLog::open(dir.path()).unwrap();
    let m = Markers::new();
    m.mark(Marker::WindowShown, None, Some(&log));
    m.mark(Marker::OmniboxReady, None, Some(&log));
    m.mark(Marker::TabCreated, Some(3), Some(&log));
    let r = m.records();
    assert_eq!(
        r.iter().map(|x| x.marker).collect::<Vec<_>>(),
        [
            Marker::ProcessStart,
            Marker::WindowShown,
            Marker::OmniboxReady,
            Marker::TabCreated
        ]
    );
    assert!(r.windows(2).all(|w| w[0].t_ms <= w[1].t_ms));
    let text = all_text(&log);
    for name in ["window_shown", "omnibox_ready", "tab_created"] {
        assert!(
            text.contains(&format!("marker name={name} t_ms=")),
            "{text}"
        );
    }
    assert!(text.contains("tab=3"));
}

// covers: browser-shell/performance-instrumentation#markers-disabled-from-network
#[test]
fn diagnostics_and_markers_have_no_network_code() {
    // The markers and the log live in vb-core, which has no networking dependency and no socket
    // code; this static check fails if either is introduced.
    let src = include_str!("../src/diagnostics.rs");
    for needle in [
        "std::net",
        "TcpStream",
        "UdpSocket",
        "reqwest",
        "hyper",
        "ureq",
        "http://",
        "https://",
    ] {
        let code: String = src
            .lines()
            .filter(|l| !l.trim_start().starts_with("//"))
            .collect::<Vec<_>>()
            .join("\n");
        assert!(!code.contains(needle), "diagnostics.rs contains {needle}");
    }
    let manifest = include_str!("../Cargo.toml");
    for dep in ["reqwest", "hyper", "ureq", "curl", "isahc", "surf"] {
        assert!(!manifest.contains(dep), "vb-core depends on {dep}");
    }
}

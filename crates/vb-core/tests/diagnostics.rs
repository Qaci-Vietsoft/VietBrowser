//! Diagnostics log, security event log and timing markers (tasks 2.7, 2.19).

use std::fs;
use vb_core::diagnostics::{
    DiagnosticsLog, Field, MAX_FILE_BYTES, MAX_FILES, Marker, Markers, RedactedUrl,
};
use vb_security::events::{SecurityEvent, SecuritySink};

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

// covers: trust-boundaries/security-event-logging#log-contains-no-page-content
#[test]
fn security_events_are_logged_without_payloads() {
    let dir = tempfile::tempdir().unwrap();
    let log = DiagnosticsLog::open(dir.path()).unwrap();
    // The router builds this event from a rejected command whose payload carried form text; the
    // event type has no field that could hold that text.
    log.record(SecurityEvent::CommandRejected {
        zone: "content",
        origin: "https://evil.example".into(),
        command: Some("settings.set"),
        code: "UNAUTHORIZED",
    });
    let text = all_text(&log);
    assert!(text.contains("security command_rejected zone=content origin=\"https://evil.example\" command=settings.set code=UNAUTHORIZED"), "{text}");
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

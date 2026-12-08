//! URL/scheme policy table tests (task 2.4).

use vb_protocol::InternalPage;
use vb_security::url_policy::{
    BlockReason as B, Decision as D, Frame::*, Initiator::*, decide, redact,
};

fn ext(s: &str) -> D {
    D::External { scheme: s.into() }
}

// covers: navigation/navigate-to-url#navigate-to-https-url
// covers: navigation/navigate-to-url#top-level-data-url-with-html
// covers: navigation/external-protocol-handling#dangerous-scheme
// covers: trust-boundaries/internal-pages-are-scoped#web-content-navigates-to-internal-scheme
#[test]
fn navigation_policy_table() {
    let table: &[(&str, _, _, D)] = &[
        // Ordinary web navigation
        ("https://example.com/", WebContent, TopLevel, D::Allow),
        ("http://example.com/a?b=c", WebContent, TopLevel, D::Allow),
        ("HTTPS://EXAMPLE.COM/", User, TopLevel, D::Allow),
        ("about:blank", WebContent, TopLevel, D::Allow),
        ("about:srcdoc", WebContent, Subframe, D::Allow),
        (
            "about:srcdoc",
            WebContent,
            TopLevel,
            D::Block(B::AboutNotAllowed),
        ),
        ("about:config", User, TopLevel, D::Block(B::AboutNotAllowed)),
        // Script URLs: never, from anyone, in any frame
        (
            "javascript:alert(1)",
            WebContent,
            TopLevel,
            D::Block(B::ScriptUrl),
        ),
        (
            "JavaScript:alert(1)",
            User,
            TopLevel,
            D::Block(B::ScriptUrl),
        ),
        (
            "  javascript:alert(1)",
            WebContent,
            Subframe,
            D::Block(B::ScriptUrl),
        ),
        (
            "vbscript:msgbox",
            WebContent,
            TopLevel,
            D::Block(B::ScriptUrl),
        ),
        // data: top level: images (not SVG) and plain text only
        (
            "data:text/html,<script>alert(1)</script>",
            WebContent,
            TopLevel,
            D::Block(B::DataUrlNotAllowed),
        ),
        (
            "data:text/html;base64,PHNjcmlwdD4=",
            User,
            TopLevel,
            D::Block(B::DataUrlNotAllowed),
        ),
        (
            "data:TEXT/HTML,<b>x</b>",
            WebContent,
            TopLevel,
            D::Block(B::DataUrlNotAllowed),
        ),
        (
            "data:application/xhtml+xml,<x/>",
            WebContent,
            TopLevel,
            D::Block(B::DataUrlNotAllowed),
        ),
        (
            "data:image/svg+xml,<svg onload=alert(1)>",
            WebContent,
            TopLevel,
            D::Block(B::DataUrlNotAllowed),
        ),
        (
            "data:image/png;base64,iVBORw0KGgo=",
            WebContent,
            TopLevel,
            D::Allow,
        ),
        (
            "data:text/plain;charset=utf-8,xin%20ch%C3%A0o",
            WebContent,
            TopLevel,
            D::Allow,
        ),
        ("data:,hello", WebContent, TopLevel, D::Allow),
        ("data:text/html,<b>x</b>", WebContent, Subframe, D::Allow),
        // file: only when the user opens it
        (
            "file:///etc/passwd",
            WebContent,
            TopLevel,
            D::Block(B::FileFromWeb),
        ),
        (
            "file:///etc/passwd",
            WebContent,
            Subframe,
            D::Block(B::FileFromWeb),
        ),
        ("file:///home/u/doc.html", User, TopLevel, D::Allow),
        // The internal scheme: browser-owned UI only
        (
            "vietbrowser://settings",
            User,
            TopLevel,
            D::Internal(InternalPage::Settings),
        ),
        (
            "vietbrowser://history/",
            User,
            TopLevel,
            D::Internal(InternalPage::History),
        ),
        (
            "VIETBROWSER://NewTab",
            User,
            TopLevel,
            D::Internal(InternalPage::NewTab),
        ),
        (
            "vietbrowser://settings",
            WebContent,
            TopLevel,
            D::Block(B::InternalFromContent),
        ),
        (
            "vietbrowser://settings",
            WebContent,
            Subframe,
            D::Block(B::InternalFromContent),
        ),
        (
            "vietbrowser://nope",
            User,
            TopLevel,
            D::Block(B::UnknownInternalPage),
        ),
        // The application's IPC and asset origins
        (
            "ipc://localhost/plugin:x|y",
            WebContent,
            TopLevel,
            D::Block(B::AppInternal),
        ),
        (
            "ipc://localhost/",
            WebContent,
            Subframe,
            D::Block(B::AppInternal),
        ),
        (
            "tauri://localhost/index.html",
            WebContent,
            TopLevel,
            D::Block(B::AppInternal),
        ),
        (
            "tauri://localhost/",
            User,
            TopLevel,
            D::Block(B::AppInternal),
        ),
        (
            "http://ipc.localhost/cmd",
            WebContent,
            TopLevel,
            D::Block(B::AppInternal),
        ),
        (
            "https://tauri.localhost/",
            WebContent,
            Subframe,
            D::Block(B::AppInternal),
        ),
        (
            "http://IPC.LOCALHOST./x",
            WebContent,
            TopLevel,
            D::Block(B::AppInternal),
        ),
        // External applications: prompt (with a gesture) unless blocklisted
        ("mailto:a@example.com", WebContent, TopLevel, ext("mailto")),
        ("tel:+84123456789", WebContent, TopLevel, ext("tel")),
        ("zalo://chat?x=1", WebContent, TopLevel, ext("zalo")),
        ("mailto:a@example.com", WebContent, Subframe, ext("mailto")),
        (
            "ms-msdt:/id PCWDiagnostic",
            WebContent,
            TopLevel,
            D::Block(B::BlockedScheme),
        ),
        ("MS-MSDT:/id x", User, TopLevel, D::Block(B::BlockedScheme)),
        (
            "search-ms:query=x",
            WebContent,
            TopLevel,
            D::Block(B::BlockedScheme),
        ),
        (
            "ms-officecmd:{}",
            WebContent,
            TopLevel,
            D::Block(B::BlockedScheme),
        ),
        (
            "ms-word:ofe|u|http://x/a.docx",
            WebContent,
            TopLevel,
            D::Block(B::BlockedScheme),
        ),
        (
            "chrome://settings",
            WebContent,
            TopLevel,
            D::Block(B::BlockedScheme),
        ),
        (
            "view-source:https://a/",
            WebContent,
            TopLevel,
            D::Block(B::BlockedScheme),
        ),
        (
            "blob:https://a.example/uuid",
            WebContent,
            TopLevel,
            D::Block(B::BlockedScheme),
        ),
        (
            "blob:https://a.example/uuid",
            WebContent,
            Subframe,
            D::Allow,
        ),
        // Not URLs
        ("example.com", User, TopLevel, D::Block(B::Malformed)),
        ("", WebContent, TopLevel, D::Block(B::Malformed)),
        ("://x", WebContent, TopLevel, D::Block(B::Malformed)),
    ];
    for (url, initiator, frame, want) in table {
        assert_eq!(
            &decide(url, *initiator, *frame),
            want,
            "{url} {initiator:?} {frame:?}"
        );
    }
}

#[test]
fn redaction_keeps_scheme_and_host_only() {
    assert_eq!(
        redact("https://user:pw@mail.example.com:8443/inbox?token=SECRET#x"),
        "https://mail.example.com"
    );
    assert_eq!(
        redact("mailto:someone@example.com?subject=private"),
        "mailto:"
    );
    assert_eq!(redact("data:text/plain,secret"), "data:");
    assert_eq!(redact("not a url"), "invalid");
}

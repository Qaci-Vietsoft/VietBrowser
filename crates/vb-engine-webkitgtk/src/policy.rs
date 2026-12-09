//! Engine-independent mapping rules of the adapter (design D4 event mapping): URL decisions in
//! `decide-policy`, error and certificate classification, key mapping, download names.

use std::path::{Path, PathBuf};
use vb_engine::{CertErrorKind, Key, NavCause, NetError, Url};
use vb_security::url_policy::{BlockReason, Decision, Frame, Initiator, decide_url};

/// What the adapter does with a page-initiated navigation whose frame WebKitGTK does not tell
/// (`WebKitNavigationAction` has no main-frame accessor).
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum FrameAgnostic {
    /// Allowed in some frame: let it start; the frame-dependent decision is taken by the core
    /// once the frame is known (main-frame load start, or the subframe's response).
    Proceed,
    /// Another application's scheme: report it, load nothing.
    External(String),
    /// Blocked in every frame (internal and application schemes, `file:`, script URLs).
    Blocked(BlockReason),
}

/// The decision for a web-content navigation to `url` that holds in every frame.
pub fn frame_agnostic(url: &Url) -> FrameAgnostic {
    let top = decide_url(url, Initiator::WebContent, Frame::TopLevel);
    let sub = decide_url(url, Initiator::WebContent, Frame::Subframe);
    match (top, sub) {
        (Decision::Allow, _) | (_, Decision::Allow) => FrameAgnostic::Proceed,
        (Decision::External { scheme }, _) => FrameAgnostic::External(scheme),
        (Decision::Block(reason), _) => FrameAgnostic::Blocked(reason),
        // Internal pages are never reachable from content.
        (Decision::Internal(_), _) => FrameAgnostic::Blocked(BlockReason::InternalFromContent),
    }
}

/// WebKit's navigation types (`WebKitNavigationType`).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum NavType {
    /// A link was clicked.
    LinkClicked,
    /// A form was submitted.
    FormSubmitted,
    /// Session history.
    BackForward,
    /// Reload.
    Reload,
    /// A form was resubmitted.
    FormResubmitted,
    /// Anything else (script, meta refresh).
    Other,
}

/// The cause the core sees for a page-initiated navigation.
pub fn cause_of(nav_type: NavType) -> NavCause {
    match nav_type {
        NavType::LinkClicked => NavCause::Link,
        NavType::FormSubmitted | NavType::FormResubmitted => NavCause::Form,
        NavType::BackForward => NavCause::BackForward,
        NavType::Reload => NavCause::Reload,
        NavType::Other => NavCause::Script,
    }
}

/// How a failed load ends.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum LoadFailure {
    /// Stopped or replaced; not an error.
    Cancelled,
    /// A network failure.
    Failed(NetError),
}

/// Classifies a `load-failed` error by its GLib error domain and code.
pub fn load_failure(domain: &str, code: i32) -> LoadFailure {
    use LoadFailure::{Cancelled, Failed};
    match (domain, code) {
        // WebKitNetworkError (quark string "WebKitNetworkError"): CANCELLED.
        ("WebKitNetworkError" | "webkit-network-error-quark", 302) => Cancelled,
        // WebKitPolicyError: FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE (a cancelled response or a
        // download).
        ("WebKitPolicyError" | "webkit-policy-error-quark", 102) => Cancelled,
        ("g-resolver-error-quark", _) => Failed(NetError::NameNotResolved),
        // GIOErrorEnum.
        ("g-io-error-quark", 19) => Cancelled,
        ("g-io-error-quark", 28) => Failed(NetError::NameNotResolved),
        ("g-io-error-quark", 24) => Failed(NetError::TimedOut),
        ("g-io-error-quark", 39) => Failed(NetError::ConnectionRefused),
        ("g-io-error-quark", 37 | 38 | 44 | 45) => Failed(NetError::ConnectionFailed),
        ("g-tls-error-quark", _) => Failed(NetError::ConnectionFailed),
        _ => Failed(NetError::Other),
    }
}

/// `GTlsCertificateFlags` bits.
pub mod tls_flags {
    /// The signing certificate authority is not known.
    pub const UNKNOWN_CA: u32 = 1 << 0;
    /// The certificate does not match the expected identity.
    pub const BAD_IDENTITY: u32 = 1 << 1;
    /// The certificate's activation time is in the future.
    pub const NOT_ACTIVATED: u32 = 1 << 2;
    /// The certificate has expired.
    pub const EXPIRED: u32 = 1 << 3;
    /// The certificate has been revoked.
    pub const REVOKED: u32 = 1 << 4;
    /// The certificate's algorithm is insecure.
    pub const INSECURE: u32 = 1 << 5;
    /// Some other error.
    pub const GENERIC_ERROR: u32 = 1 << 6;
}

/// The certificate error the core sees for `GTlsCertificateFlags` bits: the first of revoked,
/// untrusted issuer, name mismatch, expired, not yet valid; anything else is invalid.
pub fn cert_error_kind(flags: u32) -> CertErrorKind {
    use tls_flags::*;
    if flags & REVOKED != 0 {
        CertErrorKind::Revoked
    } else if flags & UNKNOWN_CA != 0 {
        CertErrorKind::UntrustedIssuer
    } else if flags & BAD_IDENTITY != 0 {
        CertErrorKind::HostnameMismatch
    } else if flags & EXPIRED != 0 {
        CertErrorKind::Expired
    } else if flags & NOT_ACTIVATED != 0 {
        CertErrorKind::NotYetValid
    } else {
        CertErrorKind::Invalid
    }
}

/// A SHA-256 digest in hexadecimal as the core shows it: upper-case byte pairs joined by `:`.
pub fn format_fingerprint(hex: &str) -> String {
    let hex: Vec<char> = hex
        .chars()
        .filter(|c| c.is_ascii_hexdigit())
        .map(|c| c.to_ascii_uppercase())
        .collect();
    hex.chunks(2)
        .map(|p| p.iter().collect::<String>())
        .collect::<Vec<_>>()
        .join(":")
}

/// The origin of a URL as the core shows it (`null` when opaque or unparsable).
pub fn origin_of(uri: &str) -> String {
    Url::parse(uri)
        .map(|u| u.origin().ascii_serialization())
        .unwrap_or_else(|_| "null".into())
}

/// The host of a URL, lower case, without a trailing dot.
pub fn host_of(uri: &str) -> Option<String> {
    let u = Url::parse(uri).ok()?;
    Some(u.host_str()?.trim_end_matches('.').to_ascii_lowercase())
}

/// Whether `host` (or one of its parent domains) is among the HSTS cache entries `names`
/// (WebKit groups website data by registrable domain, so a match on a parent domain counts:
/// the conservative direction, which hides the interstitial's proceed option).
pub fn hsts_known(host: &str, names: &[String]) -> bool {
    let host = host.trim_end_matches('.').to_ascii_lowercase();
    names.iter().any(|n| {
        let n = n.trim_end_matches('.').to_ascii_lowercase();
        !n.is_empty() && (host == n || host.ends_with(&format!(".{n}")))
    })
}

/// GDK key values the shortcut table needs.
pub mod keyval {
    /// Tab.
    pub const TAB: u32 = 0xff09;
    /// Shift+Tab as some layouts report it.
    pub const ISO_LEFT_TAB: u32 = 0xfe20;
    /// Escape.
    pub const ESCAPE: u32 = 0xff1b;
    /// Left arrow.
    pub const LEFT: u32 = 0xff51;
    /// Right arrow.
    pub const RIGHT: u32 = 0xff53;
    /// Page Up.
    pub const PAGE_UP: u32 = 0xff55;
    /// Page Down.
    pub const PAGE_DOWN: u32 = 0xff56;
    /// F4.
    pub const F4: u32 = 0xffc1;
    /// F5.
    pub const F5: u32 = 0xffc2;
    /// F6.
    pub const F6: u32 = 0xffc3;
}

/// The key for a GDK key value (Latin letters and digits as characters).
pub fn key_of(keyval: u32) -> Key {
    match keyval {
        keyval::TAB | keyval::ISO_LEFT_TAB => Key::Tab,
        keyval::ESCAPE => Key::Escape,
        keyval::LEFT => Key::ArrowLeft,
        keyval::RIGHT => Key::ArrowRight,
        keyval::PAGE_UP => Key::PageUp,
        keyval::PAGE_DOWN => Key::PageDown,
        keyval::F4 => Key::F4,
        keyval::F5 => Key::F5,
        keyval::F6 => Key::F6,
        0x30..=0x39 | 0x41..=0x5a | 0x61..=0x7a => {
            Key::Char(char::from_u32(keyval).unwrap_or('\0'))
        }
        _ => Key::Other,
    }
}

/// The GDK key value for a key (the inverse of [`key_of`], used by tests to press keys).
pub fn keyval_of(key: Key) -> Option<u32> {
    Some(match key {
        Key::Char(c) if c.is_ascii_alphanumeric() => c as u32,
        Key::Char(_) | Key::Other => return None,
        Key::F4 => keyval::F4,
        Key::F5 => keyval::F5,
        Key::F6 => keyval::F6,
        Key::Tab => keyval::TAB,
        Key::PageUp => keyval::PAGE_UP,
        Key::PageDown => keyval::PAGE_DOWN,
        Key::ArrowLeft => keyval::LEFT,
        Key::ArrowRight => keyval::RIGHT,
        Key::Escape => keyval::ESCAPE,
    })
}

/// A file name for a download: the suggested name without path separators, control characters
/// or a leading dot.
pub fn safe_file_name(suggested: &str) -> String {
    let base = suggested.rsplit(['/', '\\']).next().unwrap_or("");
    let cleaned: String = base
        .chars()
        .map(|c| if c.is_control() { '_' } else { c })
        .collect();
    let cleaned = cleaned.trim().trim_start_matches('.').to_string();
    if cleaned.is_empty() {
        "download".into()
    } else {
        cleaned
    }
}

/// A path in `dir` for `name` that does not exist yet (`name (1).ext`, `name (2).ext`, ...).
pub fn unique_path(dir: &Path, name: &str) -> PathBuf {
    let first = dir.join(name);
    if !first.exists() {
        return first;
    }
    let (stem, ext) = match name.rfind('.') {
        Some(i) if i > 0 => (&name[..i], &name[i..]),
        _ => (name, ""),
    };
    (1..)
        .map(|n| dir.join(format!("{stem} ({n}){ext}")))
        .find(|p| !p.exists())
        .unwrap_or(first)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn url(s: &str) -> Url {
        Url::parse(s).unwrap()
    }

    #[test]
    fn frame_agnostic_decisions() {
        assert_eq!(
            frame_agnostic(&url("https://example.com/")),
            FrameAgnostic::Proceed
        );
        // Allowed in iframes: WebKit itself blocks top-level data: navigations, and the core
        // decides once the frame is known.
        assert_eq!(
            frame_agnostic(&url("data:text/html,x")),
            FrameAgnostic::Proceed
        );
        assert_eq!(
            frame_agnostic(&url("mailto:a@example.com")),
            FrameAgnostic::External("mailto".into())
        );
        for blocked in [
            "vietbrowser://settings/",
            "tauri://localhost/",
            "ipc://localhost/x",
            "asset://localhost/x",
            "file:///etc/passwd",
            "javascript:alert(1)",
        ] {
            assert!(
                matches!(frame_agnostic(&url(blocked)), FrameAgnostic::Blocked(_)),
                "{blocked}"
            );
        }
    }

    #[test]
    fn load_failures_map_to_net_errors() {
        assert_eq!(
            load_failure("WebKitNetworkError", 302),
            LoadFailure::Cancelled
        );
        assert_eq!(
            load_failure("WebKitPolicyError", 102),
            LoadFailure::Cancelled
        );
        assert_eq!(
            load_failure("g-resolver-error-quark", 0),
            LoadFailure::Failed(NetError::NameNotResolved)
        );
        assert_eq!(
            load_failure("g-io-error-quark", 39),
            LoadFailure::Failed(NetError::ConnectionRefused)
        );
        assert_eq!(
            load_failure("g-io-error-quark", 24),
            LoadFailure::Failed(NetError::TimedOut)
        );
        assert_eq!(
            load_failure("soup-session-error-quark", 2),
            LoadFailure::Failed(NetError::Other)
        );
    }

    #[test]
    fn certificate_flags_map_to_kinds() {
        use tls_flags::*;
        assert_eq!(cert_error_kind(UNKNOWN_CA), CertErrorKind::UntrustedIssuer);
        assert_eq!(
            cert_error_kind(UNKNOWN_CA | BAD_IDENTITY),
            CertErrorKind::UntrustedIssuer
        );
        assert_eq!(
            cert_error_kind(BAD_IDENTITY),
            CertErrorKind::HostnameMismatch
        );
        assert_eq!(cert_error_kind(EXPIRED), CertErrorKind::Expired);
        assert_eq!(cert_error_kind(NOT_ACTIVATED), CertErrorKind::NotYetValid);
        assert_eq!(cert_error_kind(REVOKED | EXPIRED), CertErrorKind::Revoked);
        assert_eq!(cert_error_kind(INSECURE), CertErrorKind::Invalid);
        assert_eq!(cert_error_kind(GENERIC_ERROR), CertErrorKind::Invalid);
    }

    #[test]
    fn fingerprints_are_upper_case_pairs() {
        let hex = "ab".repeat(32);
        let fp = format_fingerprint(&hex);
        assert_eq!(fp.len(), 95);
        assert!(fp.starts_with("AB:AB:") && fp.ends_with(":AB"));
    }

    #[test]
    fn origins_and_hosts() {
        assert_eq!(
            origin_of("https://a.example:8443/x?y"),
            "https://a.example:8443"
        );
        assert_eq!(origin_of("data:text/html,x"), "null");
        assert_eq!(origin_of("not a url"), "null");
        assert_eq!(
            host_of("https://A.Example./x").as_deref(),
            Some("a.example")
        );
        assert_eq!(host_of("about:blank"), None);
    }

    #[test]
    fn hsts_matches_host_or_parent_domain() {
        let names = vec!["example.com".to_string()];
        assert!(hsts_known("example.com", &names));
        assert!(hsts_known("www.example.com", &names));
        assert!(!hsts_known("badexample.com", &names));
        assert!(!hsts_known("example.org", &names));
        assert!(!hsts_known("example.com", &[]));
    }

    #[test]
    fn keys_round_trip() {
        for key in [
            Key::Char('t'),
            Key::Char('T'),
            Key::Char('5'),
            Key::F4,
            Key::F5,
            Key::F6,
            Key::Tab,
            Key::PageUp,
            Key::PageDown,
            Key::ArrowLeft,
            Key::ArrowRight,
            Key::Escape,
        ] {
            assert_eq!(key_of(keyval_of(key).unwrap()), key, "{key:?}");
        }
        assert_eq!(key_of(keyval::ISO_LEFT_TAB), Key::Tab);
        assert_eq!(key_of(0x01001ea1), Key::Other); // ạ
        assert_eq!(keyval_of(Key::Other), None);
    }

    #[test]
    fn download_names_are_sanitized_and_never_overwrite() {
        assert_eq!(safe_file_name("../../etc/passwd"), "passwd");
        assert_eq!(safe_file_name(".bashrc"), "bashrc");
        assert_eq!(safe_file_name(""), "download");
        assert_eq!(safe_file_name("a\nb.txt"), "a_b.txt");
        assert_eq!(safe_file_name("tài liệu.pdf"), "tài liệu.pdf");
        let tmp = tempfile::tempdir().unwrap();
        let first = unique_path(tmp.path(), "f.txt");
        assert_eq!(first, tmp.path().join("f.txt"));
        std::fs::write(&first, b"").unwrap();
        assert_eq!(
            unique_path(tmp.path(), "f.txt"),
            tmp.path().join("f (1).txt")
        );
        std::fs::write(tmp.path().join("f (1).txt"), b"").unwrap();
        assert_eq!(
            unique_path(tmp.path(), "f.txt"),
            tmp.path().join("f (2).txt")
        );
        std::fs::write(tmp.path().join("noext"), b"").unwrap();
        assert_eq!(
            unique_path(tmp.path(), "noext"),
            tmp.path().join("noext (1)")
        );
    }

    #[test]
    fn navigation_types_map_to_causes() {
        assert_eq!(cause_of(NavType::LinkClicked), NavCause::Link);
        assert_eq!(cause_of(NavType::FormResubmitted), NavCause::Form);
        assert_eq!(cause_of(NavType::Other), NavCause::Script);
    }
}

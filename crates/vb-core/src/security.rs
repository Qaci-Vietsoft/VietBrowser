//! Connection-security policy (connection-security spec): the security state of a committed
//! document, the HTTPS-first upgrade decision, and the mapping of engine failures to error pages.
//!
//! The certificate-error bypass itself is session state kept by the browser (a set of hosts in
//! memory, never persisted), so a restart shows the interstitial again.

use std::collections::HashSet;
use url::{Host, Url};
use vb_engine::{CertErrorKind, MixedContent, NetError, SecurityInfo};
use vb_protocol::{NavErrorClass, SecurityState};
use vb_security::url_policy::INTERNAL_SCHEME;

/// The state of a document just committed at `url`, before the engine reports details.
/// `bypassed` is whether the user proceeded through a certificate error for the URL's host.
pub fn committed_state(url: &Url, bypassed: bool) -> SecurityState {
    match url.scheme() {
        "https" if bypassed => SecurityState::BrokenHttps,
        "https" => SecurityState::Secure,
        "http" => SecurityState::NotSecure,
        "file" => SecurityState::LocalFile,
        s if s == INTERNAL_SCHEME => SecurityState::Internal,
        _ => SecurityState::Neutral,
    }
}

/// The state of the committed document at `url` given what the engine reports about it.
/// Valid HTTPS is secure only without certificate errors (bypassed or reported) and without mixed
/// content, passive or active.
pub fn engine_state(url: &Url, info: &SecurityInfo, bypassed: bool) -> SecurityState {
    if url.scheme() != "https" {
        return committed_state(url, bypassed);
    }
    if bypassed || info.certificate_errors || info.mixed_content != MixedContent::None {
        SecurityState::BrokenHttps
    } else {
        SecurityState::Secure
    }
}

/// The host as kept in the session's bypass and exemption sets.
pub fn host_key(url: &Url) -> Option<String> {
    url.host_str()
        .map(|h| h.trim_end_matches('.').to_ascii_lowercase())
}

/// The `https` URL to try first for a top-level navigation to `url`, or `None` when no upgrade is
/// attempted: not `http`, an explicit non-default port, an IP address (local networks included),
/// `localhost`, a single-label or non-public host (no registrable domain), or a host the user chose
/// to continue to over HTTP in this session (`exempt`).
pub fn https_upgrade(url: &Url, exempt: &HashSet<String>) -> Option<Url> {
    if url.scheme() != "http" || url.port().is_some() {
        return None;
    }
    let Some(Host::Domain(domain)) = url.host() else {
        return None;
    };
    let host = domain.trim_end_matches('.').to_ascii_lowercase();
    if host == "localhost" || host.ends_with(".localhost") || !host.contains('.') {
        return None;
    }
    vb_omnibox::registrable_domain(&host)?;
    if exempt.contains(&host) {
        return None;
    }
    let mut upgraded = url.clone();
    upgraded.set_scheme("https").ok()?;
    Some(upgraded)
}

/// Whether a failed HTTPS-first attempt shows the "continue over HTTP" warning: connection and
/// certificate failures do; a host that does not resolve, or being offline, shows the ordinary
/// error page (plain HTTP would fail the same way).
pub fn is_upgrade_failure(error: NetError) -> bool {
    matches!(
        error,
        NetError::ConnectionRefused
            | NetError::TimedOut
            | NetError::ConnectionFailed
            | NetError::Certificate
            | NetError::Other
    )
}

/// The error page class for a failed navigation.
pub fn error_class(error: NetError) -> NavErrorClass {
    match error {
        NetError::NameNotResolved => NavErrorClass::NameNotResolved,
        NetError::ConnectionRefused => NavErrorClass::ConnectionRefused,
        NetError::TimedOut => NavErrorClass::TimedOut,
        NetError::InternetDisconnected => NavErrorClass::Offline,
        NetError::ConnectionFailed => NavErrorClass::ConnectionFailed,
        NetError::Certificate | NetError::Other => NavErrorClass::Other,
    }
}

/// Fixed name of a certificate error for the security log.
pub fn cert_error_name(error: CertErrorKind) -> &'static str {
    match error {
        CertErrorKind::Expired => "expired",
        CertErrorKind::NotYetValid => "not_yet_valid",
        CertErrorKind::UntrustedIssuer => "untrusted_issuer",
        CertErrorKind::HostnameMismatch => "hostname_mismatch",
        CertErrorKind::Revoked => "revoked",
        CertErrorKind::Invalid => "invalid",
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn url(s: &str) -> Url {
        Url::parse(s).unwrap()
    }

    fn upgrade(s: &str) -> Option<String> {
        https_upgrade(&url(s), &HashSet::new()).map(|u| u.to_string())
    }

    #[test]
    fn public_http_hosts_are_upgraded() {
        assert_eq!(
            upgrade("http://example.com/").as_deref(),
            Some("https://example.com/")
        );
        assert_eq!(
            upgrade("http://www.vnexpress.net/a?b=1#c").as_deref(),
            Some("https://www.vnexpress.net/a?b=1#c")
        );
        assert_eq!(
            upgrade("http://example.com:80/").as_deref(),
            Some("https://example.com/")
        );
    }

    #[test]
    fn local_private_and_non_public_hosts_are_not_upgraded() {
        for s in [
            "http://192.168.1.1/",
            "http://10.0.0.8/",
            "http://8.8.8.8/",
            "http://[::1]/",
            "http://localhost/",
            "http://app.localhost/",
            "http://router/",
            "http://example.notarealtld/",
            "http://example.com:8080/",
            "https://example.com/",
            "ftp://example.com/",
        ] {
            assert_eq!(upgrade(s), None, "{s}");
        }
    }

    #[test]
    fn exempt_hosts_are_not_upgraded() {
        let exempt: HashSet<String> = ["example.com".to_owned()].into();
        assert_eq!(https_upgrade(&url("http://Example.com/"), &exempt), None);
        assert!(https_upgrade(&url("http://www.example.com/"), &exempt).is_some());
    }

    #[test]
    fn security_state_follows_the_committed_document() {
        let clean = SecurityInfo {
            certificate: None,
            certificate_errors: false,
            mixed_content: MixedContent::None,
        };
        let https = url("https://example.com/");
        assert_eq!(engine_state(&https, &clean, false), SecurityState::Secure);
        assert_eq!(
            engine_state(&https, &clean, true),
            SecurityState::BrokenHttps
        );
        for mixed in [MixedContent::Displayed, MixedContent::Ran] {
            let info = SecurityInfo {
                mixed_content: mixed,
                ..clean.clone()
            };
            assert_eq!(
                engine_state(&https, &info, false),
                SecurityState::BrokenHttps
            );
        }
        assert_eq!(
            committed_state(&url("http://example.com/"), false),
            SecurityState::NotSecure
        );
        assert_eq!(
            committed_state(&url("vietbrowser://settings/"), false),
            SecurityState::Internal
        );
        assert_eq!(
            committed_state(&url("file:///tmp/a.html"), false),
            SecurityState::LocalFile
        );
        assert_eq!(
            committed_state(&url("about:blank"), false),
            SecurityState::Neutral
        );
    }

    #[test]
    fn only_connection_and_certificate_failures_offer_http() {
        assert!(is_upgrade_failure(NetError::ConnectionRefused));
        assert!(is_upgrade_failure(NetError::Certificate));
        assert!(!is_upgrade_failure(NetError::NameNotResolved));
        assert!(!is_upgrade_failure(NetError::InternetDisconnected));
        assert_eq!(
            error_class(NetError::InternetDisconnected),
            NavErrorClass::Offline
        );
    }
}

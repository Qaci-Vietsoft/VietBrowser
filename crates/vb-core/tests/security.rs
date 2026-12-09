//! L2 connection security on the simulated engine (task 3.11): security state from committed
//! documents, certificate-error interstitials and their bypass policy, and HTTPS-first upgrades.
//! Simulated evidence only.

mod common;

use common::Fx;
use serde_json::json;
use vb_engine::{MixedContent, NetError};
use vb_engine_sim::{Call, SimPage, Stall};
use vb_protocol::{
    CertErrorKind, CertificateInfo, Event, InterstitialKind, InterstitialShow, LoadState,
    SecurityState,
};
use vb_security::events::SecurityEvent;

fn interstitials(events: &[Event]) -> Vec<InterstitialShow> {
    events
        .iter()
        .filter_map(|e| match e {
            Event::InterstitialShow(s) => Some(s.clone()),
            _ => None,
        })
        .collect()
}

fn respond(fx: &mut Fx, show: &InterstitialShow, action: &str) -> vb_protocol::Response {
    fx.cmd(
        "interstitial.respond",
        json!({ "interstitialId": show.interstitial_id.0, "action": action }),
    )
}

fn navigated(fx: &mut Fx) -> Vec<String> {
    fx.sim()
        .take_calls()
        .into_iter()
        .filter_map(|c| match c {
            Call::Navigate(_, u) => Some(u.to_string()),
            _ => None,
        })
        .collect()
}

fn certificate() -> CertificateInfo {
    CertificateInfo {
        subject: "example.com".into(),
        issuer: "Example CA".into(),
        valid_from_ms: 1_700_000_000_000,
        valid_to_ms: 1_900_000_000_000,
        sha256_fingerprint: "AB:CD".into(),
    }
}

// -------------------------------------------------------------------------------------------------
// Security state indicator

// covers: connection-security/security-state-indicator#valid-https
#[test]
fn valid_https_page_is_secure_with_its_certificate() {
    let mut fx = Fx::new();
    fx.serve(
        "https://example.com/",
        SimPage::titled("Example").with_certificate(certificate()),
    );
    let tab = fx.go("https://example.com/");
    assert_eq!(fx.tab(tab).security, SecurityState::Secure);
    let states: Vec<_> = fx
        .payloads()
        .into_iter()
        .filter_map(|e| match e {
            Event::SecurityStateChanged(s) => Some(s),
            _ => None,
        })
        .collect();
    let last = states.last().unwrap();
    assert_eq!(last.state, SecurityState::Secure);
    assert_eq!(last.certificate, Some(certificate()));
}

#[test]
fn snapshot_restores_the_certificate_details_of_the_committed_page() {
    let mut fx = Fx::new();
    fx.serve(
        "https://example.com/",
        SimPage::titled("Example").with_certificate(certificate()),
    );
    fx.serve("https://no-details.example/", SimPage::titled("No details"));
    let tab = fx.go("https://example.com/");
    // A chrome that missed `security.state` (restart, sequence gap) gets them from the snapshot.
    let snap = fx.cmd("window.snapshot", json!({ "windowId": fx.w.0 }));
    assert_eq!(
        snap.result.unwrap()["tabs"][0]["certificate"],
        json!({ "subject": "example.com", "issuer": "Example CA", "validFromMs": 1_700_000_000_000i64, "validToMs": 1_900_000_000_000i64, "sha256Fingerprint": "AB:CD" })
    );
    // `tab.updated` never carries them; only `security.state` does.
    for e in fx.payloads() {
        if let Event::TabUpdated(u) = e {
            assert!(
                serde_json::to_value(&u)
                    .unwrap()
                    .get("certificate")
                    .is_none(),
                "{u:?}"
            );
        }
    }
    // The engine provides no details: none in the snapshot, never placeholder data.
    fx.go("https://no-details.example/");
    assert_eq!(fx.tab(tab).security, SecurityState::Secure);
    assert_eq!(fx.tab(tab).certificate, None);
    // An error page shows no details of the previous page.
    fx.go("https://example.com/");
    assert_eq!(fx.tab(tab).certificate, Some(certificate()));
    fx.serve(
        "https://down.example/",
        SimPage::failing(NetError::TimedOut),
    );
    fx.go("https://down.example/");
    assert_eq!(fx.tab(tab).load, LoadState::Failed);
    assert_eq!(fx.tab(tab).certificate, None);
}

// covers: connection-security/security-state-indicator#plain-http
#[test]
fn plain_http_page_is_not_secure() {
    let mut fx = Fx::new();
    fx.serve("http://192.168.1.1/", SimPage::titled("Router"));
    let tab = fx.go("http://192.168.1.1/");
    assert_eq!(fx.tab(tab).url, "http://192.168.1.1/");
    assert_eq!(fx.tab(tab).security, SecurityState::NotSecure);
}

#[test]
fn internal_pages_and_local_files_have_their_own_states() {
    let mut fx = Fx::new();
    let settings = fx.new_tab(Some("vietbrowser://settings/"));
    assert_eq!(fx.tab(settings).security, SecurityState::Internal);
    let tab = fx.new_tab(None);
    fx.submit(tab, "file:///home/user/trang.html");
    assert_eq!(fx.tab(tab).security, SecurityState::LocalFile);
}

// covers: connection-security/security-state-indicator#mixed-content-downgrade
#[test]
fn passive_mixed_content_removes_the_secure_state() {
    let mut fx = Fx::new();
    fx.serve(
        "https://example.com/",
        SimPage::titled("Example").with_mixed_content(MixedContent::Displayed),
    );
    let tab = fx.go("https://example.com/");
    assert_eq!(fx.tab(tab).load, LoadState::Idle);
    assert_ne!(fx.tab(tab).security, SecurityState::Secure);

    // Mixed content loaded after the page finished downgrades it too.
    fx.serve("https://example.com/sach", SimPage::titled("Sach"));
    fx.go("https://example.com/sach");
    assert_eq!(fx.tab(tab).security, SecurityState::Secure);
    let view = fx.view(tab);
    fx.engine_do(|e| e.load_mixed_content(view, MixedContent::Displayed));
    assert_ne!(fx.tab(tab).security, SecurityState::Secure);
}

// covers: connection-security/security-state-indicator#pending-navigation
// covers: omnibox/omnibox-display#pending-navigation-does-not-spoof
#[test]
fn pending_navigation_keeps_the_committed_url_and_state_until_commit() {
    let mut fx = Fx::new();
    fx.serve("https://example.com/", SimPage::titled("Example"));
    fx.serve(
        "http://192.168.1.1/",
        SimPage::titled("Router").stalled(Stall::BeforeCommit),
    );
    let tab = fx.go("https://example.com/");
    let view = fx.view(tab);
    fx.engine_do(|e| e.click_link(view, "http://192.168.1.1/", false));
    let info = fx.tab(tab);
    assert_eq!(info.load, LoadState::Loading);
    assert_eq!(info.url, "https://example.com/");
    assert_eq!(info.security, SecurityState::Secure);
    fx.engine_do(|e| e.resume(view));
    let info = fx.tab(tab);
    assert_eq!(info.url, "http://192.168.1.1/");
    assert_eq!(info.security, SecurityState::NotSecure);
}

// -------------------------------------------------------------------------------------------------
// Certificate errors

// covers: connection-security/certificate-error-interstitial#expired-certificate
#[test]
fn expired_certificate_shows_an_interstitial_and_no_page_content() {
    let mut fx = Fx::new();
    fx.serve(
        "https://expired.example.com/",
        SimPage::certificate_error(CertErrorKind::Expired, Some(false)),
    );
    let tab = fx.go("https://expired.example.com/");
    let shown = interstitials(&fx.payloads());
    assert_eq!(shown.len(), 1);
    let s = &shown[0];
    assert_eq!(s.kind, InterstitialKind::CertificateError);
    assert_eq!(s.host, "expired.example.com");
    assert_eq!(s.error, Some(CertErrorKind::Expired));
    assert!(s.can_proceed);
    // Nothing from the site was committed or rendered.
    let view = fx.view(tab);
    assert_eq!(fx.sim().view(view).unwrap().url(), None);
    let info = fx.tab(tab);
    assert_eq!(info.security, SecurityState::BrokenHttps);
    assert_eq!(info.url, "https://expired.example.com/");
    assert_eq!(fx.snapshot().interstitials, vec![s.clone()]);
    assert!(fx.sink.events().iter().any(|e| matches!(e,
        SecurityEvent::CertificateError { host, .. } if host == "expired.example.com")));
}

// covers: connection-security/certificate-error-interstitial#proceed-anyway
#[test]
fn proceeding_loads_the_host_as_not_secure_for_this_session_only() {
    let mut fx = Fx::new();
    let site = "https://self-signed.example.com/";
    fx.serve(
        site,
        SimPage::certificate_error(CertErrorKind::UntrustedIssuer, Some(false)),
    );
    let tab = fx.go(site);
    let s = interstitials(&fx.payloads()).remove(0);
    let r = respond(&mut fx, &s, "proceed");
    assert!(r.ok, "{r:?}");
    assert!(fx.payloads().iter().any(
        |e| matches!(e, Event::InterstitialDismissed(d) if d.interstitial_id == s.interstitial_id)
    ));
    let view = fx.view(tab);
    assert_eq!(
        fx.sim().view(view).unwrap().url().map(|u| u.as_str()),
        Some(site)
    );
    let info = fx.tab(tab);
    assert_eq!(info.url, site);
    assert_eq!(info.security, SecurityState::BrokenHttps);
    assert!(fx.snapshot().interstitials.is_empty());
    // The bypass is for that host only.
    fx.serve(
        "https://other.example.com/",
        SimPage::certificate_error(CertErrorKind::UntrustedIssuer, Some(false)),
    );
    fx.go("https://other.example.com/");
    assert_eq!(interstitials(&fx.payloads()).len(), 1);
    // Later visits in the session load without asking again.
    fx.go(site);
    assert!(interstitials(&fx.payloads()).is_empty());
    assert_eq!(fx.tab(tab).security, SecurityState::BrokenHttps);

    // After a restart the interstitial is shown again.
    let mut fx = fx.restart();
    fx.serve(
        site,
        SimPage::certificate_error(CertErrorKind::UntrustedIssuer, Some(false)),
    );
    let tab = fx.go(site);
    let shown = interstitials(&fx.payloads());
    assert_eq!(shown.len(), 1);
    assert_eq!(shown[0].host, "self-signed.example.com");
    let view = fx.view(tab);
    assert_eq!(fx.sim().view(view).unwrap().url(), None);
}

#[test]
fn going_back_from_an_interstitial_returns_to_the_previous_page() {
    let mut fx = Fx::new();
    fx.serve("https://example.com/", SimPage::titled("Example"));
    fx.serve(
        "https://bad.example.com/",
        SimPage::certificate_error(CertErrorKind::HostnameMismatch, None),
    );
    let tab = fx.go("https://example.com/");
    fx.go("https://bad.example.com/");
    let s = interstitials(&fx.payloads()).remove(0);
    assert!(fx.tab(tab).can_back);
    assert!(respond(&mut fx, &s, "goBack").ok);
    let info = fx.tab(tab);
    assert_eq!(info.url, "https://example.com/");
    assert_eq!(info.security, SecurityState::Secure);
    // Answered once only.
    assert!(!respond(&mut fx, &s, "proceed").ok);
}

// covers: connection-security/certificate-error-interstitial#subresource-certificate-error
#[test]
fn subresource_certificate_error_shows_no_interstitial() {
    let mut fx = Fx::new();
    fx.serve("https://example.com/", SimPage::titled("Example"));
    let tab = fx.go("https://example.com/");
    fx.events();
    let view = fx.view(tab);
    fx.engine_do(|e| {
        e.subresource_certificate_error(
            view,
            "https://cdn.example.net/a.js",
            CertErrorKind::Expired,
        )
    });
    assert!(interstitials(&fx.payloads()).is_empty());
    let info = fx.tab(tab);
    assert_eq!(info.url, "https://example.com/");
    assert_eq!(info.load, LoadState::Idle);
    assert!(fx.snapshot().interstitials.is_empty());
}

// covers: connection-security/certificate-error-interstitial#hsts-host
#[test]
fn hsts_host_interstitial_offers_no_proceed() {
    let mut fx = Fx::new();
    fx.serve(
        "https://hsts.example.com/",
        SimPage::certificate_error(CertErrorKind::Expired, Some(true)),
    );
    let tab = fx.go("https://hsts.example.com/");
    let s = interstitials(&fx.payloads()).remove(0);
    assert!(!s.can_proceed);
    let r = respond(&mut fx, &s, "proceed");
    assert_eq!(r.error.unwrap().code, vb_protocol::ErrorCode::Conflict);
    assert!(fx.sim().allowed_certificate_hosts().is_empty());
    let view = fx.view(tab);
    assert_eq!(fx.sim().view(view).unwrap().url(), None);
}

// -------------------------------------------------------------------------------------------------
// HTTPS-first

// covers: connection-security/https-first-upgrade#upgrade-succeeds
#[test]
fn http_url_of_a_public_host_loads_over_https() {
    let mut fx = Fx::new();
    fx.serve("https://example.com/", SimPage::titled("Example"));
    fx.sim().take_calls();
    let tab = fx.go("http://example.com/");
    assert_eq!(navigated(&mut fx), vec!["https://example.com/"]);
    let info = fx.tab(tab);
    assert_eq!(info.url, "https://example.com/");
    assert_eq!(info.security, SecurityState::Secure);
}

// covers: connection-security/https-first-upgrade#upgrade-fails
#[test]
fn failed_upgrade_warns_and_continuing_exempts_the_host_for_the_session() {
    let mut fx = Fx::new();
    fx.serve(
        "https://chi-http.com.vn/",
        SimPage::failing(NetError::ConnectionRefused),
    );
    fx.serve("http://chi-http.com.vn/", SimPage::titled("Chỉ HTTP"));
    fx.sim().take_calls();
    let tab = fx.go("http://chi-http.com.vn/");
    assert_eq!(navigated(&mut fx), vec!["https://chi-http.com.vn/"]);
    let s = interstitials(&fx.payloads()).remove(0);
    assert_eq!(s.kind, InterstitialKind::HttpsFirst);
    assert_eq!(s.host, "chi-http.com.vn");
    assert!(s.can_proceed);
    assert_eq!(fx.tab(tab).url, "http://chi-http.com.vn/");
    assert_eq!(fx.tab(tab).security, SecurityState::NotSecure);

    assert!(respond(&mut fx, &s, "proceed").ok);
    assert_eq!(navigated(&mut fx), vec!["http://chi-http.com.vn/"]);
    let info = fx.tab(tab);
    assert_eq!(info.url, "http://chi-http.com.vn/");
    assert_eq!(info.title, "Chỉ HTTP");
    assert_eq!(info.security, SecurityState::NotSecure);

    // Not upgraded again in this session, from the omnibox or from a link.
    fx.serve("http://chi-http.com.vn/tin", SimPage::titled("Tin"));
    fx.go("http://chi-http.com.vn/tin");
    assert_eq!(navigated(&mut fx), vec!["http://chi-http.com.vn/tin"]);
    let view = fx.view(tab);
    fx.engine_do(|e| e.click_link(view, "http://chi-http.com.vn/", false));
    assert_eq!(fx.tab(tab).url, "http://chi-http.com.vn/");
    assert!(interstitials(&fx.payloads()).is_empty());
}

#[test]
fn upgrade_failing_on_its_certificate_offers_plain_http() {
    let mut fx = Fx::new();
    fx.serve(
        "https://cu.com.vn/",
        SimPage::certificate_error(CertErrorKind::HostnameMismatch, Some(false)),
    );
    fx.go("http://cu.com.vn/");
    let shown = interstitials(&fx.payloads());
    assert_eq!(shown.len(), 1);
    assert_eq!(shown[0].kind, InterstitialKind::HttpsFirst);
}

#[test]
fn page_links_to_http_are_upgraded_too() {
    let mut fx = Fx::new();
    fx.serve("https://example.com/", SimPage::titled("Example"));
    fx.serve("https://example.org/", SimPage::titled("Org"));
    let tab = fx.go("https://example.com/");
    let view = fx.view(tab);
    fx.engine_do(|e| e.click_link(view, "http://example.org/", false));
    assert_eq!(fx.tab(tab).url, "https://example.org/");
}

// covers: connection-security/https-first-upgrade#local-network-exempt
#[test]
fn local_network_and_single_label_hosts_are_not_upgraded() {
    let mut fx = Fx::new();
    for u in [
        "http://192.168.1.1/",
        "http://localhost/",
        "http://router/",
        "http://example.com:8080/",
    ] {
        fx.serve(u, SimPage::titled("Local"));
        fx.sim().take_calls();
        let tab = fx.go(u);
        assert_eq!(navigated(&mut fx), vec![u.to_owned()], "{u}");
        assert_eq!(fx.tab(tab).url, u);
    }
}

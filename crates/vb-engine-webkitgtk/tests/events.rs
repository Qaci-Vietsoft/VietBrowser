//! Engine events of the WebKitGTK adapter that the conformance suite does not exercise (task
//! 5.3, L3-linux): load progress, favicons, redirects, navigation causes, iframes, downloads,
//! mixed content kinds, HSTS on certificate errors, data clearing, and the fullscreen
//! investigation (finding A1).

#![cfg(feature = "real-engine")]

mod support;

use gtk::prelude::*;
use std::time::{Duration, Instant};
use support::child::{self, ChildOpts};
use support::harness::{GtkHarness, outcome, spin};
use vb_engine::{
    CertErrorKind, DataKinds, EngineEvent, EngineHost, Frame, MixedContent, NavCause, NavDecision,
    NavOutcome, Url, ViewId,
};

/// Navigates `view` to `url` and pumps until its main-frame navigation completes, answering each
/// navigation start with `decide` (`None` allows).
fn drive(
    h: &mut GtkHarness,
    view: ViewId,
    url: Option<&str>,
    mut decide: impl FnMut(&EngineEvent) -> Option<NavDecision>,
) -> Vec<EngineEvent> {
    if let Some(url) = url {
        h.engine.navigate(view, &Url::parse(url).unwrap()).unwrap();
    }
    let deadline = Instant::now() + Duration::from_secs(15);
    let mut all = Vec::new();
    while Instant::now() < deadline {
        let (events, _) = h.wait_for(Duration::from_millis(200), |_| false);
        let mut done = false;
        for e in events {
            if let EngineEvent::NavigationStarting { view: v, nav, .. } = &e {
                let d = decide(&e).unwrap_or(NavDecision::Allow);
                h.engine.decide_navigation(*v, *nav, d);
            }
            done |= matches!(&e, EngineEvent::NavigationCompleted { view: v, .. } if *v == view);
            all.push(e);
        }
        if done {
            return all;
        }
    }
    all
}

fn starts(events: &[EngineEvent]) -> Vec<(Url, Frame, NavCause, bool, bool)> {
    events
        .iter()
        .filter_map(|e| match e {
            EngineEvent::NavigationStarting {
                url,
                frame,
                cause,
                user_gesture,
                is_redirect,
                ..
            } => Some((url.clone(), *frame, *cause, *user_gesture, *is_redirect)),
            _ => None,
        })
        .collect()
}

#[test]
fn load_progress_is_reported_between_zero_and_one() {
    child::run(
        "load_progress_is_reported_between_zero_and_one",
        ChildOpts::default(),
        || {
            let mut h = GtkHarness::new();
            let view = h.content_view();
            let url = h.servers.https_url("vb-a.test", "/titled/Tien-do");
            let events = h.load_ok(view, &url);
            let progress: Vec<f64> = events
                .iter()
                .filter_map(|e| match e {
                    EngineEvent::LoadProgress { view: v, progress } if *v == view => {
                        Some(*progress)
                    }
                    _ => None,
                })
                .collect();
            assert!(!progress.is_empty(), "no progress: {events:?}");
            assert!(progress.iter().all(|p| (0.0..=1.0).contains(p)));
            assert!(progress.windows(2).all(|w| w[0] <= w[1]), "{progress:?}");
            assert_eq!(*progress.last().unwrap(), 1.0);
            child::report(format!("load progress {progress:?}"));
        },
    );
}

/// The core starts every committed document without a title, so a document with the same title
/// as the last one still reports it, after its commit.
#[test]
fn each_document_reports_its_title() {
    child::run(
        "each_document_reports_its_title",
        ChildOpts::default(),
        || {
            let mut h = GtkHarness::new();
            let view = h.content_view();
            for url in [
                h.servers.https_url("vb-a.test", "/titled/Giong-nhau"),
                h.servers.https_url("vb-a.test", "/titled/Giong-nhau?lan=2"),
            ] {
                let mut events = h.load_ok(view, &url);
                events.extend(h.pump_for(Duration::from_millis(500)));
                let commit = events
                    .iter()
                    .position(|e| matches!(e, EngineEvent::NavigationCommitted { .. }))
                    .expect("a commit");
                let titles: Vec<&str> = events[commit..]
                    .iter()
                    .filter_map(|e| match e {
                        EngineEvent::TitleChanged { title, .. } => Some(title.as_str()),
                        _ => None,
                    })
                    .collect();
                assert_eq!(titles.last(), Some(&"Giong-nhau"), "{url}: {events:?}");
            }
        },
    );
}

#[test]
fn favicon_is_reported() {
    child::run("favicon_is_reported", ChildOpts::default(), || {
        let mut h = GtkHarness::new();
        let view = h.content_view();
        let url = h.servers.https_url("vb-a.test", "/favicon");
        h.load_ok(view, &url);
        let icon = Url::parse(&h.servers.https_url("vb-a.test", "/icon.png")).unwrap();
        let (events, found) = h.wait_for(
            Duration::from_secs(10),
            |e| matches!(e, EngineEvent::FaviconChanged { view: v, url: Some(_) } if *v == view),
        );
        assert!(found, "no favicon: {events:?}");
        let got = events.iter().find_map(|e| match e {
            EngineEvent::FaviconChanged { url: Some(u), .. } => Some(u.clone()),
            _ => None,
        });
        assert_eq!(got, Some(icon));
    });
}

#[test]
fn server_redirect_asks_for_a_decision_again() {
    child::run(
        "server_redirect_asks_for_a_decision_again",
        ChildOpts::default(),
        || {
            let mut h = GtkHarness::new();
            let view = h.content_view();
            let target = h.servers.https_url("vb-a.test", "/titled/Dich");
            let start = h.servers.https_url(
                "vb-a.test",
                &format!("/redirect?to={}", support::server::percent_encode(&target)),
            );
            // Allowed: two decisions for one navigation, then the target commits.
            let events = drive(&mut h, view, Some(&start), |_| None);
            let s = starts(&events);
            assert_eq!(s.len(), 2, "{events:?}");
            assert_eq!(s[0].0.as_str(), start);
            assert!(!s[0].4);
            assert_eq!(s[1].0.as_str(), target);
            assert!(s[1].4, "the second start is a redirect");
            let navs: Vec<_> = events
                .iter()
                .filter_map(|e| match e {
                    EngineEvent::NavigationStarting { nav, .. } => Some(*nav),
                    _ => None,
                })
                .collect();
            assert_eq!(navs[0], navs[1], "one navigation");
            assert!(events.iter().any(|e| matches!(e,
                EngineEvent::NavigationCommitted { url, frame: Frame::Main, .. } if url.as_str() == target)));
            assert_eq!(outcome(&events, view), Some(NavOutcome::Succeeded));
            // Refused at the redirect: nothing commits.
            let other = h.servers.https_url("vb-b.test", "/titled/Khac");
            let start2 = h.servers.https_url(
                "vb-a.test",
                &format!("/redirect?to={}", support::server::percent_encode(&other)),
            );
            let events = drive(&mut h, view, Some(&start2), |e| match e {
                EngineEvent::NavigationStarting {
                    is_redirect: true, ..
                } => Some(NavDecision::Cancel),
                _ => None,
            });
            assert_eq!(outcome(&events, view), Some(NavOutcome::Cancelled));
            assert!(
                !events
                    .iter()
                    .any(|e| matches!(e, EngineEvent::NavigationCommitted { .. })),
                "{events:?}"
            );
            assert!(h.servers.requests_to("/titled/Khac").is_empty());
            assert_eq!(
                h.committed_url(view).map(|u| u.as_str()),
                Some(target.as_str())
            );
        },
    );
}

#[test]
fn navigation_causes_and_gestures_are_reported() {
    child::run(
        "navigation_causes_and_gestures_are_reported",
        ChildOpts::default(),
        || {
            let mut h = GtkHarness::new();
            let view = h.content_view();
            h.load_ok(view, &h.servers.https_url("vb-a.test", "/titled/Bat-dau"));
            // A link the user clicks: a real click on a full-viewport link.
            let link = h.servers.https_url("vb-a.test", "/titled/Lien-ket");
            h.eval(
                view,
                &format!(
                    "var a = document.createElement('a'); a.href = '{link}'; a.textContent = 'x';\
                     a.style.cssText = 'position:fixed;left:0;top:0;width:100vw;height:100vh;display:block;z-index:9';\
                     document.body.appendChild(a); 'ok'"
                ),
            )
            .unwrap();
            spin(Duration::from_millis(50));
            h.native_click(view).unwrap();
            let events = drive(&mut h, view, None, |_| None);
            let s = starts(&events);
            assert_eq!(
                s.first().map(|x| (x.0.as_str(), x.2, x.3)),
                Some((link.as_str(), NavCause::Link, true)),
                "{events:?}"
            );
            // A form the user submits.
            let form = h.servers.https_url("vb-a.test", "/titled/Bieu-mau");
            h.gesture(
                view,
                &format!(
                    "var f = document.createElement('form'); f.method = 'get'; f.action = '{form}';\
                     document.body.appendChild(f); f.submit();"
                ),
            )
            .unwrap();
            let events = drive(&mut h, view, None, |_| None);
            let s = starts(&events);
            assert_eq!(
                s.first().map(|x| (x.2, x.3)),
                Some((NavCause::Form, true)),
                "{events:?}"
            );
            // Script without a gesture.
            let script = h.servers.https_url("vb-a.test", "/titled/Kich-ban");
            h.without_gesture(view, &format!("location.href = '{script}';"))
                .unwrap();
            let events = drive(&mut h, view, None, |_| None);
            let s = starts(&events);
            assert_eq!(
                s.first().map(|x| (x.0.as_str(), x.2, x.3)),
                Some((script.as_str(), NavCause::Script, false)),
                "{events:?}"
            );
            // The page reloads itself.
            h.without_gesture(view, "location.reload();").unwrap();
            let events = drive(&mut h, view, None, |_| None);
            let s = starts(&events);
            assert_eq!(s.first().map(|x| x.2), Some(NavCause::Reload), "{events:?}");
            // The page goes back in its history.
            h.without_gesture(view, "history.back();").unwrap();
            let events = drive(&mut h, view, None, |_| None);
            let s = starts(&events);
            assert_eq!(
                s.first().map(|x| x.2),
                Some(NavCause::BackForward),
                "{events:?}"
            );
            // The browser navigates (the user asked for it: a gesture, as the simulated engine
            // reports it), and nothing is committed before the decision.
            let typed = h.servers.https_url("vb-a.test", "/titled/Go-vao");
            let events = drive(&mut h, view, Some(&typed), |_| None);
            let s = starts(&events);
            assert_eq!(
                s.first().map(|x| (x.0.as_str(), x.2, x.3)),
                Some((typed.as_str(), NavCause::Browser, true)),
                "{events:?}"
            );
            assert!(
                matches!(events.first(), Some(EngineEvent::NavigationStarting { .. })),
                "{events:?}"
            );
            assert_eq!(s.len(), 1, "{events:?}");
            // The browser goes to a fragment of the page: a same-document commit, no start.
            let fragment = format!("{typed}#phan-2");
            h.engine
                .navigate(view, &Url::parse(&fragment).unwrap())
                .unwrap();
            let events = h.pump_for(Duration::from_millis(1000));
            let commits: Vec<_> = events
                .iter()
                .filter_map(|e| match e {
                    EngineEvent::NavigationCommitted {
                        url,
                        is_same_document,
                        ..
                    } => Some((url.as_str().to_string(), *is_same_document)),
                    _ => None,
                })
                .collect();
            assert_eq!(commits, vec![(fragment.clone(), true)], "{events:?}");
            assert!(starts(&events).is_empty(), "{events:?}");
            // The browser goes back within the document, then to the previous document.
            h.engine.go_back(view);
            let events = h.pump_for(Duration::from_millis(1000));
            let commits: Vec<_> = events
                .iter()
                .filter_map(|e| match e {
                    EngineEvent::NavigationCommitted {
                        url,
                        is_same_document,
                        ..
                    } => Some((url.as_str().to_string(), *is_same_document)),
                    _ => None,
                })
                .collect();
            assert_eq!(commits, vec![(typed.clone(), true)], "{events:?}");
            assert!(starts(&events).is_empty(), "{events:?}");
            h.engine.go_back(view);
            let events = drive(&mut h, view, None, |_| None);
            let s = starts(&events);
            assert_eq!(
                s.first().map(|x| (x.2, x.3)),
                Some((NavCause::Browser, true)),
                "{events:?}"
            );
            assert_eq!(outcome(&events, view), Some(NavOutcome::Succeeded));
        },
    );
}

#[test]
fn iframe_navigations_are_reported_as_subframes() {
    child::run(
        "iframe_navigations_are_reported_as_subframes",
        ChildOpts::default(),
        || {
            let mut h = GtkHarness::new();
            let view = h.content_view();
            let sub = h.servers.https_url("vb-b.test", "/titled/Khung");
            let host = h.servers.https_url(
                "vb-a.test",
                &format!("/iframe?src={}", support::server::percent_encode(&sub)),
            );
            let events = drive(&mut h, view, Some(&host), |_| None);
            assert_eq!(outcome(&events, view), Some(NavOutcome::Succeeded));
            let mut events = events;
            events.extend(h.pump_for(Duration::from_millis(500)));
            let s = starts(&events);
            assert!(
                s.iter().any(|x| x.0.as_str() == sub && x.1 == Frame::Sub),
                "no subframe start: {s:?}"
            );
            assert!(
                s.iter().all(|x| x.0.as_str() != sub || x.1 == Frame::Sub),
                "the frame reported as main: {s:?}"
            );
            assert_eq!(
                h.committed_url(view).map(|u| u.as_str()),
                Some(host.as_str())
            );
            let frame = h
                .eval(
                    view,
                    "document.getElementById('f').contentWindow.length >= 0 ? 'there' : ''",
                )
                .unwrap();
            assert_eq!(frame.as_deref(), Some("there"));
            // A refused frame shows nothing; the page is unaffected.
            let blocked = h.servers.https_url("vb-b.test", "/titled/Bi-chan");
            let host2 = h.servers.https_url(
                "vb-a.test",
                &format!("/iframe?src={}", support::server::percent_encode(&blocked)),
            );
            let mut events = drive(&mut h, view, Some(&host2), |e| match e {
                EngineEvent::NavigationStarting {
                    frame: Frame::Sub, ..
                } => Some(NavDecision::Cancel),
                _ => None,
            });
            events.extend(h.pump_for(Duration::from_millis(800)));
            assert_eq!(outcome(&events, view), Some(NavOutcome::Succeeded));
            let title = h
                .eval(
                    view,
                    "(function () { try { return document.getElementById('f').contentDocument ? 'readable' : 'opaque'; } catch (e) { return 'opaque'; } })()",
                )
                .unwrap();
            let served = h.servers.requests_to("/titled/Bi-chan").len();
            child::report(format!(
                "subframe: reported as Sub at the response stage; refused frame: {title:?}, \
                 requests that reached the server: {served} (the request is sent before the \
                 decision for page-initiated loads)"
            ));
        },
    );
}

#[test]
fn download_is_reported_and_saved_not_opened() {
    child::run(
        "download_is_reported_and_saved_not_opened",
        ChildOpts::default(),
        || {
            let mut h = GtkHarness::new();
            let view = h.content_view();
            let page = h.servers.https_url("vb-a.test", "/titled/Truoc");
            h.load_ok(view, &page);
            let url = h.servers.https_url("vb-a.test", "/download");
            h.engine.navigate(view, &Url::parse(&url).unwrap()).unwrap();
            let mut events = Vec::new();
            let found = (0..75).any(|_| {
                let (ev, _) = h.wait_for(Duration::from_millis(200), |_| false);
                for e in &ev {
                    if let EngineEvent::NavigationStarting { view: v, nav, .. } = e {
                        h.engine.decide_navigation(*v, *nav, NavDecision::Allow);
                    }
                }
                events.extend(ev);
                events
                    .iter()
                    .any(|e| matches!(e, EngineEvent::DownloadStarting { .. }))
            });
            assert!(found, "no download: {events:?}");
            assert!(events.iter().any(|e| matches!(e,
                EngineEvent::DownloadStarting { view: v, file_name } if *v == view && file_name == "vb-tai-ve.txt")));
            let dir = child::scratch().join("downloads");
            let file = dir.join("vb-tai-ve.txt");
            let saved = support::harness::spin_until(Duration::from_secs(10), || {
                std::fs::read(&file).is_ok_and(|b| b == b"downloaded content\n")
            });
            assert!(saved, "not saved in {}", dir.display());
            events.extend(h.pump_for(Duration::from_millis(500)));
            // The page stays; the download does not commit.
            assert!(
                !events
                    .iter()
                    .any(|e| matches!(e, EngineEvent::NavigationCommitted { .. })),
                "{events:?}"
            );
            assert_eq!(
                h.committed_url(view).map(|u| u.as_str()),
                Some(page.as_str())
            );
            child::report(format!(
                "download saved to {} ({:?})",
                file.display(),
                outcome(&events, view)
            ));
        },
    );
}

#[test]
fn mixed_content_kinds_on_webkitgtk() {
    child::run(
        "mixed_content_kinds_on_webkitgtk",
        ChildOpts::default(),
        || {
            let mut h = GtkHarness::new();
            let view = h.content_view();
            let mixed = |events: &[EngineEvent]| {
                events.iter().rev().find_map(|e| match e {
                    EngineEvent::SecurityStateChanged { info, .. } => Some(info.mixed_content),
                    _ => None,
                })
            };
            // Passive content from an IP literal in the document.
            let url = h.servers.https_url("vb-a.test", "/mixed-inline");
            let mut events = h.load_ok(view, &url);
            events.extend(h.pump_for(Duration::from_millis(500)));
            assert_eq!(mixed(&events), Some(MixedContent::Displayed), "{events:?}");
            assert!(!h.servers.requests_to("/img.png?inline").is_empty());
            // Passive content from a host name: WebKit upgrades it to HTTPS (Mixed Content Level 2),
            // so nothing insecure is displayed.
            let url = h.servers.https_url("vb-a.test", "/mixed-upgraded");
            let mut events = h.load_ok(view, &url);
            events.extend(h.pump_for(Duration::from_millis(800)));
            let upgraded = mixed(&events);
            assert_ne!(upgraded, Some(MixedContent::Displayed), "{events:?}");
            assert!(
                h.servers
                    .requests_to("/img.png?upgraded")
                    .iter()
                    .all(|r| r.scheme == "https"),
                "an insecure request was sent"
            );
            child::report(format!(
                "mixed content: IP-literal image Displayed; host-name image upgraded by WebKit \
             (state {upgraded:?})"
            ));
        },
    );
}

#[test]
fn certificate_errors_report_kind_and_hsts() {
    child::run(
        "certificate_errors_report_kind_and_hsts",
        ChildOpts::default(),
        || {
            let mut h = GtkHarness::new();
            let view = h.content_view();
            let cert_error = |events: &[EngineEvent]| {
                events.iter().find_map(|e| match e {
                    EngineEvent::CertificateError {
                        host,
                        error,
                        is_hsts,
                        top_level,
                        ..
                    } => Some((host.clone(), *error, *is_hsts, *top_level)),
                    _ => None,
                })
            };
            // A certificate for other names.
            let wrong = h.servers.https_url("vb-wrong.test", "/titled/Sai");
            let events = h.load(view, &wrong);
            assert_eq!(
                cert_error(&events),
                Some((
                    "vb-wrong.test".into(),
                    CertErrorKind::HostnameMismatch,
                    Some(false),
                    true
                )),
                "{events:?}"
            );
            // An HSTS host: its policy is reported with the error.
            h.load_ok(view, &h.servers.https_url("vb-hsts.test", "/hsts"));
            let bad = format!("https://vb-hsts.test:{}/titled/HSTS", h.servers.bad);
            let events = h.load(view, &bad);
            let e = cert_error(&events).expect("a certificate error");
            assert_eq!(
                (e.0.as_str(), e.2, e.3),
                ("vb-hsts.test", Some(true), true),
                "{events:?}"
            );
            // An untrusted issuer, no HSTS.
            let untrusted = format!("https://vb-bad.test:{}/titled/X", h.servers.bad);
            let events = h.load(view, &untrusted);
            assert_eq!(
                cert_error(&events),
                Some((
                    "vb-bad.test".into(),
                    CertErrorKind::UntrustedIssuer,
                    Some(false),
                    true
                )),
                "{events:?}"
            );
            child::report(format!("certificate error on the HSTS host: {e:?}"));
        },
    );
}

#[test]
fn browsing_data_cleared_is_reported() {
    child::run(
        "browsing_data_cleared_is_reported",
        ChildOpts::default(),
        || {
            let mut h = GtkHarness::new();
            let view = h.content_view();
            h.load_ok(view, &h.servers.https_url("vb-a.test", "/set-cookie"));
            h.load_ok(view, &h.servers.https_url("vb-a.test", "/cookie"));
            assert!(
                h.page_state_of(view, "cookie")
                    .unwrap_or_default()
                    .contains("vbcookie=persisted")
            );
            let request = h.engine.clear_browsing_data(
                DataKinds {
                    history: false,
                    cookies: true,
                    cache: true,
                },
                None,
            );
            let (events, done) = h.wait_for(
                Duration::from_secs(10),
                |e| matches!(e, EngineEvent::BrowsingDataCleared { request: r } if *r == request),
            );
            assert!(done, "{events:?}");
            h.load_ok(view, &h.servers.https_url("vb-a.test", "/cookie"));
            assert_eq!(h.page_state_of(view, "cookie").as_deref(), Some(""));
        },
    );
}

/// Finding A1: a page's fullscreen request, accepted, then left through
/// [`EngineHost::exit_fullscreen`].
#[test]
#[ignore = "finding A1: WebKitGTK 2.50.4 aborts the process on the page's fullscreen request \
            here (see fullscreen_investigation)"]
fn fullscreen_request_and_exit() {
    child::run("fullscreen_request_and_exit", ChildOpts::default(), || {
        let mut h = GtkHarness::new();
        let view = h.content_view();
        h.load_ok(view, &h.servers.https_url("vb-a.test", "/fullscreen"));
        h.gesture(view, REQUEST_FULLSCREEN).unwrap();
        let (events, entered) = h.wait_for(Duration::from_secs(5), |e| {
            matches!(
                e,
                EngineEvent::FullscreenChanged {
                    fullscreen: true,
                    ..
                }
            )
        });
        assert!(entered, "no FullscreenChanged(true): {events:?}");
        spin(Duration::from_millis(500));
        assert_eq!(h.page_state_of(view, "fullscreen").as_deref(), Some("on"));
        h.engine.exit_fullscreen(view);
        let (events, left) = h.wait_for(Duration::from_secs(5), |e| {
            matches!(
                e,
                EngineEvent::FullscreenChanged {
                    fullscreen: false,
                    ..
                }
            )
        });
        assert!(left, "no FullscreenChanged(false): {events:?}");
        spin(Duration::from_millis(500));
        assert_eq!(h.page_state_of(view, "fullscreen").as_deref(), Some("off"));
    });
}

const REQUEST_FULLSCREEN: &str = "document.documentElement.requestFullscreen().then(\
    function () { vbSet('request', 'resolved'); }, \
    function (e) { vbSet('request', 'rejected:' + e.name); });";

const FULLSCREEN: &str = "fullscreen_investigation";

/// Finding A1 investigation: the page's fullscreen request in a plain WebKit view alone in a
/// window and in the adapter's view in the shell-like window, each in its own process; records
/// how each ends. Fullscreen is verified only by `fullscreen_request_and_exit`.
#[test]
fn fullscreen_investigation() {
    if child::is_child(FULLSCREEN) {
        fullscreen_child();
        return;
    }
    let mut results = Vec::new();
    for mode in ["plain", "adapter"] {
        let out = child::run_raw(
            FULLSCREEN,
            ChildOpts {
                env: vec![("VB_L3_FULLSCREEN".into(), mode.into())],
                timeout: Duration::from_secs(60),
                ..ChildOpts::default()
            },
        );
        let reached: Vec<String> = out
            .output
            .lines()
            .filter_map(|l| l.find("VB-L3: fullscreen").map(|i| l[i + 7..].to_string()))
            .collect();
        results.push(format!("{mode} -> {}: {reached:?}", out.status));
    }
    child::copy_reports(&format!(
        "VB-L3: fullscreen investigation (A1): {}",
        results.join("; ")
    ));
}

fn fullscreen_child() {
    let mode = std::env::var("VB_L3_FULLSCREEN").unwrap_or_default();
    support::harness::init_gtk();
    let servers = support::server::Servers::start();
    let url = servers.https_url("vb-a.test", "/fullscreen");
    let mut harness = None;
    let (window, web) = if mode == "plain" {
        let web = webkit2gtk::WebView::new();
        let window = gtk::Window::new(gtk::WindowType::Toplevel);
        window.set_default_size(1024, 768);
        window.add(&web);
        window.move_(0, 0);
        window.show_all();
        window.present();
        webkit2gtk::WebViewExt::load_uri(&web, &url);
        support::harness::spin_until(Duration::from_secs(10), || {
            webkit2gtk::WebViewExt::estimated_load_progress(&web) >= 1.0
        });
        (window, web)
    } else {
        let mut h = GtkHarness::new();
        let view = h.content_view();
        h.load_ok(view, &url);
        let web = h.engine.web_view(view).unwrap();
        let window = h.window.clone();
        harness = Some(h);
        (window, web)
    };
    child::report(format!("fullscreen {mode}: page loaded, requesting"));
    support::harness::eval_in(
        &web,
        &format!(
            "(function () {{ var d = document.createElement('div');\
               d.style.cssText = 'position:fixed;left:0;top:0;width:100vw;height:100vh;z-index:2147483647';\
               d.addEventListener('click', function () {{ d.remove(); {REQUEST_FULLSCREEN} }});\
               document.documentElement.appendChild(d); return 'ready'; }})()"
        ),
        None,
        Duration::from_secs(5),
    )
    .unwrap();
    spin(Duration::from_millis(50));
    support::harness::click_widget(&web).unwrap();
    spin(Duration::from_secs(2));
    let state = |key: &str| {
        support::harness::eval_in(
            &web,
            &format!("window.vbState && window.vbState.{key} || null"),
            None,
            Duration::from_secs(2),
        )
        .ok()
        .flatten()
    };
    let events = harness
        .as_mut()
        .map(|h| h.pump_for(Duration::from_millis(200)))
        .unwrap_or_default();
    child::report(format!(
        "fullscreen {mode}: survived; page {:?}, request {:?}, window state {:?}, events {events:?}",
        state("fullscreen"),
        state("request"),
        window.window().map(|w| w.state())
    ));
}

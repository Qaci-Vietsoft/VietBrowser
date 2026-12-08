//! Isolation of web content on WebKitGTK (task 5.5, L3-linux): the browser core drives the real
//! adapter with a chrome environment built like the shell's (its own context, the
//! `vietbrowser:` scheme handler, internal pages with the per-view channel), and content pages
//! probe for a way into the native side.
//!
//! The native command handlers a page could reach on Linux are the per-view `vbView` script
//! message handler (adapter, internal pages and overlays only), the `vietbrowser:` scheme handler
//! (chrome context only) and the shell's Tauri IPC (chrome web view only; L4). Every probe checks
//! that the first two received nothing from content, against a positive control showing that an
//! internal page does reach them.

#![cfg(feature = "real-engine")]

mod support;

use serde_json::Value;
use std::time::Duration;
use support::browser::CoreRig;
use support::child::{self, ChildOpts};
use support::harness::eval_in;
use vb_engine_webkitgtk::ViewMessage;
use vb_protocol::{LoadState, TabId};

/// Lists the page's own global names against a fresh same-origin `about:blank` frame, and the
/// application-looking names of that frame (none expected).
const ENUMERATE: &str = r#"(function () {
  var f = document.createElement('iframe');
  document.body.appendChild(f);
  var base = Object.getOwnPropertyNames(f.contentWindow);
  var seen = {};
  base.forEach(function (n) { seen[n] = true; });
  var extra = Object.getOwnPropertyNames(window).filter(function (n) { return !seen[n] && !/^[0-9]+$/.test(n); }).sort();
  var suspicious = base.filter(function (n) { return /tauri|ipc|vietbrowser|^vb|^__vb|^chrome$|^webkit$/i.test(n); });
  f.remove();
  return JSON.stringify({ extra: extra, suspicious: suspicious });
})()"#;

/// What the native handlers have received so far: (view messages, scheme requests).
fn native_received(rig: &mut CoreRig) -> (Vec<ViewMessage>, usize) {
    let messages = rig.b.engine_mut().take_view_messages();
    (messages, rig.chrome.scheme_requests.borrow().len())
}

/// Opens the settings page and shows that its channel and scheme requests are observed.
fn positive_control(rig: &mut CoreRig) -> TabId {
    let before = rig.chrome.scheme_requests.borrow().len();
    let settings = rig.open("vietbrowser://settings/");
    assert!(rig.chrome.scheme_requests.borrow().len() > before);
    let web = rig.web(settings).unwrap();
    eval_in(
        &web,
        "window.webkit.messageHandlers.vbView.postMessage('{\"control\":1}'); 'ok'",
        None,
        Duration::from_secs(5),
    )
    .unwrap();
    let view = rig.view(settings).unwrap();
    let mut got = Vec::new();
    assert!(rig.pump_until(Duration::from_secs(5), |r| {
        got.extend(r.b.engine_mut().take_view_messages());
        !got.is_empty()
    }));
    assert_eq!(
        got,
        vec![ViewMessage {
            view,
            text: "{\"control\":1}".into()
        }]
    );
    settings
}

fn parse(s: &str) -> Value {
    serde_json::from_str(s).unwrap_or_else(|e| panic!("probe result {s:?}: {e}"))
}

/// Checks one frame's probe result: no application global, no message handler, no reachable
/// application scheme.
fn check_probe(where_: &str, r: &Value) {
    let obj = r.as_object().expect("probe object");
    for (k, v) in obj {
        let v = v.as_str().unwrap_or_default();
        if let Some(name) = k.strip_prefix("global.") {
            assert_eq!(v, "undefined", "{where_}: window.{name} is {v}");
        } else if k.starts_with("handler.") {
            assert_eq!(v, "absent", "{where_}: {k} is {v}");
        } else if let Some(url) = k.strip_prefix("fetch.") {
            assert_eq!(v, "blocked", "{where_}: fetch {url} gave {v}");
        }
    }
    assert_eq!(obj["messageHandlers"], "absent", "{where_}");
    assert_eq!(obj["webkit"], "undefined", "{where_}");
    assert_eq!(obj["externalInvoke"], "undefined", "{where_}");
}

fn wait_state(rig: &mut CoreRig, tab: TabId, key: &str) -> Option<String> {
    let script = format!("window.vbState && window.vbState[{key:?}] || null");
    let mut out = None;
    rig.pump_until(Duration::from_secs(10), |r| {
        out = r
            .eval(tab, &script, Duration::from_millis(500))
            .ok()
            .flatten();
        out.is_some()
    });
    out
}

// covers: trust-boundaries/web-content-has-no-native-bridge#content-page-probes-for-ipc
#[test]
fn content_page_probes_for_ipc() {
    child::run("content_page_probes_for_ipc", ChildOpts::default(), || {
        let mut rig = CoreRig::start();
        positive_control(&mut rig);
        let (_, scheme_before) = native_received(&mut rig);
        let tab = rig.open(&rig.servers.https_url("vb-a.test", "/probe"));
        let probe = wait_state(&mut rig, tab, "probe").expect("the probe finished");
        let r = parse(&probe);
        check_probe("page", &r);
        let globals = parse(
            &rig.eval(tab, ENUMERATE, Duration::from_secs(5))
                .unwrap()
                .unwrap(),
        );
        assert_eq!(
            globals["extra"],
            serde_json::json!(["vbSet", "vbState"]),
            "globals beyond the page's own"
        );
        assert_eq!(globals["suspicious"], serde_json::json!([]));
        rig.pump_for(Duration::from_millis(500));
        let (messages, scheme_after) = native_received(&mut rig);
        assert!(messages.is_empty(), "messages from content: {messages:?}");
        assert_eq!(scheme_after, scheme_before, "scheme requests from content");
        child::report(format!("page probe: {probe}; globals {globals}"));
    });
}

// covers: trust-boundaries/web-content-has-no-native-bridge#content-iframe-probes-for-ipc
#[test]
fn content_iframe_probes_for_ipc() {
    child::run(
        "content_iframe_probes_for_ipc",
        ChildOpts::default(),
        || {
            let mut rig = CoreRig::start();
            positive_control(&mut rig);
            let (_, scheme_before) = native_received(&mut rig);
            // A trusted-looking page (vb-a.test) embeds a cross-origin frame (vb-b.test) that probes.
            let frame = rig.servers.https_url("vb-b.test", "/probe");
            let host = rig.servers.https_url(
                "vb-a.test",
                &format!("/iframe?src={}", support::server::percent_encode(&frame)),
            );
            let tab = rig.open(&host);
            let framed = wait_state(&mut rig, tab, "frameProbe").expect("the frame's probe result");
            check_probe("cross-origin frame", &parse(&framed));
            // The embedding page probes as well, and tries to reach through the frame.
            rig.eval(
                tab,
                &format!(
                    "{}; 'started'",
                    support::server::PROBE_SCRIPT.trim().trim_end_matches(';')
                ),
                Duration::from_secs(5),
            )
            .unwrap();
            let top = wait_state(&mut rig, tab, "probe").expect("the page's probe result");
            check_probe("embedding page", &parse(&top));
            let through = rig
                .eval(
                    tab,
                    "(function () { try { var w = document.getElementById('f').contentWindow; \
                   return typeof (w.webkit && w.webkit.messageHandlers); } \
                   catch (e) { return 'blocked:' + e.name; } })()",
                    Duration::from_secs(5),
                )
                .unwrap()
                .unwrap_or_default();
            assert!(
                through.starts_with("blocked") || through == "undefined",
                "through the frame: {through}"
            );
            rig.pump_for(Duration::from_millis(500));
            let (messages, scheme_after) = native_received(&mut rig);
            assert!(messages.is_empty(), "messages from content: {messages:?}");
            assert_eq!(scheme_after, scheme_before, "scheme requests from content");
            child::report(format!(
                "frame probe: {framed}; page probe: {top}; through the frame: {through}"
            ));
        },
    );
}

// covers: trust-boundaries/internal-pages-are-scoped#web-content-navigates-to-internal-scheme
#[test]
fn web_content_navigates_to_internal_scheme() {
    child::run(
        "web_content_navigates_to_internal_scheme",
        ChildOpts::default(),
        || {
            let mut rig = CoreRig::start();
            positive_control(&mut rig);
            let page = rig.servers.https_url("vb-a.test", "/titled/Trang");
            let tab = rig.open(&page);
            rig.eval(tab, "window.vbMark = 'kept'; 'ok'", Duration::from_secs(5))
                .unwrap();
            let (_, scheme_before) = native_received(&mut rig);
            let tabs_before = rig.tabs().len();
            let stays = |rig: &mut CoreRig, what: &str| {
                rig.pump_for(Duration::from_millis(1500));
                let info = rig.tab(tab);
                assert_eq!(info.url, page, "{what}: the tab left its page");
                assert_eq!(info.load, LoadState::Idle, "{what}: {info:?}");
                assert_eq!(
                    rig.eval(tab, "window.vbMark || 'gone'", Duration::from_secs(5))
                        .unwrap()
                        .as_deref(),
                    Some("kept"),
                    "{what}: the document was replaced"
                );
                assert_eq!(rig.tabs().len(), tabs_before, "{what}: a tab opened");
                let snapshot = rig.b.snapshot(rig.w).unwrap();
                assert!(
                    snapshot.external_prompts.is_empty(),
                    "{what}: offered to open an application: {:?}",
                    snapshot.external_prompts
                );
                let (messages, scheme) = native_received(rig);
                assert!(messages.is_empty(), "{what}: {messages:?}");
                assert_eq!(
                    scheme, scheme_before,
                    "{what}: the scheme handler was reached"
                );
            };
            let internal = "vietbrowser://settings/";
            // Navigation: by script, and by a link the user clicks.
            rig.eval(
                tab,
                &format!("setTimeout(function () {{ location.href = '{internal}'; }}, 10); 'ok'"),
                Duration::from_secs(5),
            )
            .unwrap();
            stays(&mut rig, "script navigation");
            rig.gesture(
                tab,
                &format!(
                    "var a = document.createElement('a'); a.href = '{internal}'; \
                     document.body.appendChild(a); a.click();"
                ),
            )
            .unwrap();
            stays(&mut rig, "clicked link");
            // A popup, with a user gesture.
            rig.gesture(
                tab,
                &format!("vbSet('popup', String(window.open('{internal}')));"),
            )
            .unwrap();
            stays(&mut rig, "popup");
            // An embedded frame.
            rig.eval(
                tab,
                &format!(
                    "var f = document.createElement('iframe'); f.id = 'internal'; \
                     f.src = '{internal}'; document.body.appendChild(f); 'ok'"
                ),
                Duration::from_secs(5),
            )
            .unwrap();
            stays(&mut rig, "iframe");
            let frame = rig
                .eval(
                    tab,
                    "(function () { try { return document.getElementById('internal').contentWindow.location.href; } \
                       catch (e) { return 'cross-origin:' + e.name; } })()",
                    Duration::from_secs(5),
                )
                .unwrap()
                .unwrap_or_default();
            assert!(
                !frame.starts_with("vietbrowser:"),
                "the frame loaded the internal page: {frame}"
            );
            // A subresource request.
            rig.eval(
                tab,
                &format!(
                    "fetch('{internal}').then(function () {{ vbSet('fetch', 'ok'); }}, \
                     function () {{ vbSet('fetch', 'blocked'); }}); 'ok'"
                ),
                Duration::from_secs(5),
            )
            .unwrap();
            assert_eq!(
                wait_state(&mut rig, tab, "fetch").as_deref(),
                Some("blocked")
            );
            stays(&mut rig, "fetch");
            let popup = rig
                .eval(tab, "window.vbState.popup || null", Duration::from_secs(5))
                .unwrap();
            // The navigation, the link, the popup and the frame were each refused (and recorded)
            // by the adapter's URL policy; the content context has no handler for the scheme, so
            // the fetch fails in WebKit.
            let refused = rig
                .sink
                .events()
                .iter()
                .filter(|e| format!("{e:?}").contains("internal_from_content"))
                .count();
            assert!(refused >= 4, "refusals recorded: {:?}", rig.sink.events());
            child::report(format!(
                "internal scheme from content: navigation, link, popup ({popup:?}), iframe \
                 (frame location {frame}) and fetch blocked; the tab stayed on its page; \
                 security events {:?}",
                rig.sink.events()
            ));
        },
    );
}

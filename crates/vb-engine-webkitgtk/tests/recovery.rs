//! Engine failure recovery on WebKitGTK (task 5.4, L3-linux): the browser core (`vb-core`)
//! drives the real adapter in a shell-like window, and real engine processes are made to fail.
//!
//! - A tab's renderer crash is a `SIGKILL` of its web process.
//! - An unresponsive renderer is a page in an endless script loop. Finding A2: WebKit notices a
//!   hung web process only when a message to it goes unanswered, so the test gives the page real
//!   (XTest) keyboard input after the loop starts, as a user pressing a key would.
//! - The content environment's shared engine process is its network process (WebKitGTK has no
//!   separate browser process; the UI process is the application itself): a `SIGKILL` of it.
//!
//! Recovery times are printed as `VB-L3:` lines.

#![cfg(feature = "real-engine")]

mod support;

use gtk::prelude::*;
use serde_json::json;
use std::time::{Duration, Instant};
use support::browser::CoreRig;
use support::child::{self, ChildOpts};
use support::harness::{kill, press_on, spin, web_process_of};
use vb_core::ShellRequest;
use vb_engine::{Key, KeyPress};
use vb_protocol::{Event, LoadState, NoticeKind, TabId};
use webkit2gtk::WebViewExt;

const MARK: &str = "window.vbMark = 'kept'; 'ok'";
const READ_MARK: &str = "window.vbMark || 'gone'";

fn ms(d: Duration) -> u128 {
    d.as_millis()
}

fn alive(pid: i32) -> bool {
    std::path::Path::new(&format!("/proc/{pid}")).exists()
        && std::fs::read_to_string(format!("/proc/{pid}/stat"))
            .map(|s| !s.contains(") Z "))
            .unwrap_or(false)
}

/// Whether `tab` shows a fresh document of `url` titled `title`, loaded (not the marked one).
fn reloaded(r: &CoreRig, tab: TabId, url: &str, title: &str) -> bool {
    r.shows(tab, url)
        && r.web(tab)
            .is_some_and(|w| w.uri().as_deref() == Some(url) && !w.is_loading())
        && r.eval(
            tab,
            "document.title + '|' + (window.vbMark || 'gone')",
            Duration::from_millis(500),
        )
        .ok()
        .flatten()
            == Some(format!("{title}|gone"))
}

fn recovery_stopped(events: &[Event]) -> bool {
    events
        .iter()
        .any(|e| matches!(e, Event::NoticeShow(n) if n.notice == NoticeKind::RecoveryStopped))
}

/// Kills the web process of `tab` and waits for the core to show the failure page.
fn crash(rig: &mut CoreRig, tab: TabId) -> Duration {
    let web = rig.web(tab).expect("the tab's view");
    let pid = web_process_of(&web).expect("the tab's web process");
    kill(pid, libc::SIGKILL).unwrap();
    let t = Instant::now();
    assert!(
        rig.pump_until(Duration::from_secs(10), |r| r.tab(tab).load
            == LoadState::Crashed),
        "the tab did not show the failure page: {:?}",
        rig.tab(tab)
    );
    t.elapsed()
}

// covers: engine-host/renderer-failure-recovery#renderer-crash
#[test]
fn renderer_crash() {
    child::run("renderer_crash", ChildOpts::default(), || {
        let mut rig = CoreRig::start();
        let first = rig.active();
        let a = rig.servers.https_url("vb-a.test", "/titled/Mot");
        rig.submit(first, &a);
        let b = rig.servers.https_url("vb-b.test", "/titled/Hai");
        let second = rig.open(&b);
        let second_pid = web_process_of(&rig.web(second).unwrap()).unwrap();
        rig.eval(second, MARK, Duration::from_secs(5)).unwrap();
        let loads_of_b = rig.servers.requests_to("/titled/Hai").len();
        rig.activate(first);
        rig.pump_for(Duration::from_millis(200));
        let first_pid = web_process_of(&rig.web(first).unwrap()).unwrap();
        assert_ne!(first_pid, second_pid, "the two sites share a web process");

        let detected = crash(&mut rig, first);
        rig.pump_for(Duration::from_millis(500));
        // The failure page keeps the page's identity so that it can offer to reload it.
        let info = rig.tab(first);
        assert_eq!(info.load, LoadState::Crashed);
        assert_eq!(info.url, a);
        assert_eq!(info.title, "Mot");
        // The second tab keeps working, without reloading: same process, same document.
        assert!(alive(second_pid), "the second tab's web process died");
        assert_eq!(rig.tab(second).load, LoadState::Idle);
        assert_eq!(
            rig.eval(second, READ_MARK, Duration::from_secs(5))
                .unwrap()
                .as_deref(),
            Some("kept")
        );
        assert_eq!(rig.servers.requests_to("/titled/Hai").len(), loads_of_b);
        let next = rig.servers.https_url("vb-b.test", "/titled/Ba");
        rig.submit(second, &next);
        assert_eq!(rig.tab(first).load, LoadState::Crashed);
        child::report(format!(
            "renderer crash: failure page {} ms after SIGKILL of web process {first_pid}; \
             other tab (process {second_pid}) unaffected",
            ms(detected)
        ));
    });
}

// covers: engine-host/renderer-failure-recovery#reload-after-crash
#[test]
fn reload_after_crash() {
    child::run("reload_after_crash", ChildOpts::default(), || {
        let mut rig = CoreRig::start();
        let tab = rig.active();
        rig.submit(tab, &rig.servers.https_url("vb-a.test", "/titled/Mot"));
        let last = rig.servers.https_url("vb-a.test", "/titled/Bai-viet");
        rig.submit(tab, &last);
        crash(&mut rig, tab);
        let loads = rig.servers.requests_to("/titled/Bai-viet").len();
        let t = Instant::now();
        let r = rig.reload(tab);
        assert!(r.ok, "{r:?}");
        assert!(
            rig.pump_until(Duration::from_secs(15), |r| r.shows(tab, &last)),
            "the tab did not reload {last}: {:?}",
            rig.tab(tab)
        );
        let reloaded = t.elapsed();
        // It navigated again to the last committed URL: a new request, a live page.
        assert_eq!(rig.servers.requests_to("/titled/Bai-viet").len(), loads + 1);
        // WebKit may report the document's title after the load completed.
        assert!(
            rig.pump_until(Duration::from_secs(5), |r| r.tab(tab).title == "Bai-viet"),
            "the reloaded page's title: {:?}",
            rig.tab(tab)
        );
        let web = rig.web(tab).unwrap();
        assert_eq!(web.uri().as_deref(), Some(last.as_str()));
        assert_eq!(
            rig.eval(tab, "document.title", Duration::from_secs(5))
                .unwrap()
                .as_deref(),
            Some("Bai-viet")
        );
        child::report(format!(
            "reload after crash: last committed URL loaded {} ms after reload",
            ms(reloaded)
        ));
    });
}

/// Starts a script loop of `loop_ms` (endless when `None`) in `tab` and gives the page a key
/// press; returns when the core marks the tab unresponsive, with the time since the key press.
fn hang(rig: &mut CoreRig, tab: TabId, loop_ms: Option<u64>) -> Duration {
    let body = match loop_ms {
        Some(n) => format!("var t = Date.now(); while (Date.now() - t < {n}) {{}}"),
        None => "var x = 0; for (;;) { x++; }".to_string(),
    };
    rig.eval(
        tab,
        &format!("setTimeout(function () {{ {body} }}, 50); 'ok'"),
        Duration::from_secs(5),
    )
    .unwrap();
    spin(Duration::from_millis(300));
    let web = rig.web(tab).unwrap();
    web.grab_focus();
    press_on(&web, KeyPress::plain(Key::Char('a'))).unwrap();
    let t = Instant::now();
    assert!(
        rig.pump_until(Duration::from_secs(15), |r| r.tab(tab).load
            == LoadState::Unresponsive),
        "the tab was not marked unresponsive: {:?}",
        rig.tab(tab)
    );
    t.elapsed()
}

// covers: engine-host/renderer-failure-recovery#unresponsive-renderer
#[test]
fn unresponsive_renderer() {
    child::run("unresponsive_renderer", ChildOpts::default(), || {
        let mut rig = CoreRig::start();
        let tab = rig.active();
        let url = rig.servers.https_url("vb-a.test", "/keys");
        rig.submit(tab, &url);
        rig.eval(tab, MARK, Duration::from_secs(5)).unwrap();

        // Waiting: a long but finite loop; the page comes back by itself, not reloaded.
        let start = Instant::now();
        let detected_wait = hang(&mut rig, tab, Some(8000));
        assert!(
            rig.pump_until(Duration::from_secs(20), |r| r.tab(tab).load
                == LoadState::Idle),
            "the tab did not come back after the loop: {:?}",
            rig.tab(tab)
        );
        let back = start.elapsed();
        assert_eq!(
            rig.eval(tab, READ_MARK, Duration::from_secs(5))
                .unwrap()
                .as_deref(),
            Some("kept")
        );

        // Reloading: an endless loop; reload ends the hung renderer and loads the page again.
        let loads = rig.servers.requests_to("/keys").len();
        let detected = hang(&mut rig, tab, None);
        let t = Instant::now();
        let r = rig.reload(tab);
        assert!(r.ok, "{r:?}");
        assert!(
            rig.pump_until(Duration::from_secs(15), |r| r.shows(tab, &url)
                && r.servers.requests_to("/keys").len() > loads),
            "the tab did not reload: {:?}",
            rig.tab(tab)
        );
        let reloaded = t.elapsed();
        assert_eq!(
            rig.eval(tab, READ_MARK, Duration::from_secs(5))
                .unwrap()
                .as_deref(),
            Some("gone")
        );
        child::report(format!(
            "unresponsive renderer: marked unresponsive {} ms after the key press (8 s loop) and \
             {} ms (endless loop); back to normal {} ms after the 8 s loop started; reload of \
             the hung tab loaded in {} ms",
            ms(detected_wait),
            ms(detected),
            ms(back),
            ms(reloaded)
        ));
    });
}

// covers: engine-host/browser-process-failure-recovery#content-browser-process-exits
#[test]
fn content_browser_process_exits() {
    child::run(
        "content_browser_process_exits",
        ChildOpts::default(),
        || {
            let mut rig = CoreRig::start();
            let urls = [
                rig.servers.https_url("vb-a.test", "/titled/Mot"),
                rig.servers.https_url("vb-b.test", "/titled/Hai"),
                rig.servers.https_url("vb-a.test", "/titled/Ba"),
            ];
            let first = rig.active();
            rig.submit(first, &urls[0]);
            let tabs = [first, rig.open(&urls[1]), rig.open(&urls[2])];
            let before: Vec<_> = tabs.iter().map(|t| rig.view(*t).unwrap()).collect();
            let loads: Vec<usize> = ["/titled/Mot", "/titled/Hai", "/titled/Ba"]
                .iter()
                .map(|p| rig.servers.requests_to(p).len())
                .collect();
            for t in tabs {
                rig.eval(t, MARK, Duration::from_secs(5)).unwrap();
            }
            rig.take_events();
            let pid = rig
                .b
                .engine()
                .content_network_process()
                .expect("the content network process");

            kill(pid, libc::SIGKILL).unwrap();
            let t0 = Instant::now();
            let mut recreated = None;
            let mut probes = 0u32;
            let mut slowest = Duration::ZERO;
            let mut last_turn = Instant::now();
            let mut longest_turn = Duration::ZERO;
            let mut next_probe = Instant::now();
            let done = rig.pump_until(Duration::from_secs(30), |r| {
                longest_turn = longest_turn.max(last_turn.elapsed());
                if Instant::now() >= next_probe {
                    // The chrome keeps answering: a script in the chrome web view and a command.
                    let answer = r.chrome_responds(Duration::from_secs(2));
                    assert!(answer.is_some(), "the chrome stopped answering");
                    slowest = slowest.max(answer.unwrap());
                    let snapshot = r.cmd("window.snapshot", json!({ "windowId": r.w.0 }));
                    assert!(snapshot.ok, "{snapshot:?}");
                    probes += 1;
                    next_probe = Instant::now() + Duration::from_millis(100);
                }
                let views: Vec<_> = tabs.iter().map(|t| r.view(*t)).collect();
                let all_new = views
                    .iter()
                    .zip(&before)
                    .all(|(v, b)| v.is_some_and(|v| v != *b));
                if all_new && recreated.is_none() {
                    recreated = Some(t0.elapsed());
                }
                last_turn = Instant::now();
                all_new
                    && tabs
                        .iter()
                        .zip(&urls)
                        .zip(["Mot", "Hai", "Ba"])
                        .all(|((t, u), title)| reloaded(r, *t, u, title))
            });
            let recovered = t0.elapsed();
            assert!(
                done,
                "the tabs were not recovered: {:?}",
                tabs.iter().map(|t| rig.tab(*t)).collect::<Vec<_>>()
            );
            // Re-created (new views) and reloaded (new requests, fresh documents) at their URLs.
            for (i, t) in tabs.iter().enumerate() {
                let path = ["/titled/Mot", "/titled/Hai", "/titled/Ba"][i];
                assert!(
                    rig.servers.requests_to(path).len() > loads[i],
                    "tab {i} reloaded"
                );
                assert_eq!(
                    rig.eval(*t, READ_MARK, Duration::from_secs(5))
                        .unwrap()
                        .as_deref(),
                    Some("gone"),
                    "tab {i} is a new document"
                );
                assert_eq!(
                    rig.web(*t).unwrap().uri().as_deref(),
                    Some(urls[i].as_str())
                );
            }
            assert!(!recovery_stopped(&rig.take_events()));
            let new_pid = rig.b.engine().content_network_process();
            assert!(
                new_pid.is_some_and(|p| p != pid),
                "a new network process runs"
            );
            // Only the active tab is visible, and switching still works.
            let active = rig.active();
            for t in tabs {
                assert_eq!(
                    rig.web(t).unwrap().is_mapped(),
                    t == active,
                    "tab {t} mapped"
                );
            }
            let r = rig.activate(tabs[0]);
            assert!(r.ok, "{r:?}");
            rig.pump_for(Duration::from_millis(300));
            assert!(rig.web(tabs[0]).unwrap().is_mapped());
            child::report(format!(
                "content network process {pid} killed: 3 views re-created in {} ms, all 3 tabs \
             reloaded in {} ms; chrome answered {probes} probes during recovery (slowest {} ms, \
             longest main-loop turn {} ms)",
                ms(recreated.unwrap_or(recovered)),
                ms(recovered),
                ms(slowest),
                ms(longest_turn)
            ));
        },
    );
}

// covers: engine-host/browser-process-failure-recovery#repeated-failure
#[test]
fn repeated_failure() {
    child::run("repeated_failure", ChildOpts::default(), || {
        let mut rig = CoreRig::start();
        let tab = rig.active();
        let url = rig.servers.https_url("vb-a.test", "/titled/Mot");
        rig.submit(tab, &url);
        let start = Instant::now();
        let mut times = Vec::new();
        // Three failures within five minutes are recovered from.
        for i in 0..3 {
            let view = rig.view(tab).unwrap();
            let pid = rig
                .b
                .engine()
                .content_network_process()
                .expect("the content network process");
            kill(pid, libc::SIGKILL).unwrap();
            let t = Instant::now();
            assert!(
                rig.pump_until(Duration::from_secs(30), |r| r
                    .view(tab)
                    .is_some_and(|v| v != view)
                    && reloaded(r, tab, &url, "Mot")),
                "failure {} was not recovered from: {:?}",
                i + 1,
                rig.tab(tab)
            );
            times.push(ms(t.elapsed()));
            assert!(!recovery_stopped(&rig.take_events()));
        }
        // The fourth stops automatic recovery and offers a restart.
        let view = rig.view(tab).unwrap();
        let pid = rig
            .b
            .engine()
            .content_network_process()
            .expect("the content network process");
        kill(pid, libc::SIGKILL).unwrap();
        let mut events = Vec::new();
        assert!(
            rig.pump_until(Duration::from_secs(15), |r| {
                events.extend(r.take_events());
                recovery_stopped(&events)
            }),
            "no restart offer after the fourth failure"
        );
        let elapsed = start.elapsed();
        assert!(elapsed < Duration::from_secs(300));
        rig.pump_for(Duration::from_secs(2));
        let info = rig.tab(tab);
        assert_eq!(info.load, LoadState::Crashed);
        assert_eq!(info.url, url);
        assert_eq!(rig.view(tab), None, "no view was re-created");
        assert!(rig.b.engine().web_view(view).is_none());
        // The offered action restarts the browser.
        let r = rig.cmd("app.restart", json!({}));
        assert!(r.ok, "{r:?}");
        assert!(
            rig.take_shell_requests()
                .iter()
                .any(|s| matches!(s, ShellRequest::Restart))
        );
        child::report(format!(
            "repeated failure: recoveries {times:?} ms; fourth failure {} ms after the first \
             stopped recovery with the restart offer",
            ms(elapsed)
        ));
    });
}

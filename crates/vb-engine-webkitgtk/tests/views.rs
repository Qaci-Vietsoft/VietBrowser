//! Per-tab web views of the WebKitGTK adapter (task 5.2, L3-linux): creation, visibility,
//! bounds, input and release, in a shell-like GTK window (a `gtk::Overlay` holding the adapter's
//! stack), and the shell seam: views and chrome views requested before the window exists, and
//! the per-view channel of chrome views.

#![cfg(feature = "real-engine")]

mod support;

use gtk::prelude::*;
use std::time::Duration;
use support::child::{self, ChildOpts};
use support::harness::{
    BOUNDS, GtkHarness, HOST, TestChrome, init_gtk, press_on, shell_like_window, spin, spin_until,
};
use vb_engine::{CreateView, EngineEvent, EngineHost, EnvKind, Key, KeyPress, NavOutcome};
use vb_engine_webkitgtk::{DataLayout, EngineOptions, ViewMessage, WebKitEngine};
use vb_security::events::MemorySink;
use webkit2gtk::WebViewExt;

// covers: engine-host/web-view-per-tab#view-released-on-close
#[test]
fn view_released_on_close() {
    child::run("view_released_on_close", ChildOpts::default(), || {
        let mut h = GtkHarness::new();
        let view = h.content_view();
        let other = h.content_view();
        let url = h.servers.https_url("vb-a.test", "/titled/closing");
        h.load_ok(view, &url);
        h.load_ok(other, &h.servers.https_url("vb-a.test", "/titled/stays"));
        h.engine.set_visible(view, true);
        let web = h.engine.web_view(view).expect("the view");
        let weak = web.downgrade();
        let stack = web
            .parent()
            .and_then(|p| p.downcast::<gtk::Stack>().ok())
            .expect("in the window's stack");
        let children = stack.children().len();
        let pid = h.web_process_of(view).ok();
        // The page keeps producing engine events: a title change every 50 ms.
        h.eval(
            view,
            "var n = 0; setInterval(function () { document.title = 'tick ' + (n++); }, 50); 'ok'",
        )
        .unwrap();
        let (_, ticked) = h.wait_for(
            Duration::from_secs(5),
            |e| matches!(e, EngineEvent::TitleChanged { view: v, .. } if *v == view),
        );
        assert!(ticked, "the page changes its title");
        drop(web);
        h.engine.close_view(view);
        // No further engine events for the closed view.
        let after = h.pump_for(Duration::from_secs(2));
        assert!(
            after.iter().all(|e| e.view() != Some(view)),
            "events after close: {after:?}"
        );
        // Its web view is released: out of the window and finalized.
        assert!(
            spin_until(Duration::from_secs(5), || weak.upgrade().is_none()),
            "the web view was not finalized"
        );
        assert_eq!(stack.children().len(), children - 1);
        assert!(h.engine.web_view(view).is_none());
        // Its web process goes away (WebKit may keep it a moment).
        let exited = pid.is_some_and(|p| {
            spin_until(Duration::from_secs(10), || !h.web_processes().contains(&p))
        });
        child::report(format!(
            "closed view: widget finalized; web process {pid:?} exited: {exited}"
        ));
        // The other tab is unaffected.
        h.load_ok(
            other,
            &h.servers.https_url("vb-a.test", "/titled/still-works"),
        );
    });
}

// covers: engine-host/web-view-per-tab#only-active-tab-is-visible
#[test]
fn only_active_tab_is_visible() {
    child::run("only_active_tab_is_visible", ChildOpts::default(), || {
        let mut h = GtkHarness::new();
        let tabs = [h.content_view(), h.content_view(), h.content_view()];
        let keys = h.servers.https_url("vb-a.test", "/keys");
        for t in tabs {
            h.engine.set_visible(t, true);
            h.load_ok(t, &format!("{keys}?tab={t}"));
        }
        // The core activates the second tab.
        h.engine.set_visible(tabs[2], false);
        h.engine.set_visible(tabs[1], true);
        h.engine.focus_view(tabs[1]);
        spin(Duration::from_millis(300));
        let webs: Vec<webkit2gtk::WebView> = tabs
            .iter()
            .map(|t| h.engine.web_view(*t).unwrap())
            .collect();
        for (i, w) in webs.iter().enumerate() {
            assert_eq!(w.is_mapped(), i == 1, "tab {i} mapped: {}", w.is_mapped());
            assert_eq!(w.is_drawable(), i == 1, "tab {i} drawable");
        }
        // It fills the content rectangle the core gave.
        let a = webs[1].allocation();
        let top = webs[1].toplevel().unwrap();
        let origin = webs[1].translate_coordinates(&top, 0, 0).unwrap();
        assert_eq!(
            (origin.0, origin.1, a.width(), a.height()),
            (
                BOUNDS.x as i32,
                BOUNDS.y as i32,
                BOUNDS.width as i32,
                BOUNDS.height as i32
            ),
            "the visible view's rectangle"
        );
        // It receives input; the others receive none.
        press_on(&webs[1], KeyPress::plain(Key::Char('q'))).unwrap();
        h.native_click(tabs[1]).unwrap();
        spin(Duration::from_millis(300));
        let state = |h: &mut GtkHarness, t, k: &str| h.page_state_of(t, k);
        assert_eq!(state(&mut h, tabs[1], "keys").as_deref(), Some("q"));
        assert_eq!(state(&mut h, tabs[1], "clicks").as_deref(), Some("1"));
        for t in [tabs[0], tabs[2]] {
            assert_eq!(state(&mut h, t, "keys"), None, "tab {t} got a key");
            assert_eq!(state(&mut h, t, "clicks"), None, "tab {t} got a click");
        }
        // Switching back moves visibility and input with it.
        h.engine.set_visible(tabs[1], false);
        h.engine.set_visible(tabs[0], true);
        h.engine.focus_view(tabs[0]);
        spin(Duration::from_millis(300));
        assert!(webs[0].is_mapped() && !webs[1].is_mapped() && !webs[2].is_mapped());
        press_on(&webs[0], KeyPress::plain(Key::Char('w'))).unwrap();
        spin(Duration::from_millis(300));
        assert_eq!(state(&mut h, tabs[0], "keys").as_deref(), Some("w"));
        assert_eq!(state(&mut h, tabs[1], "keys").as_deref(), Some("q"));
    });
}

/// The core creates a window's first tab before the shell has the window: the view (and the
/// bounds) are accepted for a host that is not attached and placed when it is.
#[test]
fn views_created_before_the_window_are_placed_when_it_is_attached() {
    child::run(
        "views_created_before_the_window_are_placed_when_it_is_attached",
        ChildOpts::default(),
        || {
            init_gtk();
            let servers = support::server::Servers::start();
            let layout = DataLayout::from_env().unwrap();
            let opts = EngineOptions::new(layout, std::sync::Arc::new(MemorySink::new()));
            let mut engine = WebKitEngine::new(opts).expect("the adapter starts");
            let view = engine
                .create_view(CreateView {
                    env: EnvKind::Content,
                    host: HOST,
                    popup_for: None,
                })
                .expect("a view for a window that does not exist yet");
            engine.set_visible(view, true);
            engine.set_bounds(HOST, BOUNDS);
            let url = servers.https_url("vb-a.test", "/titled/early");
            engine
                .navigate(view, &vb_engine::Url::parse(&url).unwrap())
                .unwrap();
            let (_window, overlay) = shell_like_window(None);
            engine.attach_host(HOST, &overlay);
            let mut done = false;
            let deadline = std::time::Instant::now() + Duration::from_secs(15);
            while !done && std::time::Instant::now() < deadline {
                spin(Duration::from_millis(20));
                for e in engine.take_events() {
                    match e {
                        EngineEvent::NavigationStarting { view: v, nav, .. } => {
                            engine.decide_navigation(v, nav, vb_engine::NavDecision::Allow)
                        }
                        EngineEvent::NavigationCompleted {
                            view: v, outcome, ..
                        } if v == view => {
                            assert_eq!(outcome, NavOutcome::Succeeded);
                            done = true;
                        }
                        _ => {}
                    }
                }
            }
            assert!(done, "the early view loaded");
            let web = engine.web_view(view).unwrap();
            spin(Duration::from_millis(200));
            assert!(web.is_mapped());
            assert_eq!(
                (web.allocation().width(), web.allocation().height()),
                (BOUNDS.width as i32, BOUNDS.height as i32)
            );
        },
    );
}

/// Chrome views requested before any chrome context exists wait for the window's chrome web
/// view, then load; they carry the per-view channel both ways.
#[test]
fn chrome_views_wait_for_the_window_and_carry_the_channel() {
    child::run(
        "chrome_views_wait_for_the_window_and_carry_the_channel",
        ChildOpts::default(),
        || {
            init_gtk();
            let layout = DataLayout::from_env().unwrap();
            let opts = EngineOptions::new(layout.clone(), std::sync::Arc::new(MemorySink::new()));
            let mut engine = WebKitEngine::new(opts).expect("the adapter starts");
            let woken = std::rc::Rc::new(std::cell::Cell::new(0u32));
            let w = woken.clone();
            engine.set_waker(std::rc::Rc::new(move || w.set(w.get() + 1)));
            let page = engine
                .create_view(CreateView {
                    env: EnvKind::Chrome,
                    host: HOST,
                    popup_for: None,
                })
                .expect("an internal page before the window exists");
            engine
                .navigate(
                    page,
                    &vb_engine::Url::parse("vietbrowser://newtab/").unwrap(),
                )
                .unwrap();
            engine.set_visible(page, true);
            assert!(engine.web_view(page).is_none(), "not created yet");
            let chrome = TestChrome::new(&layout);
            let (_window, overlay) = shell_like_window(Some(&chrome.view));
            let overlays = engine.attach_window(HOST, &overlay, &chrome.view).unwrap();
            assert!(overlays.is_empty());
            engine.set_bounds(HOST, BOUNDS);
            let mut done = false;
            let deadline = std::time::Instant::now() + Duration::from_secs(15);
            while !done && std::time::Instant::now() < deadline {
                spin(Duration::from_millis(20));
                for e in engine.take_events() {
                    match e {
                        EngineEvent::NavigationStarting { view: v, nav, .. } => {
                            engine.decide_navigation(v, nav, vb_engine::NavDecision::Allow)
                        }
                        EngineEvent::NavigationCompleted {
                            view: v, outcome, ..
                        } if v == page => {
                            assert_eq!(outcome, NavOutcome::Succeeded);
                            done = true;
                        }
                        _ => {}
                    }
                }
            }
            assert!(done, "the internal page loaded");
            assert!(woken.get() > 0, "the waker ran");
            assert_eq!(
                chrome.scheme_requests.borrow().as_slice(),
                ["vietbrowser://newtab/"]
            );
            let web = engine.web_view(page).unwrap();
            assert_eq!(web.context(), Some(chrome.context.clone()));
            // The page posts on its channel...
            let before = woken.get();
            support::harness::eval_in(
                &web,
                "window.__vbView = { receive: function (m) { window.got = (window.got || []).concat([m]); } };\
                 window.webkit.messageHandlers.vbView.postMessage('{\"vbChannel\":\"hello\"}'); 'ok'",
                None,
                Duration::from_secs(5),
            )
            .unwrap();
            assert!(spin_until(Duration::from_secs(5), || woken.get() > before));
            assert_eq!(
                engine.take_view_messages(),
                vec![ViewMessage {
                    view: page,
                    text: "{\"vbChannel\":\"hello\"}".into()
                }]
            );
            // ...and receives what the shell hands it.
            engine.post_to_view(page, "{\"kind\":\"response\"}");
            engine.deliver_event(HOST, "{\"kind\":\"event\"}");
            let got = || {
                support::harness::eval_in(
                    &web,
                    "JSON.stringify(window.got || [])",
                    None,
                    Duration::from_secs(2),
                )
                .ok()
                .flatten()
                .unwrap_or_default()
            };
            assert!(spin_until(Duration::from_secs(5), || got().contains("event")));
            assert_eq!(
                got(),
                "[\"{\\\"kind\\\":\\\"response\\\"}\",\"{\\\"kind\\\":\\\"event\\\"}\"]"
            );
        },
    );
}

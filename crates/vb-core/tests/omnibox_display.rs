//! L2 omnibox display form on the simulated engine: the core computes how the omnibox shows the
//! host of each tab's URL with the host display policy of `vb-omnibox` (Unicode unless
//! confusable, and the registrable domain to emphasize) and sends it with every URL change and
//! in snapshots. Simulated evidence only.

mod common;

use common::Fx;
use serde_json::json;
use vb_engine_sim::{Call, SimPage, Stall};
use vb_protocol::{Event, LoadState, TabId, TabUpdate, UrlDisplay};

fn display(host: &str, domain: Option<&str>) -> Option<UrlDisplay> {
    Some(UrlDisplay {
        host: host.into(),
        registrable_domain: domain.map(str::to_owned),
    })
}

/// The `tab.updated` payloads for `tab` collected so far.
fn updates(fx: &mut Fx, tab: TabId) -> Vec<TabUpdate> {
    fx.payloads()
        .into_iter()
        .filter_map(|e| match e {
            Event::TabUpdated(u) if u.tab_id == tab => Some(u),
            _ => None,
        })
        .collect()
}

/// Every update that changes the URL carries the display form, and no other update does.
fn assert_display_follows_url(updates: &[TabUpdate]) {
    for u in updates {
        assert_eq!(u.url.is_some(), u.display.is_some(), "{u:?}");
    }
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

#[test]
fn display_comes_with_every_url_change_and_in_snapshots() {
    let mut fx = Fx::new();
    let tab = fx.active();
    // The new tab page: an internal URL whose host is the page.
    assert_eq!(fx.tab(tab).display, display("newtab", None));

    fx.serve(
        "https://accounts.example.com.vn/login?x=1",
        SimPage::titled("Đăng nhập"),
    );
    fx.events();
    fx.go("https://accounts.example.com.vn/login?x=1");
    let ups = updates(&mut fx, tab);
    assert_display_follows_url(&ups);
    let emphasized = display("accounts.example.com.vn", Some("example.com.vn"));
    assert_eq!(
        ups.iter().rev().find_map(|u| u.display.clone()),
        Some(emphasized.clone())
    );
    assert_eq!(fx.tab(tab).display, emphasized);
    let snap = fx.cmd("window.snapshot", json!({ "windowId": fx.w.0 }));
    assert_eq!(
        snap.result.unwrap()["tabs"][0]["display"],
        json!({ "host": "accounts.example.com.vn", "registrableDomain": "example.com.vn" })
    );

    // Same host, same-document change: sent again with the new URL.
    let view = fx.view(tab);
    fx.engine_do(|e| e.same_document(view, "https://accounts.example.com.vn/login#otp"));
    let ups = updates(&mut fx, tab);
    assert_display_follows_url(&ups);
    let with_url: Vec<_> = ups.iter().filter(|u| u.url.is_some()).collect();
    assert_eq!(with_url.len(), 1, "{ups:?}");
    assert_eq!(with_url[0].display, Some(emphasized.clone()));

    // A pending navigation changes neither the URL nor its display form.
    fx.serve(
        "https://tin.other.vn/",
        SimPage::titled("Other").stalled(Stall::BeforeCommit),
    );
    fx.go("https://tin.other.vn/");
    let ups = updates(&mut fx, tab);
    assert_display_follows_url(&ups);
    assert!(ups.iter().all(|u| u.display.is_none()), "{ups:?}");
    assert_eq!(fx.tab(tab).display, emphasized);
    fx.engine_do(|e| e.resume(view));
    assert_eq!(
        fx.tab(tab).display,
        display("tin.other.vn", Some("other.vn"))
    );

    // An IP address has no registrable domain.
    fx.serve("http://192.168.1.1/", SimPage::titled("Router"));
    fx.go("http://192.168.1.1/");
    assert_display_follows_url(&updates(&mut fx, tab));
    assert_eq!(fx.tab(tab).display, display("192.168.1.1", None));

    // A URL without a host clears the display form with `null`.
    fx.go("file:///home/user/trang.html");
    let ups = updates(&mut fx, tab);
    assert_display_follows_url(&ups);
    assert_eq!(ups.iter().rev().find_map(|u| u.display.clone()), Some(None));
    assert_eq!(fx.tab(tab).display, None);
}

#[test]
fn error_page_shows_the_display_form_of_the_attempted_url() {
    let mut fx = Fx::new();
    let tab = fx.go("https://khong-ton-tai.invalid/");
    assert_eq!(fx.tab(tab).load, LoadState::Failed);
    assert_eq!(fx.tab(tab).url, "https://khong-ton-tai.invalid/");
    assert_eq!(fx.tab(tab).display, display("khong-ton-tai.invalid", None));
}

// covers: omnibox/input-classification#internationalized-domain
#[test]
fn internationalized_domain_navigates_in_punycode_and_displays_in_unicode() {
    let mut fx = Fx::new();
    fx.serve(
        "https://xn--tnmin-hsa0954c.vn/",
        SimPage::titled("Tên miền"),
    );
    fx.sim().take_calls();
    let tab = fx.go("tênmiền.vn");
    assert_eq!(navigated(&mut fx), ["https://xn--tnmin-hsa0954c.vn/"]);
    let info = fx.tab(tab);
    assert_eq!(info.url, "https://xn--tnmin-hsa0954c.vn/");
    assert_eq!(info.display, display("tênmiền.vn", Some("tênmiền.vn")));
    let ups = updates(&mut fx, tab);
    assert_display_follows_url(&ups);
    assert_eq!(
        ups.iter().rev().find_map(|u| u.display.clone()),
        Some(display("tênmiền.vn", Some("tênmiền.vn")))
    );
}

// covers: omnibox/input-classification#confusable-mixed-script-domain
#[test]
fn mixed_script_host_displays_in_punycode() {
    let mut fx = Fx::new();
    // Latin letters with a Cyrillic `а` (U+0430).
    fx.serve("https://xn--pple-43d.com/", SimPage::titled("Not Apple"));
    fx.sim().take_calls();
    let tab = fx.go("https://\u{0430}pple.com/");
    assert_eq!(navigated(&mut fx), ["https://xn--pple-43d.com/"]);
    let info = fx.tab(tab);
    assert_eq!(info.url, "https://xn--pple-43d.com/");
    assert_eq!(
        info.display,
        display("xn--pple-43d.com", Some("xn--pple-43d.com"))
    );
    assert_display_follows_url(&updates(&mut fx, tab));
}

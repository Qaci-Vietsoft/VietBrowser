//! L2 visit recording and omnibox suggestions on the simulated engine (tasks 3.9, 3.10), with
//! real history storage in a temporary profile. Simulated evidence only.

mod common;

use common::{Fx, NOW};
use serde_json::json;
use vb_engine_sim::SimPage;
use vb_protocol::{Event, OmniboxSuggestions, SuggestionKind, TabId};
use vb_storage::Transition;

const DAY: i64 = 24 * 60 * 60 * 1000;

fn titled(fx: &mut Fx, u: &str, title: &str) {
    fx.serve(u, SimPage::titled(title));
}

/// Types `text` in the omnibox of `tab` (caret at the end) and returns the answer to the query.
fn query(fx: &mut Fx, tab: TabId, id: u32, text: &str, allow_inline: bool) -> OmniboxSuggestions {
    send_query(fx, tab, id, text, allow_inline);
    fx.wait_io();
    suggestions(fx)
        .into_iter()
        .find(|s| s.query_id.0 == id)
        .unwrap_or_else(|| panic!("no answer to query {id}"))
}

fn send_query(fx: &mut Fx, tab: TabId, id: u32, text: &str, allow_inline: bool) {
    let w = fx.window_of(tab);
    let r = fx.cmd_in(
        w,
        "omnibox.query",
        json!({
            "windowId": w.0,
            "tabId": tab.0,
            "queryId": id,
            "text": text,
            "cursor": text.encode_utf16().count(),
            "allowInline": allow_inline,
        }),
    );
    assert!(r.ok, "{r:?}");
}

fn suggestions(fx: &mut Fx) -> Vec<OmniboxSuggestions> {
    fx.payloads()
        .into_iter()
        .filter_map(|e| match e {
            Event::OmniboxSuggestions(s) => Some(s),
            _ => None,
        })
        .collect()
}

fn history_urls(s: &OmniboxSuggestions) -> Vec<&str> {
    s.items
        .iter()
        .filter(|i| i.kind == SuggestionKind::History)
        .map(|i| i.url.as_str())
        .collect()
}

/// Seeds history directly in storage (as earlier sessions would have left it).
fn seed(fx: &Fx, url: &str, title: &str, ago_ms: i64, transition: Transition) {
    fx.storage
        .history
        .record_visit(url, title, NOW - ago_ms, transition)
        .unwrap();
}

// -------------------------------------------------------------------------------------------------
// Recording

// covers: browsing-history/record-visits#visit-recorded
#[test]
fn committed_navigation_records_a_visit_at_the_current_time() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Example Domain");
    fx.go("https://example.com/");
    assert_eq!(
        fx.history(),
        vec![(
            "https://example.com/".to_owned(),
            "Example Domain".to_owned()
        )]
    );
    let page = fx.storage.history.query(None, None, 10).unwrap();
    assert_eq!(page.entries[0].visit_ms, NOW);
}

// covers: browsing-history/record-visits#title-updated-after-load
#[test]
fn title_set_after_load_updates_the_history_entry() {
    let mut fx = Fx::new();
    fx.serve("https://example.com/", SimPage::untitled());
    let tab = fx.go("https://example.com/");
    // Written with the empty title first.
    assert_eq!(
        fx.history(),
        vec![("https://example.com/".to_owned(), String::new())]
    );
    let view = fx.view(tab);
    fx.engine_do(|e| e.set_title(view, "Trang chủ"));
    assert_eq!(
        fx.history(),
        vec![("https://example.com/".to_owned(), "Trang chủ".to_owned())]
    );
    assert_eq!(fx.tab(tab).title, "Trang chủ");

    // A title set while the visit is still buffered patches the buffered visit.
    fx.serve("https://example.com/two", SimPage::untitled());
    fx.go("https://example.com/two");
    fx.engine_do(|e| e.set_title(view, "Trang hai"));
    assert_eq!(
        fx.history()[0],
        ("https://example.com/two".to_owned(), "Trang hai".to_owned())
    );
}

// covers: browsing-history/record-visits#excluded-navigations
#[test]
fn failed_subframe_internal_data_and_about_navigations_are_not_recorded() {
    let mut fx = Fx::new();
    // A failed navigation.
    let tab = fx.go("https://khong-ton-tai.example/");
    assert_eq!(fx.tab(tab).load, vb_protocol::LoadState::Failed);
    // A subframe navigation inside a recorded page.
    titled(&mut fx, "https://a.example/", "A");
    fx.go("https://a.example/");
    let view = fx.view(tab);
    fx.engine_do(|e| e.subframe_navigate(view, "https://b.example/frame"));
    // Internal pages.
    fx.new_tab(Some("vietbrowser://settings/"));
    fx.new_tab(Some("vietbrowser://history/"));
    // data: and about: URLs that do load.
    let other = fx.new_tab(None);
    let r = fx.submit(other, "data:text/plain,xin chao");
    assert!(r.ok);
    assert!(fx.tab(other).url.starts_with("data:text/plain"));
    fx.submit(other, "about:blank");
    assert_eq!(fx.tab(other).url, "about:blank");

    assert_eq!(
        fx.history(),
        vec![("https://a.example/".to_owned(), "A".to_owned())]
    );
}

// covers: browsing-history/record-visits#reload-does-not-inflate-count
#[test]
fn reload_is_recorded_as_a_reload_without_counting_as_typed() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://vnexpress.net/", "VnExpress");
    let tab = fx.go("https://vnexpress.net/");
    for _ in 0..2 {
        fx.ok(
            "nav.reload",
            json!({ "windowId": fx.w.0, "tabId": tab.0, "bypassCache": false }),
        );
    }
    assert_eq!(fx.history().len(), 3);
    let c = fx
        .storage
        .history
        .suggest("vnexpress", 10)
        .wait()
        .unwrap()
        .remove(0);
    assert_eq!(c.url, "https://vnexpress.net/");
    assert_eq!((c.visit_count, c.typed_count), (1, 1));
    let mut transitions: Vec<Transition> = c.recent_visits.iter().map(|v| v.1).collect();
    transitions.sort_by_key(|t| t.code());
    assert_eq!(
        transitions,
        vec![Transition::Typed, Transition::Reload, Transition::Reload]
    );
}

#[test]
fn visits_are_written_after_one_second_or_fifty_visits() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Example");
    fx.go("https://example.com/");
    assert_eq!(fx.b.buffered_visits(), 1);
    fx.clock.advance(999);
    fx.pump();
    assert!(fx.stored_history().is_empty());
    fx.events();
    fx.clock.advance(1);
    fx.pump();
    assert_eq!(fx.stored_history().len(), 1);
    assert_eq!(fx.b.buffered_visits(), 0);
    // Every window learns that history changed.
    assert!(
        fx.payloads()
            .iter()
            .any(|e| matches!(e, Event::HistoryChanged(_)))
    );

    // Fifty buffered visits are written at once, without waiting.
    for i in 0..49 {
        let u = format!("https://example.com/{i}");
        titled(&mut fx, &u, "Trang");
        fx.go(&u);
        assert_eq!(fx.stored_history().len(), 1, "written early at {i}");
    }
    titled(&mut fx, "https://example.com/last", "Trang");
    fx.go("https://example.com/last");
    assert_eq!(fx.stored_history().len(), 51);
    assert_eq!(fx.b.buffered_visits(), 0);
}

// covers: browser-shell/graceful-shutdown#exit-with-pending-writes
#[test]
fn visits_buffered_at_exit_are_in_history_after_the_next_launch() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Example");
    fx.go("https://example.com/");
    fx.clock.advance(300);
    fx.pump();
    // Recorded less than a second ago: still buffered.
    assert!(fx.stored_history().is_empty());
    let fx = fx.restart();
    assert_eq!(
        fx.stored_history(),
        vec![("https://example.com/".to_owned(), "Example".to_owned())]
    );
}

#[test]
fn history_commands_write_the_buffer_first() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Example");
    fx.go("https://example.com/");
    let history = fx.new_tab(Some("vietbrowser://history/"));
    let key = fx.view_key(history);
    let r = fx.send(&key, "history.query", json!({ "limit": 50 }));
    assert!(r.ok, "{r:?}");
    let entries = r.result.unwrap()["entries"].clone();
    assert_eq!(entries[0]["url"], "https://example.com/");
}

// -------------------------------------------------------------------------------------------------
// Suggestions

// covers: omnibox/history-suggestions#diacritic-insensitive-match
#[test]
fn typing_without_diacritics_finds_a_vietnamese_title() {
    let mut fx = Fx::new();
    let page = "https://vi.wikipedia.org/wiki/%C4%90%C3%A0_N%E1%BA%B5ng";
    titled(&mut fx, page, "Đà Nẵng - Wikipedia");
    let tab = fx.go(page);
    fx.history();
    for (id, text) in [(1, "da nang"), (2, "DA NANG"), (3, "Đà Nẵng")] {
        let s = query(&mut fx, tab, id, text, true);
        let item = s
            .items
            .iter()
            .find(|i| i.url == page)
            .unwrap_or_else(|| panic!("{text}: {s:?}"));
        assert_eq!(item.kind, SuggestionKind::History);
        assert_eq!(item.title, "Đà Nẵng - Wikipedia");
        assert!(item.removable);
        // The search-for-input entry is offered too.
        assert!(s.items.iter().any(|i| i.kind == SuggestionKind::Search));
    }
}

#[test]
fn at_most_eight_history_suggestions_ranked_by_frecency() {
    let mut fx = Fx::new();
    for i in 0..12 {
        let u = format!("https://tin-tuc-{i}.example/");
        seed(&fx, &u, "Tin tức hôm nay", DAY * 30, Transition::Link);
    }
    // Visited often and recently.
    for d in 0..5 {
        seed(
            &fx,
            "https://tin-tuc-7.example/",
            "Tin tức hôm nay",
            DAY * d,
            Transition::Link,
        );
    }
    let tab = fx.active();
    let s = query(&mut fx, tab, 1, "tin tuc", true);
    let urls = history_urls(&s);
    assert_eq!(urls.len(), 8);
    assert_eq!(urls[0], "https://tin-tuc-7.example/");
    assert_eq!(s.items.len(), 9);
}

// covers: omnibox/history-suggestions#inline-autocomplete
#[test]
fn frequently_visited_site_is_inline_completed() {
    let mut fx = Fx::new();
    for d in 0..6 {
        seed(
            &fx,
            "https://vnexpress.net/",
            "VnExpress",
            DAY * d,
            Transition::Typed,
        );
    }
    let tab = fx.active();
    let s = query(&mut fx, tab, 1, "vnex", true);
    assert_eq!(s.inline_completion.as_deref(), Some("press.net"));
    // The completed page is the first suggestion, so Enter opens it.
    assert_eq!(s.items[0].url, "https://vnexpress.net/");
    assert_eq!(s.items[0].kind, SuggestionKind::History);
}

// covers: omnibox/history-suggestions#backspace-cancels-autocomplete
#[test]
fn removed_completion_is_not_reapplied_to_the_same_input() {
    let mut fx = Fx::new();
    for d in 0..6 {
        seed(
            &fx,
            "https://vnexpress.net/",
            "VnExpress",
            DAY * d,
            Transition::Typed,
        );
    }
    let tab = fx.active();
    assert!(
        query(&mut fx, tab, 1, "vnex", true)
            .inline_completion
            .is_some()
    );
    // Backspace removed the selected completion: the UI reports the same text without inline.
    let s = query(&mut fx, tab, 2, "vnex", false);
    assert_eq!(s.inline_completion, None);
    assert!(history_urls(&s).contains(&"https://vnexpress.net/"));
    // The same input is not completed again, even when inline completion is allowed.
    assert_eq!(query(&mut fx, tab, 3, "vnex", true).inline_completion, None);
    // Typing on completes again.
    assert_eq!(
        query(&mut fx, tab, 4, "vnexp", true)
            .inline_completion
            .as_deref(),
        Some("ress.net")
    );
}

// covers: omnibox/history-suggestions#suggestions-stay-local
#[test]
fn typing_makes_no_engine_requests() {
    let mut fx = Fx::new();
    seed(
        &fx,
        "https://vnexpress.net/",
        "VnExpress",
        DAY,
        Transition::Typed,
    );
    let tab = fx.active();
    fx.sim().take_calls();
    for (id, text) in ["v", "vn", "vne", "vnex", "mật khẩu bí mật"]
        .iter()
        .enumerate()
    {
        query(&mut fx, tab, id as u32 + 1, text, true);
    }
    // The engine (the only component that reaches the network) was not called at all.
    assert_eq!(fx.sim().take_calls(), vec![]);
}

#[test]
fn answers_to_superseded_queries_are_dropped() {
    let mut fx = Fx::new();
    seed(
        &fx,
        "https://vnexpress.net/",
        "VnExpress",
        DAY,
        Transition::Typed,
    );
    let tab = fx.active();
    send_query(&mut fx, tab, 1, "v", true);
    send_query(&mut fx, tab, 2, "vn", true);
    send_query(&mut fx, tab, 3, "vne", true);
    fx.wait_io();
    let answers = suggestions(&mut fx);
    assert_eq!(answers.len(), 1, "{answers:?}");
    assert_eq!(answers[0].query_id.0, 3);
    // Clearing the omnibox answers at once with nothing.
    let s = query(&mut fx, tab, 4, "", true);
    assert!(s.items.is_empty());
}

#[test]
fn a_tab_keeps_its_draft_and_queries_are_per_tab() {
    let mut fx = Fx::new();
    seed(
        &fx,
        "https://vnexpress.net/",
        "VnExpress",
        DAY,
        Transition::Typed,
    );
    let first = fx.active();
    let second = fx.new_tab(None);
    send_query(&mut fx, first, 1, "vne", true);
    send_query(&mut fx, second, 2, "vnex", true);
    fx.wait_io();
    let mut ids: Vec<u32> = suggestions(&mut fx).iter().map(|s| s.query_id.0).collect();
    ids.sort();
    assert_eq!(ids, vec![1, 2]);
    assert_eq!(fx.tab(first).omnibox_draft.as_deref(), Some("vne"));
}

// covers: browsing-history/delete-history#deleted-entry-not-suggested
#[test]
fn deleted_site_is_no_longer_suggested() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://example.com/", "Example Domain");
    titled(&mut fx, "https://example.com/about", "About");
    titled(&mut fx, "https://example.org/", "Example Org");
    fx.go("https://example.com/");
    fx.go("https://example.com/about");
    fx.go("https://example.org/");
    // Deleted from the history page while the visits are still buffered.
    let history = fx.new_tab(Some("vietbrowser://history/"));
    let key = fx.view_key(history);
    let r = fx.send(&key, "history.delete", json!({ "host": "example.com" }));
    assert!(r.ok, "{r:?}");
    let tab = fx.new_tab(None);
    let s = query(&mut fx, tab, 1, "exam", true);
    let urls = history_urls(&s);
    assert_eq!(urls, vec!["https://example.org/"]);
    assert!(s.items.iter().all(|i| !i.url.contains("example.com")));
}

#[test]
fn removing_a_suggestion_deletes_its_history() {
    let mut fx = Fx::new();
    titled(&mut fx, "https://vnexpress.net/", "VnExpress");
    let tab = fx.go("https://vnexpress.net/");
    fx.history();
    let s = query(&mut fx, tab, 1, "vnex", true);
    assert_eq!(history_urls(&s), vec!["https://vnexpress.net/"]);
    fx.ok(
        "omnibox.removeSuggestion",
        json!({ "url": "https://vnexpress.net/" }),
    );
    assert!(
        fx.payloads()
            .iter()
            .any(|e| matches!(e, Event::HistoryChanged(_)))
    );
    assert!(fx.stored_history().is_empty());
    let s = query(&mut fx, tab, 2, "vnex", true);
    assert!(history_urls(&s).is_empty());
}

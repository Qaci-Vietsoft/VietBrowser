//! The shared engine conformance suite (`vb_engine::conformance`) run on the simulated engine
//! (task 3.3). L2, simulated evidence only: passing here shows the simulator keeps the engine
//! contract the core is tested against; it says nothing about a real engine. Each real adapter
//! runs the same cases at L3 on its platform.
//!
//! One `#[test]` per case. Cases the simulator cannot model faithfully are `real-only`: they are
//! ignored here (reported as skipped) and their bodies refuse to run on the simulator, so they
//! can never be reported as passed at L2.

use std::time::Duration;
use vb_engine::conformance::{self, CASES, Harness, PageAction, Pumped, TestPage};
use vb_engine::{
    CertificateInfo, EngineEvent, EngineHost, EnvKind, HostId, KeyPress, MixedContent, NetError,
    Url, ViewId,
};
use vb_engine_sim::{SimEngine, SimPage, Stall};

struct SimHarness {
    engine: SimEngine,
    titled: Vec<&'static str>,
}

impl SimHarness {
    fn new() -> Self {
        SimHarness {
            engine: SimEngine::new(),
            titled: Vec::new(),
        }
    }

    fn serve(&mut self, url: &str, page: SimPage) -> Url {
        self.engine.serve(url, page);
        Url::parse(url).expect("test URL")
    }
}

impl Harness for SimHarness {
    type Engine = SimEngine;

    fn engine(&mut self) -> &mut SimEngine {
        &mut self.engine
    }

    fn host(&self) -> HostId {
        HostId(1)
    }

    fn url(&mut self, page: TestPage) -> Url {
        match page {
            TestPage::Titled(title) => {
                let i = match self.titled.iter().position(|t| *t == title) {
                    Some(i) => i,
                    None => {
                        self.titled.push(title);
                        self.titled.len() - 1
                    }
                };
                self.serve(
                    &format!("https://conformance.test/titled/{i}"),
                    SimPage::titled(title),
                )
            }
            TestPage::Untitled => {
                self.serve("https://conformance.test/untitled", SimPage::untitled())
            }
            // Not scripted: unscripted hosts do not resolve.
            TestPage::UnresolvableHost => Url::parse("http://nonexistent.invalid/").unwrap(),
            TestPage::RefusedConnection => self.serve(
                "http://127.0.0.1:9/",
                SimPage::failing(NetError::ConnectionRefused),
            ),
            TestPage::Slow => self.serve(
                "https://conformance.test/slow",
                SimPage::titled("slow").stalled(Stall::BeforeCommit),
            ),
            TestPage::BeforeUnload => self.serve(
                "https://conformance.test/before-unload",
                SimPage::titled("before unload").with_before_unload(),
            ),
            TestPage::CertificateError(kind) => self.serve(
                "https://untrusted.conformance.test/",
                SimPage::certificate_error(kind, None),
            ),
            TestPage::ValidHttps => self.serve(
                "https://valid.conformance.test/",
                SimPage::titled("valid").with_certificate(CertificateInfo {
                    subject: "CN=valid.conformance.test".into(),
                    issuer: "CN=Simulated CA".into(),
                    valid_from_ms: 0,
                    valid_to_ms: 1,
                    sha256_fingerprint: String::new(),
                }),
            ),
            TestPage::MixedContent => self.serve(
                "https://mixed.conformance.test/",
                SimPage::titled("mixed").with_mixed_content(MixedContent::Displayed),
            ),
            TestPage::SubresourceCertificateError => self.serve(
                "https://conformance.test/subresource-error",
                SimPage::titled("subresource error"),
            ),
            TestPage::EchoAcceptLanguage => self.serve(
                "https://conformance.test/echo-language",
                SimPage::titled("echo").echoing_accept_language(),
            ),
            // Every simulated page records the keys it receives.
            TestPage::KeyRecorder => {
                self.serve("https://conformance.test/keys", SimPage::titled("keys"))
            }
        }
    }

    fn pump_until(
        &mut self,
        _timeout: Duration,
        done: &mut dyn FnMut(&EngineEvent) -> bool,
    ) -> Pumped {
        // The simulator is synchronous: everything the engine will report is queued already.
        let events = self.engine.take_events();
        let mut satisfied = false;
        for e in &events {
            satisfied |= done(e);
        }
        Pumped { events, satisfied }
    }

    fn page_action(&mut self, view: ViewId, action: PageAction) -> Result<(), String> {
        let e = &mut self.engine;
        match action {
            PageAction::ClickLink { url, new_window } => {
                e.click_link(view, url.as_str(), new_window)
            }
            PageAction::OpenWindow { url, user_gesture } => {
                e.window_open(view, url.as_str(), user_gesture)
            }
            PageAction::RequestPermission(kind) => e.request_permission(view, kind),
            PageAction::Alert(m) => e.alert(view, &m),
            PageAction::Confirm(m) => e.confirm(view, &m),
            PageAction::Prompt {
                message,
                default_text,
            } => e.prompt(view, &message, &default_text),
            PageAction::SetTitle(t) => e.set_title(view, &t),
            PageAction::PushState(path) => {
                let current = e
                    .view(view)
                    .and_then(|v| v.url().cloned())
                    .ok_or("no document")?;
                let target = current.join(&path).map_err(|e| e.to_string())?;
                e.same_document(view, target.as_str());
            }
            PageAction::PostMessageToOpener(m) => e.post_message_to_opener(view, &m),
            PageAction::NavigateTo { uri, user_gesture } => {
                e.script_navigate(view, &uri, user_gesture)
            }
            PageAction::BusyLoop => e.hang(view),
        }
        Ok(())
    }

    fn page_state(&mut self, view: ViewId, key: &str) -> Option<String> {
        self.engine.page_state(view, key)
    }

    fn crash_renderer(&mut self, view: ViewId) -> Result<(), String> {
        self.engine.crash(view);
        Ok(())
    }

    fn fail_environment(&mut self, env: EnvKind) -> Result<(), String> {
        self.engine.fail_environment(env);
        Ok(())
    }

    fn has_focus(&mut self, view: ViewId) -> bool {
        self.engine.view(view).is_some_and(|v| v.focused)
    }

    fn press_key(&mut self, view: ViewId, key: KeyPress) -> Result<(), String> {
        self.engine.press_key(view, key);
        Ok(())
    }
}

fn run(name: &str) {
    let info = CASES
        .iter()
        .find(|c| c.name == name)
        .unwrap_or_else(|| panic!("no conformance case {name}"));
    assert!(
        info.real_only.is_none(),
        "{name} is real-only and must not run on the simulator"
    );
    let mut h = SimHarness::new();
    if let Err(f) = conformance::run(name, &mut h) {
        panic!("{name}: {f}");
    }
    assert!(
        h.engine.violations().is_empty(),
        "{name}: contract violations by the suite: {:?}",
        h.engine.violations()
    );
}

/// The body of a real-only case on the simulator: it refuses to run, so that running ignored
/// tests can never report the case as passed at L2.
fn real_only(name: &str) {
    let info = CASES.iter().find(|c| c.name == name).expect("known case");
    panic!(
        "{name} is real-only ({}); run it against a real adapter",
        info.real_only.unwrap_or("no reason recorded")
    );
}

/// Every case of the suite has exactly one test below, and real-only cases are the ignored ones.
const TESTS: &[(&str, bool)] = &[
    ("views_have_distinct_ids_and_close_silently", false),
    (
        "navigation_waits_for_decision_then_commits_and_completes",
        false,
    ),
    ("cancelled_navigation_commits_nothing", false),
    ("unresolvable_host_fails_with_name_not_resolved", false),
    ("refused_connection_fails_with_connection_refused", false),
    ("title_is_reported_and_follows_the_page", false),
    ("untitled_page_reports_no_title", false),
    ("history_availability_follows_navigation", false),
    ("same_document_navigation_commits_without_start", false),
    ("stop_cancels_the_current_navigation", false),
    ("no_events_after_close_view", false),
    (
        "new_window_with_gesture_opens_related_view_after_deferral",
        false,
    ),
    ("new_window_can_be_denied", false),
    ("opener_receives_message_from_popup", true),
    (
        "permission_request_waits_and_is_denied_with_standard_result",
        false,
    ),
    ("script_dialog_waits_for_the_answer", false),
    ("before_unload_confirmation_gates_close", false),
    ("close_without_handler_is_approved", false),
    ("external_scheme_is_reported_not_loaded", false),
    ("certificate_error_blocks_until_host_allowed", false),
    ("valid_https_reports_certificate_details", true),
    ("mixed_content_is_reported", true),
    ("subresource_certificate_error_does_not_fail_the_page", true),
    ("renderer_crash_is_reported_and_navigation_recovers", false),
    ("terminated_renderer_is_not_reported", false),
    ("unresponsive_renderer_is_reported", true),
    ("environment_failure_is_reported_and_recreated", false),
    ("content_languages_reach_requests", false),
    ("focus_view_moves_keyboard_focus_into_a_visible_view", false),
    (
        "reserved_shortcut_is_reported_and_not_delivered_to_the_page",
        true,
    ),
];

#[test]
fn every_case_has_one_test_and_real_only_cases_are_skipped() {
    let names: Vec<(&str, bool)> = CASES
        .iter()
        .map(|c| (c.name, c.real_only.is_some()))
        .collect();
    assert_eq!(names, TESTS);
    assert!(
        CASES.iter().any(|c| c.real_only.is_some()),
        "the suite declares real-only cases"
    );
}

#[test]
fn views_have_distinct_ids_and_close_silently() {
    run("views_have_distinct_ids_and_close_silently");
}

#[test]
fn navigation_waits_for_decision_then_commits_and_completes() {
    run("navigation_waits_for_decision_then_commits_and_completes");
}

#[test]
fn cancelled_navigation_commits_nothing() {
    run("cancelled_navigation_commits_nothing");
}

#[test]
fn unresolvable_host_fails_with_name_not_resolved() {
    run("unresolvable_host_fails_with_name_not_resolved");
}

#[test]
fn refused_connection_fails_with_connection_refused() {
    run("refused_connection_fails_with_connection_refused");
}

#[test]
fn title_is_reported_and_follows_the_page() {
    run("title_is_reported_and_follows_the_page");
}

#[test]
fn untitled_page_reports_no_title() {
    run("untitled_page_reports_no_title");
}

#[test]
fn history_availability_follows_navigation() {
    run("history_availability_follows_navigation");
}

#[test]
fn same_document_navigation_commits_without_start() {
    run("same_document_navigation_commits_without_start");
}

#[test]
fn stop_cancels_the_current_navigation() {
    run("stop_cancels_the_current_navigation");
}

#[test]
fn no_events_after_close_view() {
    run("no_events_after_close_view");
}

#[test]
fn new_window_with_gesture_opens_related_view_after_deferral() {
    run("new_window_with_gesture_opens_related_view_after_deferral");
}

#[test]
fn new_window_can_be_denied() {
    run("new_window_can_be_denied");
}

#[test]
#[ignore = "real-only: message passing between related views needs real script execution"]
fn opener_receives_message_from_popup() {
    real_only("opener_receives_message_from_popup");
}

#[test]
fn permission_request_waits_and_is_denied_with_standard_result() {
    run("permission_request_waits_and_is_denied_with_standard_result");
}

#[test]
fn script_dialog_waits_for_the_answer() {
    run("script_dialog_waits_for_the_answer");
}

#[test]
fn before_unload_confirmation_gates_close() {
    run("before_unload_confirmation_gates_close");
}

#[test]
fn close_without_handler_is_approved() {
    run("close_without_handler_is_approved");
}

#[test]
fn external_scheme_is_reported_not_loaded() {
    run("external_scheme_is_reported_not_loaded");
}

#[test]
fn certificate_error_blocks_until_host_allowed() {
    run("certificate_error_blocks_until_host_allowed");
}

#[test]
#[ignore = "real-only: needs a real TLS server certificate"]
fn valid_https_reports_certificate_details() {
    real_only("valid_https_reports_certificate_details");
}

#[test]
#[ignore = "real-only: needs real mixed-content detection in the engine"]
fn mixed_content_is_reported() {
    real_only("mixed_content_is_reported");
}

#[test]
#[ignore = "real-only: needs a real TLS server for the subresource"]
fn subresource_certificate_error_does_not_fail_the_page() {
    real_only("subresource_certificate_error_does_not_fail_the_page");
}

#[test]
fn renderer_crash_is_reported_and_navigation_recovers() {
    run("renderer_crash_is_reported_and_navigation_recovers");
}

#[test]
fn terminated_renderer_is_not_reported() {
    run("terminated_renderer_is_not_reported");
}

#[test]
#[ignore = "real-only: detecting a hung renderer needs a real endless script loop"]
fn unresponsive_renderer_is_reported() {
    real_only("unresponsive_renderer_is_reported");
}

#[test]
fn environment_failure_is_reported_and_recreated() {
    run("environment_failure_is_reported_and_recreated");
}

#[test]
fn content_languages_reach_requests() {
    run("content_languages_reach_requests");
}

#[test]
fn focus_view_moves_keyboard_focus_into_a_visible_view() {
    run("focus_view_moves_keyboard_focus_into_a_visible_view");
}

#[test]
#[ignore = "real-only: taking a key before the page's own handlers needs real native key dispatch"]
fn reserved_shortcut_is_reported_and_not_delivered_to_the_page() {
    real_only("reserved_shortcut_is_reported_and_not_delivered_to_the_page");
}

/// The harness itself: a case that fails reports a failure instead of passing.
#[test]
fn a_failing_engine_fails_the_suite() {
    // Offline, pages that should load fail: the navigation case must report it.
    let mut h = SimHarness::new();
    h.engine.set_online(false);
    let r = conformance::run(
        "navigation_waits_for_decision_then_commits_and_completes",
        &mut h,
    );
    assert!(r.is_err(), "{r:?}");
    let mut h = SimHarness::new();
    assert!(conformance::run("no_such_case", &mut h).is_err());
    assert!(h.engine.live_views().is_empty());
}

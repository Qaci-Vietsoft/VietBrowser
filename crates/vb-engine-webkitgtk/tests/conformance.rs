//! The shared engine conformance suite (`vb_engine::conformance`) on the real WebKitGTK adapter
//! (task 5.3, L3-linux): one `#[test]` per case, each in its own child process with a fresh
//! profile, the local test servers and a shell-like GTK window (see `support`). Every case runs
//! here, the real-only ones included; none is skipped.

#![cfg(feature = "real-engine")]

mod support;

use support::child::{self, ChildOpts};
use support::harness::GtkHarness;
use vb_engine::conformance::{self, CASES};

fn run(name: &'static str) {
    child::run(name, ChildOpts::default(), || {
        let mut h = GtkHarness::new();
        let started = std::time::Instant::now();
        let result = conformance::run(name, &mut h);
        child::report(format!(
            "conformance {name}: {} in {} ms",
            if result.is_ok() { "pass" } else { "FAIL" },
            started.elapsed().as_millis()
        ));
        if let Err(e) = result {
            panic!("conformance case {name} failed: {e}");
        }
    });
}

/// Every case of the suite, in order; each has exactly one test below.
const TESTS: &[&str] = &[
    "views_have_distinct_ids_and_close_silently",
    "navigation_waits_for_decision_then_commits_and_completes",
    "cancelled_navigation_commits_nothing",
    "unresolvable_host_fails_with_name_not_resolved",
    "refused_connection_fails_with_connection_refused",
    "title_is_reported_and_follows_the_page",
    "untitled_page_reports_no_title",
    "history_availability_follows_navigation",
    "same_document_navigation_commits_without_start",
    "stop_cancels_the_current_navigation",
    "no_events_after_close_view",
    "new_window_with_gesture_opens_related_view_after_deferral",
    "new_window_can_be_denied",
    "opener_receives_message_from_popup",
    "permission_request_waits_and_is_denied_with_standard_result",
    "script_dialog_waits_for_the_answer",
    "before_unload_confirmation_gates_close",
    "close_without_handler_is_approved",
    "external_scheme_is_reported_not_loaded",
    "certificate_error_blocks_until_host_allowed",
    "valid_https_reports_certificate_details",
    "mixed_content_is_reported",
    "subresource_certificate_error_does_not_fail_the_page",
    "renderer_crash_is_reported_and_navigation_recovers",
    "terminated_renderer_is_not_reported",
    "unresponsive_renderer_is_reported",
    "environment_failure_is_reported_and_recreated",
    "content_languages_reach_requests",
    "focus_view_moves_keyboard_focus_into_a_visible_view",
    "reserved_shortcut_is_reported_and_not_delivered_to_the_page",
];

#[test]
fn every_case_has_one_test() {
    let names: Vec<&str> = CASES.iter().map(|c| c.name).collect();
    assert_eq!(names, TESTS);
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
fn opener_receives_message_from_popup() {
    run("opener_receives_message_from_popup");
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
fn valid_https_reports_certificate_details() {
    run("valid_https_reports_certificate_details");
}

#[test]
fn mixed_content_is_reported() {
    run("mixed_content_is_reported");
}

#[test]
fn subresource_certificate_error_does_not_fail_the_page() {
    run("subresource_certificate_error_does_not_fail_the_page");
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
fn unresponsive_renderer_is_reported() {
    run("unresponsive_renderer_is_reported");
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
fn reserved_shortcut_is_reported_and_not_delivered_to_the_page() {
    run("reserved_shortcut_is_reported_and_not_delivered_to_the_page");
}

//! The shared engine conformance suite (design D4; engine-host/platform-engine-adapters).
//!
//! One set of cases checks that an [`EngineHost`] keeps the contract the core relies on: view
//! lifecycle, navigation events and decisions, failures, titles, history availability, new windows
//! with opener, permission denial, dialogs and before-unload, external schemes, certificate errors,
//! renderer and environment failures, content languages, keyboard focus and reserved shortcuts,
//! and that nothing is reported for a view after it is closed.
//!
//! Each case is a function generic over a [`Harness`], so the same cases run against the
//! simulated engine (L2, `crates/vb-engine-sim/tests/conformance.rs`) and against each real
//! adapter on its platform (L3). The harness owns the engine, serves the [`TestPage`]s, performs
//! [`PageAction`]s inside pages, and runs the engine's event loop in [`Harness::pump_until`]
//! (a real adapter iterates the GTK main loop there; the simulator just drains its queue).
//!
//! Cases the simulator cannot model faithfully are listed in [`CASES`] with a `real_only` reason.
//! A test runner must report them as skipped on the simulator (for example `#[ignore =
//! "real-only: ..."]`), never as passed. On a real adapter every case must pass; a case that
//! cannot pass is a failure with a recorded engine limitation (engine-host spec).

use crate::{
    CertErrorKind, CreateView, DialogResponse, EngineEvent, EngineHost, EnvKind, Frame, HostId,
    Key, KeyPress, MixedContent, NavCause, NavDecision, NavId, NavOutcome, NetError,
    NewWindowResponse, PermissionDecision, PermissionKind, RendererFailure, Shortcut, Url, ViewId,
};
use std::time::Duration;

/// How long a case waits for an expected event.
pub const TIMEOUT: Duration = Duration::from_secs(10);
/// How long a case waits to see that an event does *not* come.
pub const QUIET: Duration = Duration::from_millis(500);

/// Pages a harness serves to the cases. Each variant must map to a stable URL; different titles
/// give different URLs.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum TestPage {
    /// An HTML page whose `<title>` is the given text.
    Titled(&'static str),
    /// An HTML page without a title element.
    Untitled,
    /// A URL whose host does not resolve (for example under `.invalid`).
    UnresolvableHost,
    /// A URL whose server refuses the connection (a closed local port).
    RefusedConnection,
    /// A page whose response does not finish until the navigation is stopped.
    Slow,
    /// A page with a before-unload handler that asks for confirmation. The harness gives the page
    /// the user activation engines require before they show the confirmation.
    BeforeUnload,
    /// An HTTPS page whose certificate fails with the given error (no HSTS policy).
    CertificateError(CertErrorKind),
    /// An HTTPS page with a valid certificate.
    ValidHttps,
    /// An HTTPS page that displays an image over plain HTTP.
    MixedContent,
    /// An HTTPS page that includes, as a subresource, an image from a host whose certificate is
    /// invalid.
    SubresourceCertificateError,
    /// A page that records the `Accept-Language` header it was requested with as the page state
    /// [`STATE_ACCEPT_LANGUAGE`].
    EchoAcceptLanguage,
    /// A page that handles every key: its `keydown` handler cancels the event
    /// (`preventDefault`) and appends `KeyboardEvent.key` to the page state [`STATE_KEYS`]
    /// (comma-separated).
    KeyRecorder,
}

/// Something a page does, performed by the harness inside the page (test pages and the `e2e`
/// build only).
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum PageAction {
    /// The user clicks a link to `url`, with a new-window target when `new_window` is set.
    ClickLink {
        /// The link target.
        url: Url,
        /// `target="_blank"`.
        new_window: bool,
    },
    /// Script calls `window.open(url)`, inside a click handler when `user_gesture` is set. The
    /// page records [`STATE_POPUP`]: `opened` or `blocked`.
    OpenWindow {
        /// The URL.
        url: Url,
        /// Whether a user gesture is active.
        user_gesture: bool,
    },
    /// Script requests a permission; the page records the result as [`state_permission`].
    RequestPermission(PermissionKind),
    /// Script calls `alert(message)`.
    Alert(String),
    /// Script calls `confirm(message)`; the page records [`STATE_DIALOG_RESULT`] (`true`/`false`).
    Confirm(String),
    /// Script calls `prompt(message, default_text)`; the page records [`STATE_DIALOG_RESULT`]
    /// (the text, or `null`).
    Prompt {
        /// The message.
        message: String,
        /// The default text.
        default_text: String,
    },
    /// Script sets `document.title`.
    SetTitle(String),
    /// Script calls `history.pushState` with this path (same document).
    PushState(String),
    /// A popup posts a message to its opener; the opener records it as [`STATE_MESSAGE`].
    PostMessageToOpener(String),
    /// Script sets `location.href` (inside a click handler when `user_gesture` is set).
    NavigateTo {
        /// The target, any scheme.
        uri: String,
        /// Whether a user gesture is active.
        user_gesture: bool,
    },
    /// Script loops forever.
    BusyLoop,
}

/// Page state key: `opened` or `blocked` after [`PageAction::OpenWindow`].
pub const STATE_POPUP: &str = "popup";
/// Page state key: the result of the last confirm or prompt dialog.
pub const STATE_DIALOG_RESULT: &str = "dialog.result";
/// Page state key: the last message received from a popup.
pub const STATE_MESSAGE: &str = "message";
/// Page state key: the `Accept-Language` header of the page's request.
pub const STATE_ACCEPT_LANGUAGE: &str = "acceptLanguage";
/// Page state key: the keys the page received, comma-separated ([`TestPage::KeyRecorder`]).
pub const STATE_KEYS: &str = "keys";

/// Page state key for the result of a permission request (`denied`, `granted` or `prompt`).
pub fn state_permission(kind: PermissionKind) -> String {
    format!("permission.{kind:?}").to_ascii_lowercase()
}

/// What [`Harness::pump_until`] saw.
#[derive(Debug, Clone, PartialEq)]
pub struct Pumped {
    /// Every event drained, in order (including any after the one that satisfied the predicate).
    pub events: Vec<EngineEvent>,
    /// Whether some event satisfied the predicate before the timeout.
    pub satisfied: bool,
}

/// Drives one engine adapter for the cases.
pub trait Harness {
    /// The adapter.
    type Engine: EngineHost;

    /// The engine under test.
    fn engine(&mut self) -> &mut Self::Engine;

    /// The host window views are created in.
    fn host(&self) -> HostId;

    /// The URL of a test page.
    fn url(&mut self, page: TestPage) -> Url;

    /// Runs the engine until an event satisfies `done` or `timeout` passes, and returns every
    /// event drained with [`EngineHost::take_events`] meanwhile. A deterministic engine that has
    /// nothing more queued may return at once.
    fn pump_until(
        &mut self,
        timeout: Duration,
        done: &mut dyn FnMut(&EngineEvent) -> bool,
    ) -> Pumped;

    /// Performs an action inside the page of `view`.
    fn page_action(&mut self, view: ViewId, action: PageAction) -> Result<(), String>;

    /// Reads a value the test page recorded (see the `STATE_*` keys); `None` when unset.
    fn page_state(&mut self, view: ViewId, key: &str) -> Option<String>;

    /// Makes the renderer of `view` crash (for example by killing its process).
    fn crash_renderer(&mut self, view: ViewId) -> Result<(), String>;

    /// Makes a shared process of `env` fail.
    fn fail_environment(&mut self, env: EnvKind) -> Result<(), String>;

    /// Whether `view` is the keyboard focus of its window.
    fn has_focus(&mut self, view: ViewId) -> bool;

    /// Presses a key in the window of `view` as the user would (a native key event, not a DOM
    /// event), while `view` has keyboard focus.
    fn press_key(&mut self, view: ViewId, key: KeyPress) -> Result<(), String>;
}

/// Why a case failed.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Failure(pub String);

impl std::fmt::Display for Failure {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str(&self.0)
    }
}

/// The result of one case.
pub type CaseResult = Result<(), Failure>;

/// A case of the suite.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct CaseInfo {
    /// The case function's name.
    pub name: &'static str,
    /// Why the simulator cannot run it faithfully; such cases are skipped there, never passed.
    pub real_only: Option<&'static str>,
}

const fn case(name: &'static str) -> CaseInfo {
    CaseInfo {
        name,
        real_only: None,
    }
}

const fn real_only(name: &'static str, reason: &'static str) -> CaseInfo {
    CaseInfo {
        name,
        real_only: Some(reason),
    }
}

/// Every case, in suite order.
pub const CASES: &[CaseInfo] = &[
    case("views_have_distinct_ids_and_close_silently"),
    case("navigation_waits_for_decision_then_commits_and_completes"),
    case("cancelled_navigation_commits_nothing"),
    case("unresolvable_host_fails_with_name_not_resolved"),
    case("refused_connection_fails_with_connection_refused"),
    case("title_is_reported_and_follows_the_page"),
    case("untitled_page_reports_no_title"),
    case("history_availability_follows_navigation"),
    case("same_document_navigation_commits_without_start"),
    case("stop_cancels_the_current_navigation"),
    case("no_events_after_close_view"),
    case("new_window_with_gesture_opens_related_view_after_deferral"),
    case("new_window_can_be_denied"),
    real_only(
        "opener_receives_message_from_popup",
        "message passing between related views needs real script execution",
    ),
    case("permission_request_waits_and_is_denied_with_standard_result"),
    case("script_dialog_waits_for_the_answer"),
    case("before_unload_confirmation_gates_close"),
    case("close_without_handler_is_approved"),
    case("external_scheme_is_reported_not_loaded"),
    case("certificate_error_blocks_until_host_allowed"),
    real_only(
        "valid_https_reports_certificate_details",
        "needs a real TLS server certificate",
    ),
    real_only(
        "mixed_content_is_reported",
        "needs real mixed-content detection in the engine",
    ),
    real_only(
        "subresource_certificate_error_does_not_fail_the_page",
        "needs a real TLS server for the subresource",
    ),
    case("renderer_crash_is_reported_and_navigation_recovers"),
    case("terminated_renderer_is_not_reported"),
    real_only(
        "unresponsive_renderer_is_reported",
        "detecting a hung renderer needs a real endless script loop",
    ),
    case("environment_failure_is_reported_and_recreated"),
    case("content_languages_reach_requests"),
    case("focus_view_moves_keyboard_focus_into_a_visible_view"),
    real_only(
        "reserved_shortcut_is_reported_and_not_delivered_to_the_page",
        "taking a key before the page's own handlers needs real native key dispatch",
    ),
];

/// Runs the case called `name`.
pub fn run<H: Harness>(name: &str, h: &mut H) -> CaseResult {
    match name {
        "views_have_distinct_ids_and_close_silently" => {
            views_have_distinct_ids_and_close_silently(h)
        }
        "navigation_waits_for_decision_then_commits_and_completes" => {
            navigation_waits_for_decision_then_commits_and_completes(h)
        }
        "cancelled_navigation_commits_nothing" => cancelled_navigation_commits_nothing(h),
        "unresolvable_host_fails_with_name_not_resolved" => {
            unresolvable_host_fails_with_name_not_resolved(h)
        }
        "refused_connection_fails_with_connection_refused" => {
            refused_connection_fails_with_connection_refused(h)
        }
        "title_is_reported_and_follows_the_page" => title_is_reported_and_follows_the_page(h),
        "untitled_page_reports_no_title" => untitled_page_reports_no_title(h),
        "history_availability_follows_navigation" => history_availability_follows_navigation(h),
        "same_document_navigation_commits_without_start" => {
            same_document_navigation_commits_without_start(h)
        }
        "stop_cancels_the_current_navigation" => stop_cancels_the_current_navigation(h),
        "no_events_after_close_view" => no_events_after_close_view(h),
        "new_window_with_gesture_opens_related_view_after_deferral" => {
            new_window_with_gesture_opens_related_view_after_deferral(h)
        }
        "new_window_can_be_denied" => new_window_can_be_denied(h),
        "opener_receives_message_from_popup" => opener_receives_message_from_popup(h),
        "permission_request_waits_and_is_denied_with_standard_result" => {
            permission_request_waits_and_is_denied_with_standard_result(h)
        }
        "script_dialog_waits_for_the_answer" => script_dialog_waits_for_the_answer(h),
        "before_unload_confirmation_gates_close" => before_unload_confirmation_gates_close(h),
        "close_without_handler_is_approved" => close_without_handler_is_approved(h),
        "external_scheme_is_reported_not_loaded" => external_scheme_is_reported_not_loaded(h),
        "certificate_error_blocks_until_host_allowed" => {
            certificate_error_blocks_until_host_allowed(h)
        }
        "valid_https_reports_certificate_details" => valid_https_reports_certificate_details(h),
        "mixed_content_is_reported" => mixed_content_is_reported(h),
        "subresource_certificate_error_does_not_fail_the_page" => {
            subresource_certificate_error_does_not_fail_the_page(h)
        }
        "renderer_crash_is_reported_and_navigation_recovers" => {
            renderer_crash_is_reported_and_navigation_recovers(h)
        }
        "terminated_renderer_is_not_reported" => terminated_renderer_is_not_reported(h),
        "unresponsive_renderer_is_reported" => unresponsive_renderer_is_reported(h),
        "environment_failure_is_reported_and_recreated" => {
            environment_failure_is_reported_and_recreated(h)
        }
        "content_languages_reach_requests" => content_languages_reach_requests(h),
        "focus_view_moves_keyboard_focus_into_a_visible_view" => {
            focus_view_moves_keyboard_focus_into_a_visible_view(h)
        }
        "reserved_shortcut_is_reported_and_not_delivered_to_the_page" => {
            reserved_shortcut_is_reported_and_not_delivered_to_the_page(h)
        }
        other => Err(Failure(format!("unknown conformance case {other:?}"))),
    }
}

// ---------------------------------------------------------------------------------------------
// Helpers

fn fail<T>(message: impl Into<String>) -> Result<T, Failure> {
    Err(Failure(message.into()))
}

fn check(condition: bool, message: impl Into<String>) -> CaseResult {
    if condition { Ok(()) } else { fail(message) }
}

fn content_view<H: Harness>(h: &mut H) -> Result<ViewId, Failure> {
    let host = h.host();
    let view = h
        .engine()
        .create_view(CreateView {
            env: EnvKind::Content,
            host,
            popup_for: None,
        })
        .or_else(|e| fail(format!("create_view failed: {e}")))?;
    h.engine().set_visible(view, true);
    Ok(view)
}

fn is_start_of(e: &EngineEvent, view: ViewId) -> bool {
    matches!(e, EngineEvent::NavigationStarting { view: v, .. } if *v == view)
}

fn is_completion_of(e: &EngineEvent, view: ViewId) -> bool {
    matches!(e, EngineEvent::NavigationCompleted { view: v, .. } if *v == view)
}

/// Pumps until `done` holds, allowing every navigation that starts meanwhile (in any view).
fn pump_allowing<H: Harness>(
    h: &mut H,
    what: &str,
    done: &dyn Fn(&EngineEvent) -> bool,
) -> Result<Vec<EngineEvent>, Failure> {
    let mut all = Vec::new();
    loop {
        let pumped = h.pump_until(TIMEOUT, &mut |e| {
            matches!(e, EngineEvent::NavigationStarting { .. }) || done(e)
        });
        let mut finished = false;
        for e in pumped.events {
            if let EngineEvent::NavigationStarting { view, nav, .. } = &e {
                h.engine()
                    .decide_navigation(*view, *nav, NavDecision::Allow);
            }
            finished |= done(&e);
            all.push(e);
        }
        if finished {
            return Ok(all);
        }
        if !pumped.satisfied {
            return fail(format!("timed out waiting for {what}; saw {all:?}"));
        }
    }
}

/// Pumps until `done` holds, without answering anything.
fn pump_for<H: Harness>(
    h: &mut H,
    what: &str,
    done: &dyn Fn(&EngineEvent) -> bool,
) -> Result<Vec<EngineEvent>, Failure> {
    let pumped = h.pump_until(TIMEOUT, &mut |e| done(e));
    if pumped.satisfied {
        Ok(pumped.events)
    } else {
        fail(format!(
            "timed out waiting for {what}; saw {:?}",
            pumped.events
        ))
    }
}

/// Pumps for [`QUIET`] and fails if an event satisfies `unwanted`.
fn expect_quiet<H: Harness>(
    h: &mut H,
    what: &str,
    unwanted: &dyn Fn(&EngineEvent) -> bool,
) -> Result<Vec<EngineEvent>, Failure> {
    let pumped = h.pump_until(QUIET, &mut |e| unwanted(e));
    if pumped.satisfied {
        fail(format!("unexpected {what}: {:?}", pumped.events))
    } else {
        Ok(pumped.events)
    }
}

/// Navigates `view` to `url`, allows the navigation, and waits for its completion.
fn load<H: Harness>(h: &mut H, view: ViewId, url: &Url) -> Result<Vec<EngineEvent>, Failure> {
    h.engine()
        .navigate(view, url)
        .or_else(|e| fail(format!("navigate failed: {e}")))?;
    pump_allowing(h, "navigation completion", &|e| is_completion_of(e, view))
}

fn outcome_of(events: &[EngineEvent], view: ViewId) -> Option<NavOutcome> {
    events.iter().rev().find_map(|e| match e {
        EngineEvent::NavigationCompleted {
            view: v, outcome, ..
        } if *v == view => Some(*outcome),
        _ => None,
    })
}

fn load_ok<H: Harness>(h: &mut H, view: ViewId, url: &Url) -> Result<Vec<EngineEvent>, Failure> {
    let events = load(h, view, url)?;
    match outcome_of(&events, view) {
        Some(NavOutcome::Succeeded) => Ok(events),
        other => fail(format!("loading {url} ended with {other:?}")),
    }
}

fn committed(events: &[EngineEvent], view: ViewId) -> Vec<(NavId, Url, bool)> {
    events
        .iter()
        .filter_map(|e| match e {
            EngineEvent::NavigationCommitted {
                view: v,
                nav,
                url,
                frame: Frame::Main,
                is_same_document,
            } if *v == view => Some((*nav, url.clone(), *is_same_document)),
            _ => None,
        })
        .collect()
}

fn last_history(events: &[EngineEvent], view: ViewId) -> Option<(bool, bool)> {
    events.iter().rev().find_map(|e| match e {
        EngineEvent::HistoryAvailability {
            view: v,
            can_back,
            can_forward,
        } if *v == view => Some((*can_back, *can_forward)),
        _ => None,
    })
}

fn page_action<H: Harness>(h: &mut H, view: ViewId, action: PageAction) -> CaseResult {
    h.page_action(view, action.clone())
        .or_else(|e| fail(format!("page action {action:?} failed: {e}")))
}

// ---------------------------------------------------------------------------------------------
// Cases

/// Views get distinct ids; closing one reports nothing for it afterwards.
pub fn views_have_distinct_ids_and_close_silently<H: Harness>(h: &mut H) -> CaseResult {
    let a = content_view(h)?;
    let b = content_view(h)?;
    check(a != b, "two views got the same id")?;
    let url = h.url(TestPage::Titled("lifecycle"));
    load_ok(h, a, &url)?;
    h.engine().close_view(a);
    expect_quiet(h, "event for a closed view", &|e| e.view() == Some(a))?;
    // The other view still works.
    load_ok(h, b, &url)?;
    h.engine().close_view(b);
    Ok(())
}

/// A navigation is reported, waits for the core's decision, then commits and completes in order.
pub fn navigation_waits_for_decision_then_commits_and_completes<H: Harness>(
    h: &mut H,
) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Titled("one"));
    h.engine()
        .navigate(view, &url)
        .or_else(|e| fail(format!("navigate failed: {e}")))?;
    let events = pump_for(h, "NavigationStarting", &|e| is_start_of(e, view))?;
    let Some(EngineEvent::NavigationStarting {
        nav,
        url: started,
        frame,
        cause,
        is_redirect,
        ..
    }) = events.iter().find(|e| is_start_of(e, view)).cloned()
    else {
        return fail("no NavigationStarting");
    };
    check(started == url, format!("started {started}, expected {url}"))?;
    check(frame == Frame::Main, "browser navigation not in main frame")?;
    check(cause == NavCause::Browser, format!("cause {cause:?}"))?;
    check(!is_redirect, "first start marked as redirect")?;
    // Nothing commits before the decision.
    expect_quiet(
        h,
        "commit before the decision",
        &|e| matches!(e, EngineEvent::NavigationCommitted { view: v, .. } if *v == view),
    )?;
    h.engine().decide_navigation(view, nav, NavDecision::Allow);
    let events = pump_allowing(h, "completion", &|e| is_completion_of(e, view))?;
    let commits = committed(&events, view);
    check(
        commits.len() == 1 && commits[0].0 == nav && commits[0].1 == url && !commits[0].2,
        format!("expected one commit of {url} for {nav}, got {commits:?}"),
    )?;
    let commit_at = events
        .iter()
        .position(|e| matches!(e, EngineEvent::NavigationCommitted { .. }));
    let complete_at = events.iter().position(|e| is_completion_of(e, view));
    check(commit_at < complete_at, "completion before commit")?;
    check(
        matches!(
            events.get(complete_at.unwrap_or(0)),
            Some(EngineEvent::NavigationCompleted { nav: n, outcome: NavOutcome::Succeeded, .. }) if *n == nav
        ),
        "completion does not name the navigation or did not succeed",
    )
}

/// A cancelled navigation completes as cancelled and commits nothing.
pub fn cancelled_navigation_commits_nothing<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let one = h.url(TestPage::Titled("one"));
    let two = h.url(TestPage::Titled("two"));
    load_ok(h, view, &one)?;
    h.engine()
        .navigate(view, &two)
        .or_else(|e| fail(format!("navigate failed: {e}")))?;
    let events = pump_for(h, "NavigationStarting", &|e| is_start_of(e, view))?;
    let Some(EngineEvent::NavigationStarting { nav, .. }) =
        events.iter().find(|e| is_start_of(e, view)).cloned()
    else {
        return fail("no NavigationStarting");
    };
    h.engine().decide_navigation(view, nav, NavDecision::Cancel);
    let events = pump_for(h, "completion", &|e| is_completion_of(e, view))?;
    check(
        committed(&events, view).is_empty(),
        "a cancelled navigation committed",
    )?;
    check(
        outcome_of(&events, view) == Some(NavOutcome::Cancelled),
        format!("outcome {:?}", outcome_of(&events, view)),
    )
}

fn expect_failure<H: Harness>(h: &mut H, page: TestPage, want: NetError) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(page);
    let events = load(h, view, &url)?;
    check(
        committed(&events, view).is_empty(),
        "a failed navigation committed",
    )?;
    check(
        outcome_of(&events, view) == Some(NavOutcome::Failed(want)),
        format!(
            "expected Failed({want:?}), got {:?}",
            outcome_of(&events, view)
        ),
    )
}

/// A host that does not resolve fails with [`NetError::NameNotResolved`].
pub fn unresolvable_host_fails_with_name_not_resolved<H: Harness>(h: &mut H) -> CaseResult {
    expect_failure(h, TestPage::UnresolvableHost, NetError::NameNotResolved)
}

/// A refused connection fails with [`NetError::ConnectionRefused`].
pub fn refused_connection_fails_with_connection_refused<H: Harness>(h: &mut H) -> CaseResult {
    expect_failure(h, TestPage::RefusedConnection, NetError::ConnectionRefused)
}

/// The document title is reported for the view and follows script changes.
pub fn title_is_reported_and_follows_the_page<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Titled("Trang chủ"));
    let mut events = load_ok(h, view, &url)?;
    let has_title = |events: &[EngineEvent], t: &str| {
        events.iter().any(
            |e| matches!(e, EngineEvent::TitleChanged { view: v, title } if *v == view && title == t),
        )
    };
    if !has_title(&events, "Trang chủ") {
        events = pump_for(
            h,
            "TitleChanged",
            &|e| matches!(e, EngineEvent::TitleChanged { view: v, title } if *v == view && title == "Trang chủ"),
        )?;
    }
    check(has_title(&events, "Trang chủ"), "title not reported")?;
    page_action(h, view, PageAction::SetTitle("Mới".into()))?;
    pump_for(
        h,
        "changed title",
        &|e| matches!(e, EngineEvent::TitleChanged { view: v, title } if *v == view && title == "Mới"),
    )?;
    Ok(())
}

/// A page without a title element never reports a non-empty title.
pub fn untitled_page_reports_no_title<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Untitled);
    let events = load_ok(h, view, &url)?;
    let titled = |e: &EngineEvent| matches!(e, EngineEvent::TitleChanged { view: v, title } if *v == view && !title.is_empty());
    check(!events.iter().any(titled), "untitled page reported a title")?;
    expect_quiet(h, "title for an untitled page", &titled)?;
    Ok(())
}

/// Back/forward availability follows the session history.
pub fn history_availability_follows_navigation<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let one = h.url(TestPage::Titled("one"));
    let two = h.url(TestPage::Titled("two"));
    let events = load_ok(h, view, &one)?;
    check(
        last_history(&events, view).unwrap_or((false, false)) == (false, false),
        "back or forward available after the first page",
    )?;
    let events = load_ok(h, view, &two)?;
    check(
        last_history(&events, view) == Some((true, false)),
        format!("after two pages: {:?}", last_history(&events, view)),
    )?;
    h.engine().go_back(view);
    let events = pump_allowing(h, "back navigation", &|e| is_completion_of(e, view))?;
    let commits = committed(&events, view);
    check(
        commits.last().map(|c| &c.1) == Some(&one),
        format!("back committed {commits:?}"),
    )?;
    let mut history = last_history(&events, view);
    if history != Some((false, true)) {
        let more = pump_for(
            h,
            "history availability",
            &|e| matches!(e, EngineEvent::HistoryAvailability { view: v, can_back: false, can_forward: true } if *v == view),
        )?;
        history = last_history(&more, view);
    }
    check(
        history == Some((false, true)),
        format!("after back: {history:?}"),
    )?;
    h.engine().go_forward(view);
    let events = pump_allowing(h, "forward navigation", &|e| is_completion_of(e, view))?;
    check(
        committed(&events, view).last().map(|c| &c.1) == Some(&two),
        "forward did not return to page two",
    )
}

/// A same-document navigation commits with a fresh id, without start or completion.
pub fn same_document_navigation_commits_without_start<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Titled("one"));
    load_ok(h, view, &url)?;
    page_action(h, view, PageAction::PushState("/pushed-state".into()))?;
    let events = pump_for(
        h,
        "same-document commit",
        &|e| matches!(e, EngineEvent::NavigationCommitted { view: v, is_same_document: true, .. } if *v == view),
    )?;
    check(
        !events.iter().any(|e| is_start_of(e, view)),
        "same-document navigation reported a start",
    )?;
    let commits = committed(&events, view);
    let Some((_, pushed, _)) = commits.iter().find(|c| c.2) else {
        return fail("no same-document commit");
    };
    check(
        pushed.path() == "/pushed-state",
        format!("same-document commit of {pushed}"),
    )?;
    let mut history = last_history(&events, view);
    if history != Some((true, false)) {
        let more = pump_for(
            h,
            "history availability",
            &|e| matches!(e, EngineEvent::HistoryAvailability { view: v, can_back: true, .. } if *v == view),
        )?;
        history = last_history(&more, view);
    }
    check(
        history == Some((true, false)),
        format!("history after pushState: {history:?}"),
    )?;
    expect_quiet(h, "completion of a same-document navigation", &|e| {
        is_completion_of(e, view)
    })?;
    Ok(())
}

/// Stopping a navigation completes it as cancelled.
pub fn stop_cancels_the_current_navigation<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Slow);
    h.engine()
        .navigate(view, &url)
        .or_else(|e| fail(format!("navigate failed: {e}")))?;
    let events = pump_for(h, "NavigationStarting", &|e| is_start_of(e, view))?;
    let Some(EngineEvent::NavigationStarting { nav, .. }) =
        events.iter().find(|e| is_start_of(e, view)).cloned()
    else {
        return fail("no NavigationStarting");
    };
    h.engine().decide_navigation(view, nav, NavDecision::Allow);
    expect_quiet(h, "completion of a slow page", &|e| {
        is_completion_of(e, view)
    })?;
    h.engine().stop(view);
    let events = pump_for(h, "completion after stop", &|e| is_completion_of(e, view))?;
    check(
        outcome_of(&events, view) == Some(NavOutcome::Cancelled),
        format!("outcome after stop: {:?}", outcome_of(&events, view)),
    )
}

/// Closing a view while it loads reports nothing more for it.
pub fn no_events_after_close_view<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Slow);
    h.engine()
        .navigate(view, &url)
        .or_else(|e| fail(format!("navigate failed: {e}")))?;
    let events = pump_for(h, "NavigationStarting", &|e| is_start_of(e, view))?;
    if let Some(EngineEvent::NavigationStarting { nav, .. }) =
        events.iter().find(|e| is_start_of(e, view)).cloned()
    {
        h.engine().decide_navigation(view, nav, NavDecision::Allow);
    }
    h.engine().close_view(view);
    expect_quiet(h, "event after close_view", &|e| e.view() == Some(view))?;
    Ok(())
}

fn open_popup<H: Harness>(h: &mut H) -> Result<(ViewId, ViewId, Url), Failure> {
    let opener = content_view(h)?;
    let page = h.url(TestPage::Titled("opener"));
    let popup_url = h.url(TestPage::Titled("popup"));
    load_ok(h, opener, &page)?;
    page_action(
        h,
        opener,
        PageAction::ClickLink {
            url: popup_url.clone(),
            new_window: true,
        },
    )?;
    let events = pump_for(
        h,
        "NewWindowRequested",
        &|e| matches!(e, EngineEvent::NewWindowRequested { view, .. } if *view == opener),
    )?;
    let Some(EngineEvent::NewWindowRequested {
        request,
        url,
        user_gesture,
        ..
    }) = events
        .iter()
        .find(|e| matches!(e, EngineEvent::NewWindowRequested { .. }))
        .cloned()
    else {
        return fail("no NewWindowRequested");
    };
    check(user_gesture, "a link click was reported without a gesture")?;
    check(url == popup_url, format!("requested {url}"))?;
    // The engine waits: answer only after another pump.
    expect_quiet(
        h,
        "popup navigation before the answer",
        &|e| matches!(e, EngineEvent::NavigationStarting { view, .. } if *view != opener),
    )?;
    let host = h.host();
    let popup = h
        .engine()
        .create_view(CreateView {
            env: EnvKind::Content,
            host,
            popup_for: Some(request),
        })
        .or_else(|e| fail(format!("create_view for popup failed: {e}")))?;
    h.engine().set_visible(popup, true);
    h.engine()
        .respond_new_window(request, NewWindowResponse::Allow(popup));
    let events = pump_allowing(h, "popup load", &|e| is_completion_of(e, popup))?;
    check(
        committed(&events, popup).last().map(|c| &c.1) == Some(&popup_url),
        format!("popup committed {:?}", committed(&events, popup)),
    )?;
    Ok((opener, popup, popup_url))
}

/// A new window requested with a gesture waits for the answer and then loads in the related view.
pub fn new_window_with_gesture_opens_related_view_after_deferral<H: Harness>(
    h: &mut H,
) -> CaseResult {
    let (opener, popup, _) = open_popup(h)?;
    h.engine().close_view(popup);
    h.engine().close_view(opener);
    Ok(())
}

/// A new window can be denied; the page sees `window.open` fail and no view is created.
pub fn new_window_can_be_denied<H: Harness>(h: &mut H) -> CaseResult {
    let opener = content_view(h)?;
    let page = h.url(TestPage::Titled("opener"));
    let popup_url = h.url(TestPage::Titled("popup"));
    load_ok(h, opener, &page)?;
    page_action(
        h,
        opener,
        PageAction::OpenWindow {
            url: popup_url,
            user_gesture: false,
        },
    )?;
    let events = pump_for(
        h,
        "NewWindowRequested",
        &|e| matches!(e, EngineEvent::NewWindowRequested { view, .. } if *view == opener),
    )?;
    let Some(EngineEvent::NewWindowRequested {
        request,
        user_gesture,
        ..
    }) = events
        .iter()
        .find(|e| matches!(e, EngineEvent::NewWindowRequested { .. }))
        .cloned()
    else {
        return fail("no NewWindowRequested");
    };
    check(
        !user_gesture,
        "window.open without a gesture reported a gesture",
    )?;
    h.engine()
        .respond_new_window(request, NewWindowResponse::Deny);
    expect_quiet(h, "event from a denied popup", &|e| {
        e.view().is_some_and(|v| v != opener)
    })?;
    check(
        h.page_state(opener, STATE_POPUP).as_deref() == Some("blocked"),
        format!(
            "page saw popup state {:?}",
            h.page_state(opener, STATE_POPUP)
        ),
    )
}

/// A popup can post a message to its opener (opener relationship preserved).
pub fn opener_receives_message_from_popup<H: Harness>(h: &mut H) -> CaseResult {
    let (opener, popup, _) = open_popup(h)?;
    page_action(h, popup, PageAction::PostMessageToOpener("xin chào".into()))?;
    let _ = h.pump_until(QUIET, &mut |_| false);
    check(
        h.page_state(opener, STATE_MESSAGE).as_deref() == Some("xin chào"),
        format!(
            "opener saw message {:?}",
            h.page_state(opener, STATE_MESSAGE)
        ),
    )
}

/// A permission request waits for the answer and the page receives the standard denial.
pub fn permission_request_waits_and_is_denied_with_standard_result<H: Harness>(
    h: &mut H,
) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Titled("permissions"));
    load_ok(h, view, &url)?;
    let key = state_permission(PermissionKind::Geolocation);
    page_action(
        h,
        view,
        PageAction::RequestPermission(PermissionKind::Geolocation),
    )?;
    let events = pump_for(
        h,
        "PermissionRequested",
        &|e| matches!(e, EngineEvent::PermissionRequested { view: v, .. } if *v == view),
    )?;
    let Some(EngineEvent::PermissionRequested {
        request,
        origin,
        kind,
        embedding_origin,
        ..
    }) = events
        .iter()
        .find(|e| matches!(e, EngineEvent::PermissionRequested { .. }))
        .cloned()
    else {
        return fail("no PermissionRequested");
    };
    check(
        kind == PermissionKind::Geolocation,
        format!("kind {kind:?}"),
    )?;
    check(
        origin == url.origin().ascii_serialization(),
        format!("origin {origin}, page {url}"),
    )?;
    check(
        embedding_origin.is_none(),
        "top-level request has an embedding origin",
    )?;
    let _ = h.pump_until(QUIET, &mut |_| false);
    check(
        h.page_state(view, &key).as_deref() != Some("denied")
            && h.page_state(view, &key).as_deref() != Some("granted"),
        "the request was answered before the core answered",
    )?;
    h.engine()
        .respond_permission(request, PermissionDecision::Deny);
    let _ = h.pump_until(QUIET, &mut |_| false);
    check(
        h.page_state(view, &key).as_deref() == Some("denied"),
        format!("page saw {:?}", h.page_state(view, &key)),
    )
}

/// A script dialog is reported with the page's origin and blocks until answered.
pub fn script_dialog_waits_for_the_answer<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Titled("dialogs"));
    load_ok(h, view, &url)?;
    page_action(h, view, PageAction::Confirm("Tiếp tục?".into()))?;
    let events = pump_for(
        h,
        "ScriptDialog",
        &|e| matches!(e, EngineEvent::ScriptDialog { view: v, .. } if *v == view),
    )?;
    let Some(EngineEvent::ScriptDialog {
        request,
        kind,
        origin,
        message,
        ..
    }) = events
        .iter()
        .find(|e| matches!(e, EngineEvent::ScriptDialog { .. }))
        .cloned()
    else {
        return fail("no ScriptDialog");
    };
    check(
        kind == crate::ScriptDialogKind::Confirm,
        format!("kind {kind:?}"),
    )?;
    check(message == "Tiếp tục?", format!("message {message:?}"))?;
    check(
        origin == url.origin().ascii_serialization(),
        format!("origin {origin}"),
    )?;
    let _ = h.pump_until(QUIET, &mut |_| false);
    check(
        h.page_state(view, STATE_DIALOG_RESULT).is_none(),
        "the dialog returned before it was answered",
    )?;
    h.engine().respond_dialog(
        request,
        DialogResponse {
            accept: true,
            text: None,
        },
    );
    let _ = h.pump_until(QUIET, &mut |_| false);
    check(
        h.page_state(view, STATE_DIALOG_RESULT).as_deref() == Some("true"),
        format!(
            "confirm returned {:?}",
            h.page_state(view, STATE_DIALOG_RESULT)
        ),
    )?;
    page_action(
        h,
        view,
        PageAction::Prompt {
            message: "Tên?".into(),
            default_text: "An".into(),
        },
    )?;
    let events = pump_for(
        h,
        "prompt",
        &|e| matches!(e, EngineEvent::ScriptDialog { view: v, .. } if *v == view),
    )?;
    let Some(EngineEvent::ScriptDialog { request, kind, .. }) = events
        .iter()
        .find(|e| matches!(e, EngineEvent::ScriptDialog { .. }))
        .cloned()
    else {
        return fail("no prompt dialog");
    };
    check(
        kind == crate::ScriptDialogKind::Prompt {
            default_text: "An".into(),
        },
        format!("kind {kind:?}"),
    )?;
    h.engine().respond_dialog(
        request,
        DialogResponse {
            accept: true,
            text: Some("Bình".into()),
        },
    );
    let _ = h.pump_until(QUIET, &mut |_| false);
    check(
        h.page_state(view, STATE_DIALOG_RESULT).as_deref() == Some("Bình"),
        format!(
            "prompt returned {:?}",
            h.page_state(view, STATE_DIALOG_RESULT)
        ),
    )
}

/// A before-unload handler asks before close; staying keeps the view, leaving approves the close.
pub fn before_unload_confirmation_gates_close<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::BeforeUnload);
    load_ok(h, view, &url)?;
    let is_bu = |e: &EngineEvent| matches!(e, EngineEvent::BeforeUnloadDialog { view: v, .. } if *v == view);
    let request_of = |events: &[EngineEvent]| {
        events.iter().find_map(|e| match e {
            EngineEvent::BeforeUnloadDialog { view: v, request } if *v == view => Some(*request),
            _ => None,
        })
    };
    h.engine().request_close(view);
    let events = pump_for(h, "BeforeUnloadDialog", &is_bu)?;
    check(
        !events
            .iter()
            .any(|e| matches!(e, EngineEvent::CloseApproved { .. })),
        "close approved before the confirmation",
    )?;
    let Some(request) = request_of(&events) else {
        return fail("no BeforeUnloadDialog");
    };
    h.engine().respond_dialog(
        request,
        DialogResponse {
            accept: false,
            text: None,
        },
    );
    expect_quiet(
        h,
        "close approval after staying",
        &|e| matches!(e, EngineEvent::CloseApproved { view: v } if *v == view),
    )?;
    h.engine().request_close(view);
    let events = pump_for(h, "BeforeUnloadDialog", &is_bu)?;
    let Some(request) = request_of(&events) else {
        return fail("no second BeforeUnloadDialog");
    };
    h.engine().respond_dialog(
        request,
        DialogResponse {
            accept: true,
            text: None,
        },
    );
    pump_for(
        h,
        "CloseApproved",
        &|e| matches!(e, EngineEvent::CloseApproved { view: v } if *v == view),
    )?;
    h.engine().close_view(view);
    Ok(())
}

/// A page without a before-unload handler is approved for closing at once.
pub fn close_without_handler_is_approved<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Titled("plain"));
    load_ok(h, view, &url)?;
    h.engine().request_close(view);
    let events = pump_for(
        h,
        "CloseApproved",
        &|e| matches!(e, EngineEvent::CloseApproved { view: v } if *v == view),
    )?;
    check(
        !events
            .iter()
            .any(|e| matches!(e, EngineEvent::BeforeUnloadDialog { .. })),
        "a page without a handler asked to confirm",
    )?;
    h.engine().close_view(view);
    Ok(())
}

/// A navigation to an application's scheme is reported as such and loads nothing.
pub fn external_scheme_is_reported_not_loaded<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Titled("links"));
    load_ok(h, view, &url)?;
    page_action(
        h,
        view,
        PageAction::NavigateTo {
            uri: "mailto:ban@example.com".into(),
            user_gesture: true,
        },
    )?;
    let events = pump_for(
        h,
        "ExternalSchemeRequested",
        &|e| matches!(e, EngineEvent::ExternalSchemeRequested { view: v, .. } if *v == view),
    )?;
    let Some(EngineEvent::ExternalSchemeRequested {
        request,
        uri,
        origin,
        user_gesture,
        ..
    }) = events
        .iter()
        .find(|e| matches!(e, EngineEvent::ExternalSchemeRequested { .. }))
        .cloned()
    else {
        return fail("no ExternalSchemeRequested");
    };
    check(uri == "mailto:ban@example.com", format!("uri {uri}"))?;
    check(user_gesture, "gesture lost")?;
    check(
        origin == url.origin().ascii_serialization(),
        format!("origin {origin}"),
    )?;
    check(
        !events.iter().any(|e| matches!(e, EngineEvent::NavigationStarting { url, .. } if url.scheme() == "mailto")),
        "external scheme reported as a navigation",
    )?;
    h.engine().respond_external_scheme(request, false);
    expect_quiet(
        h,
        "commit of an external scheme",
        &|e| matches!(e, EngineEvent::NavigationCommitted { view: v, .. } if *v == view),
    )?;
    // A browser-initiated navigation to such a URL counts as a gesture.
    let mailto = Url::parse("mailto:ban@example.com").map_err(|e| Failure(e.to_string()))?;
    h.engine()
        .navigate(view, &mailto)
        .or_else(|e| fail(format!("navigate failed: {e}")))?;
    let events = pump_for(
        h,
        "ExternalSchemeRequested",
        &|e| matches!(e, EngineEvent::ExternalSchemeRequested { view: v, .. } if *v == view),
    )?;
    match events
        .iter()
        .find(|e| matches!(e, EngineEvent::ExternalSchemeRequested { .. }))
    {
        Some(EngineEvent::ExternalSchemeRequested {
            request,
            user_gesture: true,
            ..
        }) => {
            h.engine().respond_external_scheme(*request, false);
            Ok(())
        }
        other => fail(format!("browser-initiated external request: {other:?}")),
    }
}

/// A main-frame certificate error renders nothing; after the host is allowed the page loads with
/// its errors reported.
pub fn certificate_error_blocks_until_host_allowed<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::CertificateError(CertErrorKind::UntrustedIssuer));
    let events = load(h, view, &url)?;
    let Some(EngineEvent::CertificateError {
        host,
        top_level,
        nav,
        ..
    }) = events
        .iter()
        .find(|e| matches!(e, EngineEvent::CertificateError { view: v, .. } if *v == view))
        .cloned()
    else {
        return fail(format!("no CertificateError; saw {events:?}"));
    };
    check(top_level && nav.is_some(), "main-frame error not top-level")?;
    check(
        Some(host.as_str()) == url.host_str(),
        format!("host {host}, url {url}"),
    )?;
    check(
        committed(&events, view).is_empty(),
        "page committed despite certificate error",
    )?;
    check(
        outcome_of(&events, view) == Some(NavOutcome::Failed(NetError::Certificate)),
        format!("outcome {:?}", outcome_of(&events, view)),
    )?;
    h.engine().allow_certificate(&host);
    let events = load_ok(h, view, &url)?;
    let mut info = events.iter().find_map(|e| match e {
        EngineEvent::SecurityStateChanged { view: v, info, .. } if *v == view => Some(info.clone()),
        _ => None,
    });
    if info.is_none() {
        let more = pump_for(
            h,
            "SecurityStateChanged",
            &|e| matches!(e, EngineEvent::SecurityStateChanged { view: v, .. } if *v == view),
        )?;
        info = more.iter().find_map(|e| match e {
            EngineEvent::SecurityStateChanged { info, .. } => Some(info.clone()),
            _ => None,
        });
    }
    check(
        info.is_some_and(|i| i.certificate_errors),
        "allowed certificate errors not reported in the security state",
    )
}

fn security_after_load<H: Harness>(
    h: &mut H,
    page: TestPage,
) -> Result<crate::SecurityInfo, Failure> {
    let view = content_view(h)?;
    let url = h.url(page);
    let events = load_ok(h, view, &url)?;
    let found = events.iter().rev().find_map(|e| match e {
        EngineEvent::SecurityStateChanged { view: v, info, .. } if *v == view => Some(info.clone()),
        _ => None,
    });
    match found {
        Some(i) => Ok(i),
        None => {
            let more = pump_for(
                h,
                "SecurityStateChanged",
                &|e| matches!(e, EngineEvent::SecurityStateChanged { view: v, .. } if *v == view),
            )?;
            more.iter()
                .find_map(|e| match e {
                    EngineEvent::SecurityStateChanged { info, .. } => Some(info.clone()),
                    _ => None,
                })
                .ok_or_else(|| Failure("no security state".into()))
        }
    }
}

/// A valid HTTPS page reports the certificate's subject, issuer, validity and fingerprint.
pub fn valid_https_reports_certificate_details<H: Harness>(h: &mut H) -> CaseResult {
    let info = security_after_load(h, TestPage::ValidHttps)?;
    check(
        !info.certificate_errors,
        "valid page has certificate errors",
    )?;
    let Some(cert) = info.certificate else {
        return fail("no certificate details");
    };
    check(
        !cert.subject.is_empty()
            && !cert.issuer.is_empty()
            && cert.valid_from_ms < cert.valid_to_ms
            && cert.sha256_fingerprint.len() == 95,
        format!("incomplete certificate details: {cert:?}"),
    )
}

/// Passive mixed content on an HTTPS page is reported.
pub fn mixed_content_is_reported<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::MixedContent);
    load_ok(h, view, &url)?;
    pump_for(h, "mixed content in the security state", &|e| {
        matches!(e, EngineEvent::SecurityStateChanged { view: v, info, .. }
            if *v == view && info.mixed_content != MixedContent::None)
    })?;
    Ok(())
}

/// A subresource with an invalid certificate is blocked without failing the page.
pub fn subresource_certificate_error_does_not_fail_the_page<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::SubresourceCertificateError);
    let events = load_ok(h, view, &url)?;
    check(
        !events.iter().any(
            |e| matches!(e, EngineEvent::CertificateError { top_level: true, view: v, .. } if *v == view),
        ),
        "a subresource error was reported as top-level",
    )
}

/// A renderer crash is reported; the next navigation of the view works.
pub fn renderer_crash_is_reported_and_navigation_recovers<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let other = content_view(h)?;
    let url = h.url(TestPage::Titled("crash"));
    let other_url = h.url(TestPage::Titled("bystander"));
    load_ok(h, view, &url)?;
    load_ok(h, other, &other_url)?;
    h.crash_renderer(view)
        .or_else(|e| fail(format!("cannot crash renderer: {e}")))?;
    let events = pump_for(
        h,
        "RendererFailed",
        &|e| matches!(e, EngineEvent::RendererFailed { view: v, kind: RendererFailure::Crashed } if *v == view),
    )?;
    check(
        !events.iter().any(|e| {
            e.view() == Some(other)
                && matches!(
                    e,
                    EngineEvent::RendererFailed { .. } | EngineEvent::NavigationStarting { .. }
                )
        }),
        "a crash affected another view",
    )?;
    load_ok(h, view, &url)?;
    Ok(())
}

/// A renderer ended by the browser is not reported as failed and the view navigates again.
pub fn terminated_renderer_is_not_reported<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Titled("terminate"));
    load_ok(h, view, &url)?;
    h.engine().terminate_renderer(view);
    expect_quiet(
        h,
        "renderer failure after terminate_renderer",
        &|e| matches!(e, EngineEvent::RendererFailed { view: v, .. } if *v == view),
    )?;
    load_ok(h, view, &url)?;
    Ok(())
}

/// A renderer stuck in a script loop is reported as unresponsive.
pub fn unresponsive_renderer_is_reported<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Titled("busy"));
    load_ok(h, view, &url)?;
    page_action(h, view, PageAction::BusyLoop)?;
    pump_for(
        h,
        "unresponsive renderer",
        &|e| matches!(e, EngineEvent::RendererFailed { view: v, kind: RendererFailure::Unresponsive } if *v == view),
    )?;
    h.engine().terminate_renderer(view);
    load_ok(h, view, &url)?;
    Ok(())
}

/// An environment failure is reported, its views go silent, and it can be recreated.
pub fn environment_failure_is_reported_and_recreated<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::Titled("environment"));
    load_ok(h, view, &url)?;
    h.fail_environment(EnvKind::Content)
        .or_else(|e| fail(format!("cannot fail environment: {e}")))?;
    pump_for(h, "EnvironmentFailed", &|e| {
        matches!(
            e,
            EngineEvent::EnvironmentFailed {
                env: EnvKind::Content
            }
        )
    })?;
    expect_quiet(h, "event for a view of the failed environment", &|e| {
        e.view() == Some(view)
    })?;
    h.engine()
        .recreate_environment(EnvKind::Content)
        .or_else(|e| fail(format!("recreate failed: {e}")))?;
    let fresh = content_view(h)?;
    check(fresh != view, "a view id was reused")?;
    load_ok(h, fresh, &url)?;
    Ok(())
}

/// Content languages set on the engine reach page requests in order.
pub fn content_languages_reach_requests<H: Harness>(h: &mut H) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::EchoAcceptLanguage);
    for (tags, first) in [(["vi", "en"], "vi"), (["en", "vi"], "en")] {
        let tags: Vec<String> = tags.iter().map(|t| t.to_string()).collect();
        h.engine().set_content_languages(&tags);
        load_ok(h, view, &url)?;
        let header = h
            .page_state(view, STATE_ACCEPT_LANGUAGE)
            .unwrap_or_default();
        let pos = |t: &str| {
            header
                .split(',')
                .position(|p| p.split(';').next().is_some_and(|l| l.trim().starts_with(t)))
        };
        check(
            header.starts_with(first) && pos("vi").is_some() && pos("en").is_some(),
            format!("Accept-Language {header:?} for {tags:?}"),
        )?;
    }
    Ok(())
}

/// `focus_view` gives keyboard focus to a visible view only; hiding the view takes focus away.
pub fn focus_view_moves_keyboard_focus_into_a_visible_view<H: Harness>(h: &mut H) -> CaseResult {
    let shown = content_view(h)?;
    let url = h.url(TestPage::Titled("focus"));
    load_ok(h, shown, &url)?;
    let host = h.host();
    let hidden = h
        .engine()
        .create_view(CreateView {
            env: EnvKind::Content,
            host,
            popup_for: None,
        })
        .or_else(|e| fail(format!("create_view failed: {e}")))?;
    h.engine().focus_view(shown);
    check(
        h.has_focus(shown),
        "focus_view did not focus the visible view",
    )?;
    h.engine().focus_view(hidden);
    check(!h.has_focus(hidden), "a hidden view took focus")?;
    check(
        h.has_focus(shown),
        "focusing a hidden view moved focus away",
    )?;
    h.engine().set_visible(shown, false);
    check(!h.has_focus(shown), "a hidden view kept focus")?;
    h.engine().close_view(hidden);
    h.engine().close_view(shown);
    Ok(())
}

/// In a focused view, a reserved shortcut is reported and never reaches the page, even a page
/// that handles every key; other keys reach the page and are not reported.
pub fn reserved_shortcut_is_reported_and_not_delivered_to_the_page<H: Harness>(
    h: &mut H,
) -> CaseResult {
    let view = content_view(h)?;
    let url = h.url(TestPage::KeyRecorder);
    load_ok(h, view, &url)?;
    h.engine().focus_view(view);
    let is_shortcut = |e: &EngineEvent| matches!(e, EngineEvent::ShortcutPressed { .. });

    h.press_key(view, KeyPress::plain(Key::Char('a')))
        .or_else(|e| fail(format!("cannot press a key: {e}")))?;
    expect_quiet(h, "shortcut for a plain key", &is_shortcut)?;
    let keys = h.page_state(view, STATE_KEYS).unwrap_or_default();
    check(
        keys.split(',').any(|k| k == "a"),
        format!("the page did not receive a plain key: {keys:?}"),
    )?;

    for (press, shortcut, name) in [
        (KeyPress::ctrl(Key::Char('t')), Shortcut::NewTab, "t"),
        (KeyPress::plain(Key::F6), Shortcut::NextRegion, "F6"),
        (KeyPress::ctrl(Key::Char('l')), Shortcut::FocusOmnibox, "l"),
    ] {
        h.press_key(view, press)
            .or_else(|e| fail(format!("cannot press {press:?}: {e}")))?;
        let events = pump_for(h, "ShortcutPressed", &is_shortcut)?;
        let reported = events.iter().find_map(|e| match e {
            EngineEvent::ShortcutPressed { view: v, shortcut } => Some((*v, *shortcut)),
            _ => None,
        });
        check(
            reported == Some((view, shortcut)),
            format!("{press:?} reported as {reported:?}"),
        )?;
        let keys = h.page_state(view, STATE_KEYS).unwrap_or_default();
        check(
            !keys.split(',').any(|k| k.eq_ignore_ascii_case(name)),
            format!("the page received the reserved key {press:?}: {keys:?}"),
        )?;
    }
    Ok(())
}

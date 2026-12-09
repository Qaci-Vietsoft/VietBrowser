//! Engine events (engine-host "engine events are normalized"): each event names a view; events
//! for views the core does not know (closed tabs, lost environments) are dropped here, before
//! any tab is created or changed.

use super::{Core, DialogRec, PromptRec, ViewOp, view_key};
use crate::model::{ActiveNav, Committed, Overlay, PendingNav, Renderer};
use crate::security::{
    cert_error_name, committed_state, engine_state, error_class, host_key, https_upgrade,
    is_upgrade_failure,
};
use crate::settings::PrefsBackend;
use crate::visits::is_recorded;
use url::Url;
use vb_engine::{
    CertErrorKind, EngineEvent, EngineHost, EnvKind, Frame, NavCause, NavDecision, NavId,
    NavOutcome, NewWindowResponse, PermissionDecision, PermissionKind, RendererFailure, RequestId,
    ScriptDialogKind, SecurityInfo, ViewId,
};
use vb_protocol::{
    BlockedPermission, DialogId, DialogKind, DialogShow, Event, ExternalSchemePrompt,
    FullscreenChanged, InterstitialKind, NavProgress, NoticeKind, NoticeShow,
    PermissionBlockedEvent, SecurityStateEvent, TabEvent, TabId,
};
use vb_security::events::SecurityEvent;
use vb_security::url_policy::{self, Decision, Frame as PolicyFrame, Initiator, internal_page};
use vb_storage::Transition;

/// How a page-initiated navigation counts in history.
fn transition_for(cause: NavCause, gesture: bool) -> Transition {
    match cause {
        NavCause::Link => Transition::Link,
        NavCause::Form => Transition::Form,
        NavCause::Reload => Transition::Reload,
        NavCause::Script if gesture => Transition::Link,
        NavCause::Script => Transition::Redirect,
        NavCause::BackForward | NavCause::Browser | NavCause::Other => Transition::Other,
    }
}

impl<E: EngineHost, B: PrefsBackend> Core<E, B> {
    /// Processes one engine event.
    pub fn on_engine_event(&mut self, event: EngineEvent) {
        if let EngineEvent::EnvironmentFailed { env } = event {
            return self.on_environment_failed(env);
        }
        if let EngineEvent::BrowsingDataCleared { request } = event {
            if let Some(done) = self.data_clears.remove(&request) {
                self.broadcast(&Event::BrowsingDataCleared(done));
            }
            return;
        }
        // Everything else names a view; unknown views (closed tabs) are dropped.
        let Some(tab) = event.view().and_then(|v| self.by_view.get(&v).copied()) else {
            return;
        };
        match event {
            EngineEvent::NavigationStarting {
                view,
                nav,
                url,
                frame,
                cause,
                user_gesture,
                is_redirect,
            } => self.on_starting(tab, view, nav, url, frame, cause, user_gesture, is_redirect),
            EngineEvent::NavigationCommitted {
                nav,
                url,
                frame,
                is_same_document,
                ..
            } => {
                if frame == Frame::Main {
                    self.on_committed(tab, nav, url, is_same_document);
                }
            }
            EngineEvent::NavigationCompleted { nav, outcome, .. } => {
                self.on_completed(tab, nav, outcome);
            }
            EngineEvent::LoadProgress { progress, .. } => {
                let (loading, window) = match self.tabs.get(&tab) {
                    Some(t) => (t.loading, t.window),
                    None => return,
                };
                if loading {
                    self.emit(
                        window,
                        Event::NavProgress(NavProgress {
                            tab_id: tab,
                            progress: progress.clamp(0.0, 1.0),
                        }),
                    );
                }
            }
            EngineEvent::TitleChanged { title, .. } => self.on_title(tab, title),
            EngineEvent::FaviconChanged { url, .. } => self.update_tab(tab, |t| {
                if let Some(c) = t.committed.as_mut() {
                    c.favicon = url.map(|u| u.to_string());
                }
            }),
            EngineEvent::HistoryAvailability {
                can_back,
                can_forward,
                ..
            } => self.update_tab(tab, |t| {
                t.can_back = can_back;
                t.can_forward = can_forward;
            }),
            EngineEvent::SecurityStateChanged { url, info, .. } => {
                self.on_security(tab, &url, info)
            }
            EngineEvent::CertificateError {
                nav,
                url,
                host,
                error,
                is_hsts,
                top_level,
                ..
            } => self.on_certificate_error(tab, nav, url, &host, error, is_hsts, top_level),
            EngineEvent::NewWindowRequested {
                request,
                url,
                user_gesture,
                ..
            } => self.on_new_window(tab, request, &url, user_gesture),
            EngineEvent::PermissionRequested {
                request,
                origin,
                embedding_origin,
                kind,
                ..
            } => self.on_permission(tab, request, origin, embedding_origin, kind),
            EngineEvent::ExternalSchemeRequested {
                request,
                uri,
                origin,
                user_gesture,
                ..
            } => self.on_external_scheme(tab, request, &uri, origin, user_gesture),
            EngineEvent::ScriptDialog {
                request,
                kind,
                origin,
                message,
                ..
            } => {
                let (kind, default_text) = match kind {
                    ScriptDialogKind::Alert => (DialogKind::Alert, None),
                    ScriptDialogKind::Confirm => (DialogKind::Confirm, None),
                    ScriptDialogKind::Prompt { default_text } => {
                        (DialogKind::Prompt, Some(default_text))
                    }
                };
                self.queue_dialog(tab, request, kind, origin, message, default_text);
            }
            EngineEvent::BeforeUnloadDialog { request, .. } => {
                let origin = self
                    .tabs
                    .get(&tab)
                    .and_then(|t| t.committed.as_ref())
                    .map(|c| c.url.origin().ascii_serialization())
                    .unwrap_or_default();
                self.queue_dialog(
                    tab,
                    request,
                    DialogKind::BeforeUnload,
                    origin,
                    String::new(),
                    None,
                );
            }
            EngineEvent::CloseApproved { .. } => self.finish_close(tab),
            EngineEvent::FullscreenChanged { fullscreen, .. } => {
                self.on_fullscreen(tab, fullscreen)
            }
            // Downloads are handled by the engine adapter (saved to Downloads, never opened).
            EngineEvent::DownloadStarting { .. } => {}
            EngineEvent::RendererFailed { kind, .. } => self.on_renderer_failed(tab, kind),
            EngineEvent::RendererResponsive { .. } => self.update_tab(tab, |t| {
                if t.renderer == Renderer::Unresponsive {
                    t.renderer = Renderer::Running;
                }
            }),
            EngineEvent::ShortcutPressed { shortcut, .. } => self.on_shortcut(tab, shortcut),
            EngineEvent::EnvironmentFailed { .. } | EngineEvent::BrowsingDataCleared { .. } => {}
        }
    }

    // -----------------------------------------------------------------------------------------
    // Navigation

    #[allow(clippy::too_many_arguments)]
    fn on_starting(
        &mut self,
        tab: TabId,
        view: ViewId,
        nav: NavId,
        url: Url,
        frame: Frame,
        cause: NavCause,
        gesture: bool,
        is_redirect: bool,
    ) {
        if frame == Frame::Sub {
            let decision =
                url_policy::decide_url(&url, Initiator::WebContent, PolicyFrame::Subframe);
            let allow = matches!(decision, Decision::Allow);
            if let Decision::Block(reason) = decision {
                self.log_blocked("content", url.as_str(), reason.as_str());
            }
            let d = if allow {
                NavDecision::Allow
            } else {
                NavDecision::Cancel
            };
            return self.engine.decide_navigation(view, nav, d);
        }
        let Some(t) = self.tabs.get_mut(&tab) else {
            return;
        };
        let env = t.env;
        // How this navigation was asked for.
        let (transition, upgraded_from, by_core) = match &t.nav {
            Some(n) if is_redirect && n.id == nav => (n.transition, n.upgraded_from.clone(), false),
            _ if cause == NavCause::Browser => {
                let p = t.pending.take().unwrap_or(PendingNav {
                    transition: Transition::Other,
                    upgraded_from: None,
                });
                (p.transition, p.upgraded_from, true)
            }
            _ => (transition_for(cause, gesture), None, false),
        };

        if env == EnvKind::Chrome && !by_core {
            // Internal pages never navigate themselves; a web link the user follows opens in the
            // tab's content environment.
            self.engine
                .decide_navigation(view, nav, NavDecision::Cancel);
            if gesture && matches!(url.scheme(), "http" | "https") {
                let _ = self.navigate(tab, url, Transition::Link);
            } else {
                self.log_blocked("internal", url.as_str(), "internal_page_navigation");
            }
            return;
        }

        if !by_core {
            // Page-initiated navigations and redirects: the URL policy for web content.
            let blocked =
                match url_policy::decide_url(&url, Initiator::WebContent, PolicyFrame::TopLevel) {
                    Decision::Allow => None,
                    Decision::Block(reason) => Some(reason.as_str()),
                    Decision::Internal(_) | Decision::External { .. } => Some("not_loadable"),
                };
            if let Some(reason) = blocked {
                self.log_blocked("content", url.as_str(), reason);
                return self
                    .engine
                    .decide_navigation(view, nav, NavDecision::Cancel);
            }
        }

        // HTTPS-first: a redirect from the upgraded URL back to plain HTTP on the same host
        // means the site does not serve HTTPS.
        if let Some(http) = &upgraded_from
            && is_redirect
            && url.scheme() == "http"
            && host_key(&url) == host_key(http)
        {
            let http = http.clone();
            self.engine
                .decide_navigation(view, nav, NavDecision::Cancel);
            self.show_interstitial(
                tab,
                InterstitialKind::HttpsFirst,
                http,
                None,
                true,
                transition,
            );
            return;
        }
        // HTTPS-first for page-initiated top-level navigations to public HTTP hosts.
        if !by_core
            && !is_redirect
            && let Some(https) = https_upgrade(&url, &self.https_exempt)
        {
            self.engine
                .decide_navigation(view, nav, NavDecision::Cancel);
            let _ = self.start_nav(
                tab,
                &https,
                PendingNav {
                    transition,
                    upgraded_from: Some(url),
                },
            );
            return;
        }

        self.update_tab(tab, |t| {
            t.nav = Some(ActiveNav {
                id: nav,
                url,
                transition,
                upgraded_from,
                committed: false,
            });
            t.loading = true;
            t.renderer = Renderer::Running;
        });
        self.engine.decide_navigation(view, nav, NavDecision::Allow);
    }

    fn on_committed(&mut self, tab: TabId, nav: NavId, url: Url, same_document: bool) {
        let Some(t) = self.tabs.get(&tab) else {
            return;
        };
        let (env, view, window) = (t.env, t.view, t.window);
        let transition = match &t.nav {
            Some(n) if n.id == nav => n.transition,
            _ if same_document => Transition::Link,
            _ => Transition::Other,
        };
        if same_document {
            // No loading indicator; the URL and back state update (load-state "same-document").
            self.update_tab(tab, |t| {
                if let Some(c) = t.committed.as_mut() {
                    c.url = url.clone();
                }
            });
        } else {
            let bypassed = host_key(&url).is_some_and(|h| self.cert_bypass.contains(&h));
            let state = committed_state(&url, bypassed);
            self.dismiss_dialogs(tab, Some(false));
            self.dismiss_prompt(tab, Some(false));
            self.dismiss_interstitial(tab);
            self.update_tab(tab, |t| {
                if let Some(n) = t.nav.as_mut().filter(|n| n.id == nav) {
                    n.committed = true;
                }
                t.committed = Some(Committed {
                    url: url.clone(),
                    title: String::new(),
                    favicon: None,
                    security: state,
                    certificate: None,
                });
                t.overlay = None;
                // A new document: the blocked-permission and blocked-popup indicators go away.
                t.blocked.clear();
                t.popup_blocked = false;
                if env == EnvKind::Chrome
                    && let Some(p) = internal_page(&url)
                {
                    t.page = p;
                }
            });
            self.emit(
                window,
                Event::SecurityStateChanged(SecurityStateEvent {
                    tab_id: tab,
                    state,
                    certificate: None,
                }),
            );
            if let Some(view) = view {
                let op = match env {
                    EnvKind::Chrome => ViewOp::InternalPage(view_key(view), internal_page(&url)),
                    EnvKind::Content => {
                        ViewOp::ContentOrigin(view_key(view), url_policy::redact(url.as_str()))
                    }
                };
                self.view_ops.push(op);
            }
        }
        if env == EnvKind::Content && is_recorded(&url) {
            let now = self.clock.monotonic_ms();
            let unix = self.clock.unix_ms();
            let title = match (same_document, self.tabs.get(&tab)) {
                (true, Some(t)) => t
                    .committed
                    .as_ref()
                    .map(|c| c.title.clone())
                    .unwrap_or_default(),
                _ => String::new(),
            };
            if self
                .visits
                .record(tab, nav, &url, &title, transition, unix, now)
            {
                let _ = self.flush_visits();
            }
        }
    }

    fn on_completed(&mut self, tab: TabId, nav: NavId, outcome: NavOutcome) {
        let Some(t) = self.tabs.get_mut(&tab) else {
            return;
        };
        if t.nav.as_ref().is_none_or(|n| n.id != nav) {
            // A navigation the core cancelled, or one superseded by a newer one.
            return;
        }
        let Some(n) = t.nav.take() else {
            return;
        };
        let has_interstitial = matches!(t.overlay, Some(Overlay::Interstitial { .. }));
        match outcome {
            NavOutcome::Succeeded | NavOutcome::Cancelled => {
                self.update_tab(tab, |t| t.loading = false);
            }
            NavOutcome::Failed(error) => {
                if n.committed {
                    self.visits.discard(tab, nav);
                }
                if has_interstitial {
                    // The certificate or HTTPS-first interstitial is already shown.
                    self.update_tab(tab, |t| t.loading = false);
                } else if let Some(http) = n
                    .upgraded_from
                    .clone()
                    .filter(|_| is_upgrade_failure(error))
                {
                    self.show_interstitial(
                        tab,
                        InterstitialKind::HttpsFirst,
                        http,
                        None,
                        true,
                        n.transition,
                    );
                } else {
                    let attempted = n.upgraded_from.as_ref().unwrap_or(&n.url).to_string();
                    self.show_error(tab, attempted, error_class(error));
                }
            }
        }
    }

    fn on_title(&mut self, tab: TabId, title: String) {
        let Some(t) = self.tabs.get(&tab) else {
            return;
        };
        let record =
            t.env == EnvKind::Content && t.committed.as_ref().is_some_and(|c| is_recorded(&c.url));
        let url = t.committed.as_ref().map(|c| c.url.to_string());
        self.update_tab(tab, |t| {
            if let Some(c) = t.committed.as_mut() {
                c.title = title.clone();
            }
        });
        if record && let Some(url) = url {
            self.visits.set_title(tab, &url, &title);
        }
    }

    fn on_security(&mut self, tab: TabId, url: &Url, info: SecurityInfo) {
        let Some(t) = self.tabs.get(&tab) else {
            return;
        };
        // Only the committed document has a security state.
        if t.committed.as_ref().is_none_or(|c| &c.url != url) {
            return;
        }
        let window = t.window;
        let bypassed = host_key(url).is_some_and(|h| self.cert_bypass.contains(&h));
        let state = engine_state(url, &info, bypassed);
        let certificate = info.certificate;
        let changed = t
            .committed
            .as_ref()
            .is_some_and(|c| c.security != state || c.certificate != certificate);
        if !changed {
            return;
        }
        self.update_tab(tab, |t| {
            if let Some(c) = t.committed.as_mut() {
                c.security = state;
                c.certificate = certificate.clone();
            }
        });
        self.emit(
            window,
            Event::SecurityStateChanged(SecurityStateEvent {
                tab_id: tab,
                state,
                certificate,
            }),
        );
    }

    #[allow(clippy::too_many_arguments)]
    fn on_certificate_error(
        &mut self,
        tab: TabId,
        nav: Option<NavId>,
        url: Url,
        host: &str,
        error: CertErrorKind,
        is_hsts: Option<bool>,
        top_level: bool,
    ) {
        if !top_level {
            // The engine blocked the subresource; the page keeps loading without an interstitial.
            return;
        }
        let Some(t) = self.tabs.get(&tab) else {
            return;
        };
        let Some(n) = t.nav.as_ref().filter(|n| nav.is_none_or(|id| id == n.id)) else {
            return;
        };
        let (transition, upgraded_from) = (n.transition, n.upgraded_from.clone());
        self.sink.record(SecurityEvent::CertificateError {
            host: host.to_ascii_lowercase(),
            error: cert_error_name(error),
        });
        match upgraded_from {
            // An HTTPS-first attempt failing on its certificate offers plain HTTP instead.
            Some(http) => self.show_interstitial(
                tab,
                InterstitialKind::HttpsFirst,
                http,
                None,
                true,
                transition,
            ),
            None => self.show_interstitial(
                tab,
                InterstitialKind::CertificateError,
                url,
                Some(error),
                // A host known to use HSTS cannot be bypassed.
                is_hsts != Some(true),
                transition,
            ),
        }
    }

    // -----------------------------------------------------------------------------------------
    // Page requests

    fn on_new_window(&mut self, opener: TabId, request: RequestId, url: &Url, gesture: bool) {
        let Some(window) = self.tabs.get(&opener).map(|t| t.window) else {
            return;
        };
        if !gesture {
            // Popup without a user gesture: blocked, with an indicator on the opener's tab.
            self.engine
                .respond_new_window(request, NewWindowResponse::Deny);
            self.update_tab(opener, |t| t.popup_blocked = true);
            self.emit(window, Event::PopupBlocked(TabEvent { tab_id: opener }));
            return;
        }
        match url_policy::decide_url(url, Initiator::WebContent, PolicyFrame::TopLevel) {
            Decision::Allow => {}
            Decision::Block(reason) => {
                self.log_blocked("content", url.as_str(), reason.as_str());
                return self
                    .engine
                    .respond_new_window(request, NewWindowResponse::Deny);
            }
            _ => {
                return self
                    .engine
                    .respond_new_window(request, NewWindowResponse::Deny);
            }
        }
        // A new tab right of the opener, linked to it, in the foreground.
        let index = self.index_of(opener).map_or(0, |i| i + 1);
        match self.create_popup_tab(window, index, request, opener) {
            Ok(view) => self
                .engine
                .respond_new_window(request, NewWindowResponse::Allow(view)),
            Err(_) => self
                .engine
                .respond_new_window(request, NewWindowResponse::Deny),
        }
    }

    fn on_permission(
        &mut self,
        tab: TabId,
        request: RequestId,
        origin: String,
        embedding_origin: Option<String>,
        kind: PermissionKind,
    ) {
        // Deny by default: every kind, recognized or not, and without any engine prompt.
        self.engine
            .respond_permission(request, PermissionDecision::Deny);
        let Some(window) = self.tabs.get(&tab).map(|t| t.window) else {
            return;
        };
        let permission = BlockedPermission {
            kind,
            embedding_origin: embedding_origin.filter(|e| *e != origin),
            origin,
        };
        self.update_tab(tab, |t| {
            if !t.blocked.contains(&permission) {
                t.blocked.push(permission.clone());
            }
        });
        self.emit(
            window,
            Event::PermissionBlocked(PermissionBlockedEvent {
                tab_id: tab,
                permission,
            }),
        );
    }

    fn on_external_scheme(
        &mut self,
        tab: TabId,
        request: RequestId,
        uri: &str,
        origin: String,
        gesture: bool,
    ) {
        let Some(t) = self.tabs.get(&tab) else {
            return;
        };
        let (window, busy) = (t.window, t.prompt.is_some());
        match url_policy::decide(uri, Initiator::WebContent, PolicyFrame::TopLevel) {
            // Only with a user gesture, and one prompt per tab at a time.
            Decision::External { scheme } if gesture && !busy => {
                let id = self.ids.prompt();
                let show = ExternalSchemePrompt {
                    prompt_id: id,
                    tab_id: tab,
                    origin,
                    scheme,
                    app_name: None,
                };
                self.prompts.insert(
                    id,
                    PromptRec {
                        tab,
                        window,
                        request,
                        show: show.clone(),
                    },
                );
                if let Some(t) = self.tabs.get_mut(&tab) {
                    t.prompt = Some(id);
                }
                self.emit(window, Event::ExternalSchemePrompt(show));
            }
            Decision::Block(reason) => {
                self.log_blocked("content", uri, reason.as_str());
                self.engine.respond_external_scheme(request, false);
            }
            // Without a gesture: nothing is launched and nothing is shown.
            _ => self.engine.respond_external_scheme(request, false),
        }
    }

    fn queue_dialog(
        &mut self,
        tab: TabId,
        request: RequestId,
        kind: DialogKind,
        origin: String,
        message: String,
        default_text: Option<String>,
    ) {
        let Some(window) = self.tabs.get(&tab).map(|t| t.window) else {
            return;
        };
        let id: DialogId = self.ids.dialog();
        self.dialogs.insert(
            id,
            DialogRec {
                tab,
                window,
                request,
                show: DialogShow {
                    dialog_id: id,
                    tab_id: tab,
                    kind,
                    origin,
                    message,
                    default_text,
                },
                shown: false,
            },
        );
        if let Some(t) = self.tabs.get_mut(&tab) {
            t.dialogs.push_back(id);
        }
        self.show_front_dialog(tab);
    }

    /// Shows the front dialog of the tab's queue if it is not shown yet. Dialogs are tab-scoped:
    /// the UI shows them only while their tab is active, and other tabs stay usable.
    pub fn show_front_dialog(&mut self, tab: TabId) {
        let Some(id) = self.tabs.get(&tab).and_then(|t| t.dialogs.front().copied()) else {
            return;
        };
        let Some(rec) = self.dialogs.get_mut(&id) else {
            return;
        };
        if rec.shown {
            return;
        }
        rec.shown = true;
        let (window, show) = (rec.window, rec.show.clone());
        self.emit(window, Event::DialogShow(show));
    }

    fn on_fullscreen(&mut self, tab: TabId, fullscreen: bool) {
        let Some(t) = self.tabs.get(&tab) else {
            return;
        };
        let window = t.window;
        let origin = t
            .committed
            .as_ref()
            .map(|c| c.url.origin().ascii_serialization())
            .unwrap_or_default();
        if let Some(w) = self.windows.get_mut(&window) {
            w.fullscreen = if fullscreen {
                Some(tab)
            } else if w.fullscreen == Some(tab) {
                None
            } else {
                w.fullscreen
            };
        }
        self.emit(
            window,
            Event::FullscreenChanged(FullscreenChanged {
                tab_id: tab,
                fullscreen,
                origin,
            }),
        );
    }

    // -----------------------------------------------------------------------------------------
    // Failures

    fn on_renderer_failed(&mut self, tab: TabId, kind: RendererFailure) {
        match kind {
            RendererFailure::Crashed => {
                // The engine dropped the page's pending requests with the renderer.
                self.dismiss_dialogs(tab, None);
                self.dismiss_prompt(tab, None);
                self.update_tab(tab, |t| {
                    t.renderer = Renderer::Crashed;
                    t.loading = false;
                    t.nav = None;
                });
            }
            RendererFailure::Unresponsive => {
                self.update_tab(tab, |t| t.renderer = Renderer::Unresponsive);
            }
        }
    }

    /// A shared engine process failed: every view of the environment is lost. The views are
    /// re-created and reloaded at their last committed URLs, unless the environment already
    /// failed three times within five minutes; then recovery stops and every window offers a
    /// restart.
    fn on_environment_failed(&mut self, env: EnvKind) {
        let now = self.clock.monotonic_ms();
        let recover = match env {
            EnvKind::Content => self.content_failures.record(now),
            EnvKind::Chrome => self.chrome_failures.record(now),
        };
        let mut affected: Vec<TabId> = self
            .tabs
            .values()
            .filter(|t| t.env == env)
            .map(|t| t.id)
            .collect();
        affected.sort();
        for &tab in &affected {
            self.dismiss_dialogs(tab, None);
            self.dismiss_prompt(tab, None);
            if let Some(view) = self.tabs.get_mut(&tab).and_then(|t| t.view.take()) {
                self.forget_view(view);
            }
            if let Some(t) = self.tabs.get_mut(&tab) {
                t.nav = None;
                t.pending = None;
                t.loading = false;
                t.can_back = false;
                t.can_forward = false;
            }
        }
        let recreated = recover && self.engine.recreate_environment(env).is_ok();
        let mut stopped = !recreated;
        if recreated {
            for &tab in &affected {
                let before = self.info(tab);
                if self.recreate_view(tab).is_err() {
                    stopped = true;
                    if let Some(t) = self.tabs.get_mut(&tab) {
                        t.renderer = Renderer::Crashed;
                    }
                }
                self.publish(tab, before);
            }
        }
        if stopped {
            for &tab in &affected {
                self.update_tab(tab, |t| t.renderer = Renderer::Crashed);
            }
            self.broadcast(&Event::NoticeShow(NoticeShow {
                notice: NoticeKind::RecoveryStopped,
            }));
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn page_navigations_map_to_history_transitions() {
        assert_eq!(transition_for(NavCause::Link, true), Transition::Link);
        assert_eq!(transition_for(NavCause::Form, true), Transition::Form);
        assert_eq!(transition_for(NavCause::Reload, false), Transition::Reload);
        assert_eq!(transition_for(NavCause::Script, true), Transition::Link);
        assert_eq!(
            transition_for(NavCause::Script, false),
            Transition::Redirect
        );
        assert_eq!(
            transition_for(NavCause::BackForward, false),
            Transition::Other
        );
    }
}

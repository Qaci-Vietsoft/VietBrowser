//! Windows, tabs and starting navigations (tab-management, navigation, browser-shell windows).

use super::{
    Core, InterstitialRec, Output, ShellRequest, ViewOp, engine_error, env_for, not_found, view_key,
};
use crate::model::{ClosedTab, Overlay, PendingNav, Renderer, Tab, Window};
use crate::security::{host_key, https_upgrade};
use crate::settings::{NEW_TAB_URL, PrefsBackend};
use url::Url;
use vb_engine::{
    CertErrorKind, CreateView, DialogResponse, EngineHost, EnvKind, HostId, RequestId, ViewId,
};
use vb_protocol::{
    DialogDismissed, ErrorBody, ErrorCode, Event, ExternalSchemeDismissed, FullscreenChanged,
    InternalPage, InterstitialDismissed, InterstitialKind, InterstitialShow, NavError,
    NavErrorClass, NoticeKind, TabCreatedEvent, TabEvent, TabId, TabMovedEvent, WindowId,
};
use vb_security::events::SecurityEvent;
use vb_security::url_policy::{self, Decision, Frame, Initiator, internal_page, internal_url};
use vb_security::views::ViewRole;
use vb_storage::Transition;

impl<E: EngineHost, B: PrefsBackend> Core<E, B> {
    pub fn new_tab_url() -> Url {
        Url::parse(NEW_TAB_URL).expect("valid new tab URL")
    }

    /// The home page in effect (the new tab page by default).
    pub fn home_url(&self) -> Url {
        self.settings
            .get("general.homePage")
            .and_then(|v| v.as_str().and_then(|s| Url::parse(s).ok()))
            .unwrap_or_else(Self::new_tab_url)
    }

    pub fn log_blocked(&self, zone: &'static str, url: &str, reason: &'static str) {
        self.sink.record(SecurityEvent::NavigationBlocked {
            zone,
            target: url_policy::redact(url),
            reason,
        });
    }

    // -----------------------------------------------------------------------------------------
    // Windows

    /// Opens a window with one tab (the new tab page, or `url`) and asks the shell for the native
    /// window. When the tab cannot be created the window is not opened.
    pub fn open_window(&mut self, url: Option<Url>) -> Result<WindowId, ErrorBody> {
        let id = self.ids.window();
        self.windows.insert(
            id,
            Window {
                host: HostId(id.0),
                tabs: Vec::new(),
                active: None,
                fullscreen: None,
                seq: 0,
                chrome_views: Vec::new(),
                insets: None,
                size: None,
            },
        );
        self.outbox
            .push(Output::Shell(ShellRequest::OpenWindow(id)));
        let url = url.unwrap_or_else(Self::new_tab_url);
        if let Err(e) = self.create_tab(id, 0, url, Transition::Other, true, None) {
            self.windows.remove(&id);
            self.outbox
                .push(Output::Shell(ShellRequest::CloseWindow(id)));
            return Err(e);
        }
        Ok(id)
    }

    /// Asks every tab of the window to close (each may ask the user first); the window closes
    /// with its last tab.
    pub fn close_window(&mut self, window: WindowId) -> Result<(), ErrorBody> {
        let tabs = self.window(window)?.tabs.clone();
        if tabs.is_empty() {
            self.close_window_now(window);
        }
        for t in tabs {
            self.request_close(t);
        }
        Ok(())
    }

    fn close_window_now(&mut self, window: WindowId) {
        self.emit(window, Event::WindowClosing(vb_protocol::Empty {}));
        if let Some(w) = self.windows.remove(&window) {
            for key in w.chrome_views {
                self.view_ops.push(ViewOp::Unregister(key));
            }
        }
        self.outbox
            .push(Output::Shell(ShellRequest::CloseWindow(window)));
    }

    // -----------------------------------------------------------------------------------------
    // Creating, activating, moving

    /// Creates a view for `tab` in its environment and registers it.
    fn new_view(&mut self, tab: TabId, popup_for: Option<RequestId>) -> Result<ViewId, ErrorBody> {
        let t = self.tabs.get(&tab).ok_or_else(|| not_found("tab"))?;
        let (window, env, page) = (t.window, t.env, t.page);
        let host = self.window(window)?.host;
        let view = self
            .engine
            .create_view(CreateView {
                env,
                host,
                popup_for,
            })
            .map_err(|e| engine_error(&e))?;
        let role = match env {
            EnvKind::Chrome => ViewRole::Internal {
                window,
                tab,
                page: None,
            },
            EnvKind::Content => ViewRole::Content {
                window,
                tab,
                origin: String::new(),
            },
        };
        let _ = page;
        self.view_ops.push(ViewOp::Register(view_key(view), role));
        self.by_view.insert(view, tab);
        if let Some(t) = self.tabs.get_mut(&tab) {
            t.view = Some(view);
            t.renderer = Renderer::Running;
        }
        let active = self.windows.get(&window).and_then(|w| w.active) == Some(tab);
        if active {
            self.engine.set_visible(view, true);
        }
        Ok(view)
    }

    /// Releases the tab's view: the engine closes it and later events for it are dropped.
    pub fn release_view(&mut self, tab: TabId) {
        if let Some(view) = self.tabs.get_mut(&tab).and_then(|t| t.view.take()) {
            self.engine.close_view(view);
            self.forget_view(view);
        }
    }

    /// Forgets a view the engine already lost.
    pub fn forget_view(&mut self, view: ViewId) {
        self.by_view.remove(&view);
        self.view_ops.push(ViewOp::Unregister(view_key(view)));
    }

    /// Adds a tab with a new view at `index` of `window`. On failure no tab remains and the user
    /// is told (tab-management "new tab creation fails").
    fn add_tab(
        &mut self,
        window: WindowId,
        index: usize,
        page: Option<InternalPage>,
        activate: bool,
        opener: Option<TabId>,
        popup_for: Option<RequestId>,
    ) -> Result<TabId, ErrorBody> {
        self.window(window)?;
        let id = self.ids.tab();
        let mut tab = Tab::new(
            id,
            window,
            env_for(page),
            page.unwrap_or(InternalPage::NewTab),
        );
        tab.opener = opener;
        self.tabs.insert(id, tab);
        if let Err(e) = self.new_view(id, popup_for) {
            self.tabs.remove(&id);
            self.notice(window, NoticeKind::TabCreationFailed);
            return Err(e);
        }
        let w = self
            .windows
            .get_mut(&window)
            .ok_or_else(|| not_found("window"))?;
        let index = index.min(w.tabs.len());
        w.tabs.insert(index, id);
        let info = self.tabs.get(&id).map(Tab::info);
        if let Some(tab) = info {
            self.emit(
                window,
                Event::TabCreated(TabCreatedEvent {
                    tab,
                    index: u32::try_from(index).unwrap_or(u32::MAX),
                }),
            );
        }
        if activate || self.windows.get(&window).and_then(|w| w.active).is_none() {
            self.activate(id);
        }
        Ok(id)
    }

    /// Creates a tab at `index` and navigates it to `url` (the URL policy decides the
    /// environment).
    pub fn create_tab(
        &mut self,
        window: WindowId,
        index: usize,
        url: Url,
        transition: Transition,
        activate: bool,
        opener: Option<TabId>,
    ) -> Result<TabId, ErrorBody> {
        let page = match url_policy::decide_url(&url, Initiator::User, Frame::TopLevel) {
            Decision::Internal(p) => Some(p),
            Decision::Allow | Decision::External { .. } => None,
            Decision::Block(reason) => {
                self.log_blocked("chrome", url.as_str(), reason.as_str());
                return Err(ErrorBody::with_field(
                    ErrorCode::Validation,
                    "blocked by the URL policy",
                    "url",
                ));
            }
        };
        let tab = self.add_tab(window, index, page, activate, opener, None)?;
        self.navigate(tab, url, transition)?;
        Ok(tab)
    }

    /// Creates the tab for an allowed new-window request; the engine loads it.
    pub fn create_popup_tab(
        &mut self,
        window: WindowId,
        index: usize,
        request: RequestId,
        opener: TabId,
    ) -> Result<ViewId, ErrorBody> {
        let tab = self.add_tab(window, index, None, true, Some(opener), Some(request))?;
        self.tabs
            .get(&tab)
            .and_then(|t| t.view)
            .ok_or_else(|| not_found("view"))
    }

    /// Makes `tab` the active tab of its window: only its view is visible.
    pub fn activate(&mut self, tab: TabId) {
        let Some(window) = self.tabs.get(&tab).map(|t| t.window) else {
            return;
        };
        let Some(w) = self.windows.get(&window) else {
            return;
        };
        let old = w.active;
        if old == Some(tab) {
            return;
        }
        if let Some(old) = old {
            if self.windows.get(&window).and_then(|w| w.fullscreen) == Some(old)
                && let Some(v) = self.tabs.get(&old).and_then(|t| t.view)
            {
                self.engine.exit_fullscreen(v);
            }
            if let Some(v) = self.tabs.get(&old).and_then(|t| t.view) {
                self.engine.set_visible(v, false);
            }
        }
        if let Some(w) = self.windows.get_mut(&window) {
            w.active = Some(tab);
        }
        if let Some(v) = self.tabs.get(&tab).and_then(|t| t.view) {
            self.engine.set_visible(v, true);
        }
        self.emit(window, Event::TabActivated(TabEvent { tab_id: tab }));
    }

    /// Moves a tab within its window; the active tab is unchanged.
    pub fn move_tab(&mut self, tab: TabId, to: usize) -> Result<(), ErrorBody> {
        let window = self.tabs.get(&tab).ok_or_else(|| not_found("tab"))?.window;
        let w = self
            .windows
            .get_mut(&window)
            .ok_or_else(|| not_found("window"))?;
        if to >= w.tabs.len() {
            return Err(ErrorBody::with_field(
                ErrorCode::Validation,
                "must be less than the number of tabs",
                "toIndex",
            ));
        }
        let from = w
            .tabs
            .iter()
            .position(|t| *t == tab)
            .ok_or_else(|| not_found("tab"))?;
        if from == to {
            return Ok(());
        }
        let t = w.tabs.remove(from);
        w.tabs.insert(to, t);
        self.emit(
            window,
            Event::TabMoved(TabMovedEvent {
                tab_id: tab,
                to_index: u32::try_from(to).unwrap_or(u32::MAX),
            }),
        );
        Ok(())
    }

    // -----------------------------------------------------------------------------------------
    // Closing and reopening

    /// Asks the page whether it may close (a before-unload handler makes the engine ask the user
    /// through a browser-owned dialog); the tab closes when the engine approves. A tab without a
    /// running renderer closes at once.
    pub fn request_close(&mut self, tab: TabId) {
        let Some(t) = self.tabs.get_mut(&tab) else {
            return;
        };
        if t.closing {
            return;
        }
        match t.view {
            Some(view) if t.renderer == Renderer::Running => {
                t.closing = true;
                self.engine.request_close(view);
            }
            _ => self.finish_close(tab),
        }
    }

    /// Closes a tab: releases its view, records it for reopening, activates its right
    /// neighbour (or left, when it was rightmost), and closes the window with its last tab.
    pub fn finish_close(&mut self, tab: TabId) {
        let Some(index) = self.index_of(tab) else {
            return;
        };
        self.dismiss_dialogs(tab, None);
        self.dismiss_prompt(tab, None);
        self.dismiss_interstitial(tab);
        self.release_view(tab);
        let Some(t) = self.tabs.remove(&tab) else {
            return;
        };
        let window = t.window;
        if let Some(c) = &t.committed
            && c.url.as_str() != NEW_TAB_URL
        {
            self.closed.push(ClosedTab {
                url: c.url.clone(),
                title: c.title.clone(),
                window,
                index,
            });
        }
        let children: Vec<TabId> = self
            .tabs
            .values()
            .filter(|c| c.opener == Some(tab))
            .map(|c| c.id)
            .collect();
        for c in children {
            self.update_tab(c, |c| c.opener = None);
        }
        let Some(w) = self.windows.get_mut(&window) else {
            return;
        };
        w.tabs.retain(|x| *x != tab);
        let was_active = w.active == Some(tab);
        if was_active {
            w.active = None;
        }
        let next = if was_active {
            w.tabs
                .get(index)
                .or_else(|| index.checked_sub(1).and_then(|i| w.tabs.get(i)))
                .copied()
        } else {
            None
        };
        let was_fullscreen = w.fullscreen == Some(tab);
        if was_fullscreen {
            w.fullscreen = None;
        }
        let empty = w.tabs.is_empty();
        self.emit(window, Event::TabClosed(TabEvent { tab_id: tab }));
        if was_fullscreen {
            let origin = t
                .committed
                .as_ref()
                .map(|c| c.url.origin().ascii_serialization())
                .unwrap_or_default();
            self.emit(
                window,
                Event::FullscreenChanged(FullscreenChanged {
                    tab_id: tab,
                    fullscreen: false,
                    origin,
                }),
            );
        }
        if let Some(n) = next {
            self.activate(n);
        }
        if empty {
            self.close_window_now(window);
        }
    }

    /// Reopens the most recently closed tab of `window` (or of a window that no longer exists)
    /// at its previous position. Nothing to reopen is not an error.
    pub fn reopen_closed(&mut self, window: WindowId) -> Result<Option<TabId>, ErrorBody> {
        self.window(window)?;
        let open: Vec<WindowId> = self.windows.keys().copied().collect();
        let Some(closed) = self.closed.pop_for(window, |w| open.contains(&w)) else {
            return Ok(None);
        };
        self.create_tab(
            window,
            closed.index,
            closed.url,
            Transition::Other,
            true,
            None,
        )
        .map(Some)
    }

    // -----------------------------------------------------------------------------------------
    // Navigation

    /// Navigates `tab` to a URL the user asked for (omnibox, buttons, internal pages), applying
    /// the URL policy and HTTPS-first. Internal pages load in the privileged environment, web
    /// content in the content environment; a blocked URL shows the policy error page.
    pub fn navigate(
        &mut self,
        tab: TabId,
        url: Url,
        transition: Transition,
    ) -> Result<(), ErrorBody> {
        match url_policy::decide_url(&url, Initiator::User, Frame::TopLevel) {
            Decision::Allow => {
                let pending = match https_upgrade(&url, &self.https_exempt) {
                    Some(https) => (
                        https,
                        PendingNav {
                            transition,
                            upgraded_from: Some(url),
                        },
                    ),
                    None => (
                        url,
                        PendingNav {
                            transition,
                            upgraded_from: None,
                        },
                    ),
                };
                self.ensure_env(tab, EnvKind::Content, None)?;
                self.start_nav(tab, &pending.0, pending.1)
            }
            Decision::Internal(page) => {
                self.ensure_env(tab, EnvKind::Chrome, Some(page))?;
                let url = Url::parse(&internal_url(page)).unwrap_or(url);
                self.start_nav(
                    tab,
                    &url,
                    PendingNav {
                        transition,
                        upgraded_from: None,
                    },
                )
            }
            // The engine reports the external scheme back as a request, with the user's gesture.
            Decision::External { .. } => self.start_nav(
                tab,
                &url,
                PendingNav {
                    transition,
                    upgraded_from: None,
                },
            ),
            Decision::Block(reason) => {
                self.log_blocked("chrome", url.as_str(), reason.as_str());
                self.show_error(tab, url.to_string(), NavErrorClass::BlockedByPolicy);
                Ok(())
            }
        }
    }

    /// Hands a navigation to the engine; the pending entry tells the `NavigationStarting` handler
    /// how it was asked for.
    pub fn start_nav(
        &mut self,
        tab: TabId,
        url: &Url,
        pending: PendingNav,
    ) -> Result<(), ErrorBody> {
        let t = self.tabs.get_mut(&tab).ok_or_else(|| not_found("tab"))?;
        let view = t
            .view
            .ok_or_else(|| ErrorBody::new(ErrorCode::Engine, "the tab has no view"))?;
        t.pending = Some(pending);
        self.engine
            .navigate(view, url)
            .map_err(|e| engine_error(&e))
    }

    /// Moves a tab to `env` (a new view) when it is in the other environment.
    pub fn ensure_env(
        &mut self,
        tab: TabId,
        env: EnvKind,
        page: Option<InternalPage>,
    ) -> Result<(), ErrorBody> {
        let t = self.tabs.get(&tab).ok_or_else(|| not_found("tab"))?;
        if t.env == env && t.view.is_some() {
            return Ok(());
        }
        let before = self.info(tab);
        let (old_env, old_page, old_view) = (t.env, t.page, t.view);
        if let Some(t) = self.tabs.get_mut(&tab) {
            t.env = env;
            t.page = page.unwrap_or(InternalPage::NewTab);
            t.view = None;
        }
        match self.new_view(tab, None) {
            Ok(_) => {
                if let Some(old) = old_view {
                    self.engine.close_view(old);
                    self.forget_view(old);
                }
                if let Some(t) = self.tabs.get_mut(&tab) {
                    // Session history stays with the old view.
                    t.can_back = false;
                    t.can_forward = false;
                    t.nav = None;
                    t.loading = false;
                }
                self.publish(tab, before);
                Ok(())
            }
            Err(e) => {
                if let Some(t) = self.tabs.get_mut(&tab) {
                    t.env = old_env;
                    t.page = old_page;
                    t.view = old_view;
                }
                Err(e)
            }
        }
    }

    /// Re-creates the view of a tab whose view was lost and loads its last committed URL.
    pub fn recreate_view(&mut self, tab: TabId) -> Result<(), ErrorBody> {
        self.new_view(tab, None)?;
        self.reload_committed(tab)
    }

    /// Navigates again to the tab's last committed URL (or what it showed), as a reload.
    pub fn reload_committed(&mut self, tab: TabId) -> Result<(), ErrorBody> {
        let t = self.tabs.get(&tab).ok_or_else(|| not_found("tab"))?;
        let target = match (&t.committed, &t.overlay, t.env) {
            (Some(c), _, _) => c.url.clone(),
            (None, Some(Overlay::Error { url, .. } | Overlay::Interstitial { url, .. }), _) => {
                Url::parse(url).unwrap_or_else(|_| Self::new_tab_url())
            }
            (None, None, EnvKind::Chrome) => {
                Url::parse(&internal_url(t.page)).unwrap_or_else(|_| Self::new_tab_url())
            }
            (None, None, EnvKind::Content) => Self::new_tab_url(),
        };
        if internal_page(&target).is_some() {
            return self.navigate(tab, target, Transition::Reload);
        }
        self.start_nav(
            tab,
            &target,
            PendingNav {
                transition: Transition::Reload,
                upgraded_from: None,
            },
        )
    }

    // -----------------------------------------------------------------------------------------
    // Error pages, interstitials, dialogs and prompts

    /// Shows the error page for `url` (navigation "error pages"): the attempted URL stays in the
    /// omnibox and the security indicator is not secure.
    pub fn show_error(&mut self, tab: TabId, url: String, class: NavErrorClass) {
        self.dismiss_interstitial(tab);
        let Some(window) = self.tabs.get(&tab).map(|t| t.window) else {
            return;
        };
        self.update_tab(tab, |t| {
            t.loading = false;
            t.overlay = Some(Overlay::Error {
                url: url.clone(),
                class,
            });
        });
        self.emit(
            window,
            Event::NavError(NavError {
                tab_id: tab,
                url,
                error: class,
            }),
        );
    }

    /// Shows an interstitial in place of the tab's content.
    #[allow(clippy::too_many_arguments)]
    pub fn show_interstitial(
        &mut self,
        tab: TabId,
        kind: InterstitialKind,
        target: Url,
        error: Option<CertErrorKind>,
        can_proceed: bool,
        transition: Transition,
    ) {
        self.dismiss_interstitial(tab);
        let Some(window) = self.tabs.get(&tab).map(|t| t.window) else {
            return;
        };
        let id = self.ids.interstitial();
        let show = InterstitialShow {
            interstitial_id: id,
            tab_id: tab,
            kind,
            host: host_key(&target).unwrap_or_default(),
            error,
            can_proceed,
        };
        self.interstitials.insert(
            id,
            InterstitialRec {
                tab,
                window,
                show: show.clone(),
                target: target.clone(),
                transition,
            },
        );
        self.update_tab(tab, |t| {
            t.loading = false;
            t.overlay = Some(Overlay::Interstitial {
                id,
                url: target.to_string(),
                kind,
            });
        });
        self.emit(window, Event::InterstitialShow(show));
    }

    /// Drops the tab's interstitial record (the overlay itself is replaced by the caller).
    pub fn dismiss_interstitial(&mut self, tab: TabId) {
        let Some(Overlay::Interstitial { id, .. }) =
            self.tabs.get(&tab).and_then(|t| t.overlay.clone())
        else {
            return;
        };
        if let Some(rec) = self.interstitials.remove(&id) {
            self.emit(
                rec.window,
                Event::InterstitialDismissed(InterstitialDismissed {
                    interstitial_id: id,
                }),
            );
        }
    }

    /// Dismisses every dialog of the tab. `answer` cancels them in the engine first; `None` when
    /// the engine already dropped them (view closed, renderer or environment lost).
    pub fn dismiss_dialogs(&mut self, tab: TabId, answer: Option<bool>) {
        let ids: Vec<_> = match self.tabs.get_mut(&tab) {
            Some(t) => t.dialogs.drain(..).collect(),
            None => return,
        };
        for id in ids {
            let Some(rec) = self.dialogs.remove(&id) else {
                continue;
            };
            if let Some(accept) = answer {
                self.engine
                    .respond_dialog(rec.request, DialogResponse { accept, text: None });
            }
            if rec.shown {
                self.emit(
                    rec.window,
                    Event::DialogDismissed(DialogDismissed { dialog_id: id }),
                );
            }
        }
    }

    /// Dismisses the tab's external-application prompt; `answer` as for dialogs.
    pub fn dismiss_prompt(&mut self, tab: TabId, answer: Option<bool>) {
        let Some(id) = self.tabs.get_mut(&tab).and_then(|t| t.prompt.take()) else {
            return;
        };
        if let Some(rec) = self.prompts.remove(&id) {
            if let Some(launch) = answer {
                self.engine.respond_external_scheme(rec.request, launch);
            }
            self.emit(
                rec.window,
                Event::ExternalSchemeDismissed(ExternalSchemeDismissed { prompt_id: id }),
            );
        }
    }
}

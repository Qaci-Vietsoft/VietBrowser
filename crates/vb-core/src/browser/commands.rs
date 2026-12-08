//! Command handling: the router has authenticated the caller, validated the payload and checked
//! the grant matrix; these handlers check targets and carry the commands out.

use super::{Core, Output, ShellRequest, not_found, storage_error};
use crate::model::{Overlay, Renderer};
use crate::router::CommandHandler;
use crate::settings::PrefsBackend;
use serde_json::Value;
use url::Url;
use vb_engine::{DialogResponse, EngineHost};
use vb_protocol::{
    BrowsingDataClear, BrowsingDataCleared, Command, DialogKind, DialogRespond, ErrorBody,
    ErrorCode, Event, ExternalSchemeRespond, HistoryDelete, InterstitialAction, InterstitialKind,
    InterstitialRespond, NavOpen, SettingsChanged, SettingsValues, TabCreate, TabCreated, TabId,
    TopSites, WindowCreated, WindowId,
};
use vb_security::grants::readable_settings;
use vb_security::{CallerContext, Zone};
use vb_storage::Transition;

/// Serializes a command result.
macro_rules! to_value {
    ($v:expr $(,)?) => {
        serde_json::to_value($v)
            .map_err(|_| ErrorBody::new(ErrorCode::Engine, "result not serializable"))
    };
}

fn conflict(message: &str) -> ErrorBody {
    ErrorBody::new(ErrorCode::Conflict, message)
}

impl<E: EngineHost, B: PrefsBackend> CommandHandler for Core<E, B> {
    fn handle(&mut self, ctx: &CallerContext, command: Command) -> Result<Value, ErrorBody> {
        use Command as C;
        match command {
            C::WindowNew(_) => {
                let window_id = self.open_window(None)?;
                to_value!(&WindowCreated { window_id })
            }
            C::WindowClose(r) => self.close_window(r.window_id).map(|()| Value::Null),
            C::WindowSnapshot(r) => to_value!(
                &self
                    .snapshot(r.window_id)
                    .ok_or_else(|| not_found("window"))?,
            ),
            C::TabCreate(p) => self.tab_create(p),
            C::TabClose(r) => {
                let tab = self.tab_in(r.window_id, r.tab_id)?;
                self.request_close(tab);
                Ok(Value::Null)
            }
            C::TabActivate(r) => {
                let tab = self.tab_in(r.window_id, r.tab_id)?;
                self.activate(tab);
                Ok(Value::Null)
            }
            C::TabMove(p) => {
                let tab = self.tab_in(p.window_id, p.tab_id)?;
                self.move_tab(tab, p.to_index as usize)
                    .map(|()| Value::Null)
            }
            C::TabReopenClosed(r) => match self.reopen_closed(r.window_id)? {
                Some(tab_id) => to_value!(&TabCreated { tab_id }),
                None => Ok(Value::Null),
            },
            C::NavOpen(p) => self.nav_open(ctx, p),
            C::NavBack(r) => {
                let tab = self.own_tab(ctx, r.window_id, Some(r.tab_id))?;
                self.back(tab).map(|()| Value::Null)
            }
            C::NavForward(r) => {
                let tab = self.own_tab(ctx, r.window_id, Some(r.tab_id))?;
                if let Some(v) = self.tabs.get(&tab).and_then(|t| t.view) {
                    self.set_pending(tab, Transition::Other);
                    self.engine.go_forward(v);
                }
                Ok(Value::Null)
            }
            C::NavReload(p) => {
                let tab = self.own_tab(ctx, p.window_id, Some(p.tab_id))?;
                self.reload(tab, p.bypass_cache).map(|()| Value::Null)
            }
            C::NavStop(r) => {
                let tab = self.own_tab(ctx, r.window_id, Some(r.tab_id))?;
                if let Some(v) = self.tabs.get(&tab).and_then(|t| t.view) {
                    self.engine.stop(v);
                }
                Ok(Value::Null)
            }
            C::NavHome(r) => {
                let tab = self.own_tab(ctx, r.window_id, Some(r.tab_id))?;
                let home = self.home_url();
                self.navigate(tab, home, Transition::Other)
                    .map(|()| Value::Null)
            }
            C::OmniboxQuery(p) => {
                self.own_tab(ctx, p.window_id, Some(p.tab_id))?;
                self.omnibox_query(p)
            }
            C::OmniboxSubmit(p) => {
                self.own_tab(ctx, p.window_id, Some(p.tab_id))?;
                self.omnibox_submit(p)
            }
            C::OmniboxRevert(r) => {
                self.own_tab(ctx, r.window_id, Some(r.tab_id))?;
                self.omnibox_revert(r.window_id, r.tab_id)
            }
            C::OmniboxRemoveSuggestion(p) => self.remove_suggestion(&p.url),
            C::LayoutSetContentInsets(p) => {
                let window = p.window_id;
                self.windows
                    .get_mut(&window)
                    .ok_or_else(|| not_found("window"))?
                    .insets = Some(p);
                self.apply_bounds(window);
                Ok(Value::Null)
            }
            C::FocusContent(r) => {
                // The web view of the active tab; nothing to focus when it was lost with its
                // environment (the chrome then shows a failure page of its own).
                let tab = self.active_tab(r.window_id)?;
                if let Some(v) = self.tabs.get(&tab).and_then(|t| t.view) {
                    self.engine.focus_view(v);
                }
                Ok(Value::Null)
            }
            C::AppRestart(_) => {
                self.outbox.push(Output::Shell(ShellRequest::Restart));
                Ok(Value::Null)
            }
            C::FullscreenExit(r) => {
                let tab = self.window(r.window_id)?.fullscreen;
                if let Some(v) = tab.and_then(|t| self.tabs.get(&t)).and_then(|t| t.view) {
                    self.engine.exit_fullscreen(v);
                }
                Ok(Value::Null)
            }
            C::DialogRespond(p) => self.respond_dialog(ctx, p),
            C::InterstitialRespond(p) => self.respond_interstitial(ctx, p),
            C::ExternalSchemeRespond(p) => self.respond_external(ctx, p),
            C::HistoryQuery(p) => {
                self.flush_visits()?;
                let page = self
                    .history
                    .query(p.text.as_deref(), p.before, p.limit)
                    .map_err(|e| storage_error(&e))?;
                to_value!(&page)
            }
            C::HistoryDelete(p) => self.history_delete(p),
            C::HistoryTop(p) => {
                self.flush_visits()?;
                let sites = self
                    .history
                    .top_sites(p.limit)
                    .map_err(|e| storage_error(&e))?;
                to_value!(&TopSites { sites })
            }
            C::SettingsGet(p) => {
                let keys = if p.keys.is_empty() {
                    readable_settings(ctx).map_or_else(Vec::new, |subset| {
                        subset.iter().map(|k| (*k).to_owned()).collect()
                    })
                } else {
                    p.keys
                };
                let settings = self.settings.entries(&keys)?;
                to_value!(&SettingsValues { settings })
            }
            C::SettingsSet(p) => {
                if let Some(change) = self.settings.set(&p.key, p.value, p.confirmed)? {
                    self.setting_changed(change);
                }
                Ok(Value::Null)
            }
            C::SettingsReset(p) => {
                for change in self.settings.reset_section(&p.section)? {
                    self.setting_changed(change);
                }
                Ok(Value::Null)
            }
            C::BrowsingDataClear(p) => self.clear_browsing_data(p),
        }
    }
}

impl<E: EngineHost, B: PrefsBackend> Core<E, B> {
    /// The tab a command targets: `tab` (default: the caller's own tab for an internal page,
    /// else the window's active tab). Internal pages may target only their own tab.
    fn own_tab(
        &self,
        ctx: &CallerContext,
        window: WindowId,
        tab: Option<TabId>,
    ) -> Result<TabId, ErrorBody> {
        let target = match (tab, ctx.zone, ctx.tab_id) {
            (Some(t), _, _) => t,
            (None, Zone::Internal, Some(own)) => own,
            (None, _, _) => self.active_tab(window)?,
        };
        if ctx.zone == Zone::Internal && ctx.tab_id != Some(target) {
            return Err(ErrorBody::new(
                ErrorCode::Unauthorized,
                "an internal page may only target its own tab",
            ));
        }
        self.tab_in(window, target)
    }

    fn tab_create(&mut self, p: TabCreate) -> Result<Value, ErrorBody> {
        let window = p.window_id;
        let after = match p.after_tab_id {
            Some(t) => Some(self.tab_in(window, t)?),
            None => self.window(window)?.active,
        };
        let index = after.and_then(|t| self.index_of(t)).map_or_else(
            || self.windows.get(&window).map_or(0, |w| w.tabs.len()),
            |i| i + 1,
        );
        let url = match &p.url {
            Some(u) => Url::parse(u.trim()).map_err(|_| {
                ErrorBody::with_field(ErrorCode::Validation, "must be an absolute URL", "url")
            })?,
            None => Self::new_tab_url(),
        };
        let tab_id = self.create_tab(window, index, url, Transition::Typed, true, None)?;
        to_value!(&TabCreated { tab_id })
    }

    fn nav_open(&mut self, ctx: &CallerContext, p: NavOpen) -> Result<Value, ErrorBody> {
        let tab = self.own_tab(ctx, p.window_id, p.tab_id)?;
        let url = Url::parse(p.url.trim()).map_err(|_| {
            ErrorBody::with_field(ErrorCode::Validation, "must be an absolute URL", "url")
        })?;
        // From the chrome, the user chose the URL; from an internal page, they followed a link.
        let transition = if ctx.zone == Zone::Internal {
            Transition::Link
        } else {
            Transition::Typed
        };
        self.open_in(p.window_id, tab, url, transition, p.disposition)?;
        Ok(Value::Null)
    }

    fn back(&mut self, tab: TabId) -> Result<(), ErrorBody> {
        let t = self.tabs.get(&tab).ok_or_else(|| not_found("tab"))?;
        if t.overlay.is_some() && t.committed.is_some() {
            // From an error page or interstitial, back returns to the committed document.
            self.dismiss_interstitial(tab);
            self.update_tab(tab, |t| t.overlay = None);
            return Ok(());
        }
        if let Some(v) = t.view {
            self.set_pending(tab, Transition::Other);
            self.engine.go_back(v);
        }
        Ok(())
    }

    /// Records how the next engine-started navigation of the tab counts in history.
    fn set_pending(&mut self, tab: TabId, transition: Transition) {
        if let Some(t) = self.tabs.get_mut(&tab) {
            t.pending = Some(crate::model::PendingNav {
                transition,
                upgraded_from: None,
            });
        }
    }

    /// Reload, retry after an error page, or recovery after a renderer failure.
    fn reload(&mut self, tab: TabId, bypass_cache: bool) -> Result<(), ErrorBody> {
        let t = self.tabs.get(&tab).ok_or_else(|| not_found("tab"))?;
        let Some(view) = t.view else {
            // The view was lost with its environment.
            return self.recreate_view(tab);
        };
        match (t.renderer, &t.overlay) {
            (Renderer::Crashed, _) => self.reload_committed(tab),
            (Renderer::Unresponsive, _) => {
                self.engine.terminate_renderer(view);
                if let Some(t) = self.tabs.get_mut(&tab) {
                    t.renderer = Renderer::Running;
                }
                self.reload_committed(tab)
            }
            (Renderer::Running, Some(Overlay::Error { url, .. })) => {
                // Retry the attempted URL.
                let url = Url::parse(url).map_err(|_| not_found("url"))?;
                self.navigate(tab, url, Transition::Reload)
            }
            (Renderer::Running, Some(Overlay::Interstitial { .. })) => {
                let target = match &t.overlay {
                    Some(Overlay::Interstitial { url, .. }) => Url::parse(url).ok(),
                    _ => None,
                };
                match target {
                    Some(u) => self.navigate(tab, u, Transition::Reload),
                    None => Ok(()),
                }
            }
            (Renderer::Running, None) => {
                self.set_pending(tab, Transition::Reload);
                self.engine.reload(view, bypass_cache);
                Ok(())
            }
        }
    }

    fn respond_dialog(
        &mut self,
        ctx: &CallerContext,
        p: DialogRespond,
    ) -> Result<Value, ErrorBody> {
        let rec = self
            .dialogs
            .get(&p.dialog_id)
            .filter(|d| Some(d.window) == ctx.window_id)
            .ok_or_else(|| not_found("dialog"))?;
        if !rec.shown {
            return Err(conflict("dialog is not shown yet"));
        }
        let (tab, request, kind) = (rec.tab, rec.request, rec.show.kind);
        self.dialogs.remove(&p.dialog_id);
        if let Some(t) = self.tabs.get_mut(&tab) {
            t.dialogs.retain(|d| *d != p.dialog_id);
            if kind == DialogKind::BeforeUnload && !p.accept {
                // Stay on the page: the close is cancelled.
                t.closing = false;
            }
        }
        let text = if kind == DialogKind::Prompt && p.accept {
            p.text
        } else {
            None
        };
        self.engine.respond_dialog(
            request,
            DialogResponse {
                accept: p.accept,
                text,
            },
        );
        self.show_front_dialog(tab);
        Ok(Value::Null)
    }

    fn respond_interstitial(
        &mut self,
        ctx: &CallerContext,
        p: InterstitialRespond,
    ) -> Result<Value, ErrorBody> {
        let rec = self
            .interstitials
            .get(&p.interstitial_id)
            .filter(|i| Some(i.window) == ctx.window_id)
            .ok_or_else(|| not_found("interstitial"))?;
        let (tab, kind, target, transition, can_proceed) = (
            rec.tab,
            rec.show.kind,
            rec.target.clone(),
            rec.transition,
            rec.show.can_proceed,
        );
        match p.action {
            InterstitialAction::GoBack => {
                self.dismiss_interstitial(tab);
                self.interstitials.remove(&p.interstitial_id);
                let fresh = self.tabs.get(&tab).is_some_and(|t| t.committed.is_none());
                self.update_tab(tab, |t| t.overlay = None);
                if fresh {
                    // Nothing to go back to: the new tab page.
                    self.navigate(tab, Self::new_tab_url(), Transition::Other)?;
                }
            }
            InterstitialAction::Proceed => {
                if !can_proceed {
                    return Err(conflict("this interstitial cannot be bypassed"));
                }
                self.dismiss_interstitial(tab);
                self.interstitials.remove(&p.interstitial_id);
                self.update_tab(tab, |t| t.overlay = None);
                let host = crate::security::host_key(&target).unwrap_or_default();
                match kind {
                    InterstitialKind::CertificateError => {
                        // For this host, for this session only.
                        self.cert_bypass.insert(host.clone());
                        self.engine.allow_certificate(&host);
                    }
                    InterstitialKind::HttpsFirst => {
                        // Not upgraded again for the rest of the session.
                        self.https_exempt.insert(host);
                    }
                }
                self.navigate(tab, target, transition)?;
            }
        }
        Ok(Value::Null)
    }

    fn respond_external(
        &mut self,
        ctx: &CallerContext,
        p: ExternalSchemeRespond,
    ) -> Result<Value, ErrorBody> {
        let rec = self
            .prompts
            .remove(&p.prompt_id)
            .filter(|r| Some(r.window) == ctx.window_id);
        let Some(rec) = rec else {
            return Err(not_found("prompt"));
        };
        if let Some(t) = self.tabs.get_mut(&rec.tab) {
            t.prompt = None;
        }
        // The application is launched only on confirmation.
        self.engine.respond_external_scheme(rec.request, p.allow);
        Ok(Value::Null)
    }

    fn history_delete(&mut self, p: HistoryDelete) -> Result<Value, ErrorBody> {
        // Buffered visits are written first so that they are deleted too.
        self.flush_visits()?;
        let now = self.clock.unix_ms();
        let result = match (&p.ids, &p.host, p.range) {
            (Some(ids), _, _) => self.history.delete_visits(ids),
            (_, Some(host), _) => self.history.delete_host(host),
            (_, _, Some(range)) => self.history.delete_time_range(range, now),
            _ => return Err(ErrorBody::new(ErrorCode::Validation, "nothing to delete")),
        };
        result.map_err(|e| {
            let mut body = storage_error(&e);
            if p.host.is_some() && body.code == ErrorCode::Validation {
                body.field = Some("host".into());
            }
            body
        })?;
        self.broadcast(&Event::HistoryChanged(vb_protocol::Empty {}));
        Ok(Value::Null)
    }

    fn clear_browsing_data(&mut self, p: BrowsingDataClear) -> Result<Value, ErrorBody> {
        let now = self.clock.unix_ms();
        if p.kinds.history {
            self.flush_visits()?;
            self.history
                .delete_time_range(p.range, now)
                .map_err(|e| storage_error(&e))?;
            self.broadcast(&Event::HistoryChanged(vb_protocol::Empty {}));
        }
        let done = BrowsingDataCleared {
            kinds: p.kinds,
            range: p.range,
        };
        if p.kinds.cookies || p.kinds.cache {
            let since = p.range.duration_ms().map(|d| now.saturating_sub(d));
            let request = self.engine.clear_browsing_data(p.kinds, since);
            self.data_clears.insert(request, done);
        } else {
            self.broadcast(&Event::BrowsingDataCleared(done));
        }
        Ok(Value::Null)
    }

    /// Applies a changed setting and tells every window (browser-settings "change notification").
    fn setting_changed(&mut self, change: SettingsChanged) {
        match change.key.as_str() {
            "general.language" | "general.contentLanguages" => self.push_languages(),
            "privacy.reputationChecking" => self.push_reputation(),
            _ => {}
        }
        self.broadcast(&Event::SettingsChanged(change));
    }
}

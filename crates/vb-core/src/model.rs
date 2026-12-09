//! The in-memory browser state (design D8): windows, tabs, and the closed-tab list. The chrome's
//! view of a tab ([`TabInfo`]) is computed from this state; `tab.updated` events are the
//! difference between two computed views, so the UI never derives state on its own.

use std::collections::VecDeque;
use url::Url;
use vb_engine::{CertificateInfo, EnvKind, HostId, NavId, ViewId};
use vb_protocol::{
    BlockedPermission, ContentInsets, DialogId, InternalPage, InterstitialId, InterstitialKind,
    LoadState, NavErrorClass, PromptId, QueryId, SecurityState, TabId, TabInfo, TabKind, TabUpdate,
    UrlDisplay, WindowId,
};
use vb_security::views::ViewKey;
use vb_storage::Transition;

/// Closed tabs kept for reopening (tab-management: at least 25).
pub const CLOSED_TABS: usize = 25;

/// A browser window.
#[derive(Debug)]
pub(crate) struct Window {
    pub host: HostId,
    pub tabs: Vec<TabId>,
    pub active: Option<TabId>,
    pub fullscreen: Option<TabId>,
    pub seq: u64,
    /// Chrome and overlay views registered for the window, unregistered when it closes.
    pub chrome_views: Vec<ViewKey>,
    pub insets: Option<ContentInsets>,
    pub size: Option<(f64, f64)>,
}

/// The document committed in a tab.
#[derive(Debug, Clone, PartialEq)]
pub(crate) struct Committed {
    pub url: Url,
    pub title: String,
    pub favicon: Option<String>,
    pub security: SecurityState,
    pub certificate: Option<CertificateInfo>,
}

/// What the tab shows in place of its committed document.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) enum Overlay {
    /// A navigation error page for the attempted URL.
    Error { url: String, class: NavErrorClass },
    /// An interstitial for the attempted URL.
    Interstitial {
        id: InterstitialId,
        url: String,
        kind: InterstitialKind,
    },
}

/// The renderer state as reported by the engine.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum Renderer {
    Running,
    Crashed,
    Unresponsive,
}

/// How the next navigation the core starts in a tab was asked for.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) struct PendingNav {
    pub transition: Transition,
    /// The `http` URL the user asked for when the core tries `https` first.
    pub upgraded_from: Option<Url>,
}

/// A navigation in progress (allowed by the core, not yet completed).
#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) struct ActiveNav {
    pub id: NavId,
    pub url: Url,
    pub transition: Transition,
    pub upgraded_from: Option<Url>,
    pub committed: bool,
}

/// A tab.
#[derive(Debug)]
pub(crate) struct Tab {
    pub id: TabId,
    pub window: WindowId,
    pub env: EnvKind,
    /// The engine view; `None` after its environment was lost and not recreated.
    pub view: Option<ViewId>,
    /// The internal page of a tab in the chrome environment.
    pub page: InternalPage,
    pub committed: Option<Committed>,
    pub overlay: Option<Overlay>,
    pub loading: bool,
    pub renderer: Renderer,
    pub can_back: bool,
    pub can_forward: bool,
    pub blocked: Vec<BlockedPermission>,
    pub popup_blocked: bool,
    pub draft: Option<String>,
    pub opener: Option<TabId>,
    pub nav: Option<ActiveNav>,
    pub pending: Option<PendingNav>,
    /// Dialogs of this tab, front first; only the front one is shown.
    pub dialogs: VecDeque<DialogId>,
    pub prompt: Option<PromptId>,
    /// A close was requested and is waiting for the page's before-unload answer.
    pub closing: bool,
    /// The latest omnibox query; older answers are dropped.
    pub latest_query: Option<QueryId>,
    /// Input whose inline completion the user removed; not completed again.
    pub inline_suppressed: Option<String>,
}

impl Tab {
    pub fn new(id: TabId, window: WindowId, env: EnvKind, page: InternalPage) -> Self {
        Tab {
            id,
            window,
            env,
            view: None,
            page,
            committed: None,
            overlay: None,
            loading: false,
            renderer: Renderer::Running,
            can_back: false,
            can_forward: false,
            blocked: Vec::new(),
            popup_blocked: false,
            draft: None,
            opener: None,
            nav: None,
            pending: None,
            dialogs: VecDeque::new(),
            prompt: None,
            closing: false,
            latest_query: None,
            inline_suppressed: None,
        }
    }

    pub fn kind(&self) -> TabKind {
        match self.env {
            EnvKind::Content => TabKind::Web,
            EnvKind::Chrome => TabKind::Internal(self.page),
        }
    }

    /// The URL shown for the tab: the attempted URL on an error page or interstitial, otherwise
    /// the committed URL (never a pending one).
    pub fn shown_url(&self) -> String {
        match &self.overlay {
            Some(Overlay::Error { url, .. } | Overlay::Interstitial { url, .. }) => url.clone(),
            None => self
                .committed
                .as_ref()
                .map(|c| c.url.to_string())
                .unwrap_or_default(),
        }
    }

    fn title(&self) -> String {
        let page_title = match (&self.overlay, &self.committed) {
            (None, Some(c)) => c.title.trim(),
            _ => "",
        };
        if !page_title.is_empty() {
            return page_title.to_owned();
        }
        // No title: the host (tab-management "missing title").
        let url = self.shown_url();
        match Url::parse(&url) {
            Ok(u) => match u.host_str() {
                Some(h) => vb_omnibox::display_host(h),
                None => url,
            },
            Err(_) => url,
        }
    }

    fn security(&self) -> SecurityState {
        match &self.overlay {
            Some(Overlay::Error { .. }) => SecurityState::Neutral,
            Some(Overlay::Interstitial {
                kind: InterstitialKind::CertificateError,
                ..
            }) => SecurityState::BrokenHttps,
            Some(Overlay::Interstitial { .. }) => SecurityState::NotSecure,
            None => self
                .committed
                .as_ref()
                .map_or(SecurityState::Neutral, |c| c.security),
        }
    }

    fn load(&self) -> LoadState {
        match self.renderer {
            Renderer::Crashed => LoadState::Crashed,
            Renderer::Unresponsive => LoadState::Unresponsive,
            Renderer::Running if self.loading => LoadState::Loading,
            Renderer::Running if self.overlay.is_some() => LoadState::Failed,
            Renderer::Running => LoadState::Idle,
        }
    }

    /// The chrome's view of the tab.
    pub fn info(&self) -> TabInfo {
        let url = self.shown_url();
        TabInfo {
            tab_id: self.id,
            kind: self.kind(),
            display: url_display(&url),
            url,
            title: self.title(),
            favicon_url: match &self.overlay {
                None => self.committed.as_ref().and_then(|c| c.favicon.clone()),
                Some(_) => None,
            },
            load: self.load(),
            // From an error page, back returns to the committed document.
            can_back: self.can_back || (self.overlay.is_some() && self.committed.is_some()),
            can_forward: self.can_forward,
            security: self.security(),
            // Shown only with the committed document, like its security state.
            certificate: match &self.overlay {
                None => self.committed.as_ref().and_then(|c| c.certificate.clone()),
                Some(_) => None,
            },
            blocked: self.blocked.clone(),
            popup_blocked: self.popup_blocked,
            omnibox_draft: self.draft.clone(),
            opener_tab_id: self.opener,
        }
    }
}

/// How the omnibox shows the host of `url`, from the host display policy of `vb-omnibox`
/// (Unicode unless confusable, and the registrable domain to emphasize); `None` for URLs
/// without a host (`about:blank`, `data:`, local files).
pub(crate) fn url_display(url: &str) -> Option<UrlDisplay> {
    let parsed = Url::parse(url).ok()?;
    let host = parsed.host_str().filter(|h| !h.is_empty())?;
    Some(UrlDisplay {
        host: vb_omnibox::display_host(host),
        registrable_domain: vb_omnibox::registrable_domain(host),
    })
}

/// The fields of `after` that differ from `before`. `display` is sent with every change of
/// `url` (`null` when the new URL has none), so that the UI never keeps the display form of
/// another URL. Certificate details are not part of `tab.updated` (`security.state` carries
/// them).
pub(crate) fn diff(before: &TabInfo, after: &TabInfo) -> TabUpdate {
    fn changed<T: Clone + PartialEq>(a: &T, b: &T) -> Option<T> {
        (a != b).then(|| b.clone())
    }
    TabUpdate {
        tab_id: after.tab_id,
        url: changed(&before.url, &after.url),
        display: (before.url != after.url || before.display != after.display)
            .then(|| after.display.clone()),
        title: changed(&before.title, &after.title),
        favicon_url: changed(&before.favicon_url, &after.favicon_url),
        kind: changed(&before.kind, &after.kind),
        load: changed(&before.load, &after.load),
        can_back: changed(&before.can_back, &after.can_back),
        can_forward: changed(&before.can_forward, &after.can_forward),
        security: changed(&before.security, &after.security),
        blocked: changed(&before.blocked, &after.blocked),
        popup_blocked: changed(&before.popup_blocked, &after.popup_blocked),
        omnibox_draft: changed(&before.omnibox_draft, &after.omnibox_draft),
        opener_tab_id: changed(&before.opener_tab_id, &after.opener_tab_id),
    }
}

/// A closed tab that can be reopened.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) struct ClosedTab {
    pub url: Url,
    pub title: String,
    pub window: WindowId,
    pub index: usize,
}

/// The most recently closed tabs, oldest first.
#[derive(Debug, Default)]
pub(crate) struct ClosedTabs {
    entries: VecDeque<ClosedTab>,
}

impl ClosedTabs {
    pub fn push(&mut self, closed: ClosedTab) {
        if self.entries.len() == CLOSED_TABS {
            self.entries.pop_front();
        }
        self.entries.push_back(closed);
    }

    /// Takes the most recent tab closed in `window`, or else in a window that no longer exists.
    pub fn pop_for(
        &mut self,
        window: WindowId,
        exists: impl Fn(WindowId) -> bool,
    ) -> Option<ClosedTab> {
        let i = self
            .entries
            .iter()
            .rposition(|c| c.window == window)
            .or_else(|| self.entries.iter().rposition(|c| !exists(c.window)))?;
        self.entries.remove(i)
    }

    #[cfg(test)]
    pub fn len(&self) -> usize {
        self.entries.len()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn closed(n: usize, window: u32) -> ClosedTab {
        ClosedTab {
            url: Url::parse(&format!("https://site{n}.example/")).unwrap(),
            title: String::new(),
            window: WindowId(window),
            index: 0,
        }
    }

    #[test]
    fn closed_list_keeps_the_latest_twenty_five() {
        let mut c = ClosedTabs::default();
        for n in 0..30 {
            c.push(closed(n, 1));
        }
        assert_eq!(c.len(), CLOSED_TABS);
        let mut reopened = Vec::new();
        while let Some(t) = c.pop_for(WindowId(1), |_| true) {
            reopened.push(t.url.host_str().unwrap().to_owned());
        }
        assert_eq!(reopened.len(), 25);
        assert_eq!(reopened[0], "site29.example");
        assert_eq!(reopened[24], "site5.example");
    }

    #[test]
    fn reopen_prefers_the_window_then_closed_windows() {
        let mut c = ClosedTabs::default();
        c.push(closed(1, 1));
        c.push(closed(2, 2));
        c.push(closed(3, 3));
        // Window 3 is open: its tab is not taken by window 1.
        let exists = |w: WindowId| w != WindowId(2);
        assert_eq!(
            c.pop_for(WindowId(1), exists).unwrap().url.as_str(),
            "https://site1.example/"
        );
        assert_eq!(
            c.pop_for(WindowId(1), exists).unwrap().url.as_str(),
            "https://site2.example/"
        );
        assert_eq!(c.pop_for(WindowId(1), exists), None);
    }

    #[test]
    fn missing_title_shows_the_host() {
        let mut t = Tab::new(
            TabId(1),
            WindowId(1),
            EnvKind::Content,
            InternalPage::NewTab,
        );
        t.committed = Some(Committed {
            url: Url::parse("https://tênmiền.vn/a").unwrap(),
            title: "  ".into(),
            favicon: None,
            security: SecurityState::Secure,
            certificate: None,
        });
        assert_eq!(t.info().title, "tênmiền.vn");
        t.committed.as_mut().unwrap().title = "Trang chủ".into();
        assert_eq!(t.info().title, "Trang chủ");
    }

    #[test]
    fn diff_lists_only_changed_fields() {
        let mut t = Tab::new(
            TabId(1),
            WindowId(1),
            EnvKind::Content,
            InternalPage::NewTab,
        );
        let before = t.info();
        t.loading = true;
        t.draft = Some("abc".into());
        let d = diff(&before, &t.info());
        assert_eq!(d.load, Some(LoadState::Loading));
        assert_eq!(d.omnibox_draft, Some(Some("abc".into())));
        assert_eq!(d.url, None);
        assert_eq!(d.display, None);
        assert!(diff(&t.info(), &t.info()).is_empty());
    }

    #[test]
    fn display_comes_with_every_url_change() {
        let mut t = Tab::new(
            TabId(1),
            WindowId(1),
            EnvKind::Content,
            InternalPage::NewTab,
        );
        let commit = |t: &mut Tab, u: &str| {
            t.committed = Some(Committed {
                url: Url::parse(u).unwrap(),
                title: String::new(),
                favicon: None,
                security: SecurityState::Secure,
                certificate: None,
            });
        };
        let before = t.info();
        assert_eq!(before.display, None);
        commit(&mut t, "https://accounts.example.com.vn/login?x=1");
        let display = UrlDisplay {
            host: "accounts.example.com.vn".into(),
            registrable_domain: Some("example.com.vn".into()),
        };
        assert_eq!(
            diff(&before, &t.info()).display,
            Some(Some(display.clone()))
        );
        // Same host, another path: the display form is sent again with the new URL.
        let before = t.info();
        commit(&mut t, "https://accounts.example.com.vn/other");
        let d = diff(&before, &t.info());
        assert!(d.url.is_some());
        assert_eq!(d.display, Some(Some(display)));
        // A URL without a host clears it.
        let before = t.info();
        commit(&mut t, "about:blank");
        assert_eq!(diff(&before, &t.info()).display, Some(None));
        // Other changes do not carry it.
        let before = t.info();
        t.loading = true;
        assert_eq!(diff(&before, &t.info()).display, None);
    }

    #[test]
    fn certificate_is_shown_only_with_the_committed_document() {
        let mut t = Tab::new(
            TabId(1),
            WindowId(1),
            EnvKind::Content,
            InternalPage::NewTab,
        );
        let cert = CertificateInfo {
            subject: "CN=example.com".into(),
            issuer: "CN=Test CA".into(),
            valid_from_ms: 0,
            valid_to_ms: 1,
            sha256_fingerprint: "AA:BB".into(),
        };
        t.committed = Some(Committed {
            url: Url::parse("https://example.com/").unwrap(),
            title: String::new(),
            favicon: None,
            security: SecurityState::Secure,
            certificate: Some(cert.clone()),
        });
        let before = t.info();
        assert_eq!(before.certificate, Some(cert));
        t.overlay = Some(Overlay::Error {
            url: "https://example.com/missing".into(),
            class: NavErrorClass::TimedOut,
        });
        let after = t.info();
        assert_eq!(after.certificate, None);
        // `tab.updated` never carries certificate details.
        let d = diff(&before, &after);
        assert_eq!(d.security, Some(SecurityState::Neutral));
        let json = serde_json::to_value(&d).unwrap();
        assert!(json.get("certificate").is_none(), "{json}");
    }
}

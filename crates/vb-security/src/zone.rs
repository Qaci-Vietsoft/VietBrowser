//! Trust zones (design D5) and the caller context derived for each message.

use vb_protocol::{InternalPage, TabId, WindowId};

/// The trust zone of an executable surface.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Zone {
    /// Z0: the native core. Never a caller of the command router.
    Core,
    /// Z1: the browser chrome webview of a window.
    Chrome,
    /// Z1: an overlay view (suggestions, menu, popovers) drawn above content.
    Overlay,
    /// Z2: an internal page served from the internal scheme in the privileged environment.
    Internal,
    /// Z3: untrusted web content.
    Content,
}

impl Zone {
    /// Short name used in security logs.
    pub fn as_str(self) -> &'static str {
        match self {
            Zone::Core => "core",
            Zone::Chrome => "chrome",
            Zone::Overlay => "overlay",
            Zone::Internal => "internal",
            Zone::Content => "content",
        }
    }
}

/// Who a grant applies to: a Z1 surface, one Z2 page, or Z3 content (columns of the matrix).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub enum Grantee {
    /// Z1 chrome.
    Chrome,
    /// Z1 overlay.
    Overlay,
    /// Z2 settings page.
    Settings,
    /// Z2 history page.
    History,
    /// Z2 new-tab page.
    NewTab,
    /// Z3 web content.
    Content,
}

impl Grantee {
    /// Every grantee, in matrix column order.
    pub const ALL: [Grantee; 6] = [
        Grantee::Chrome,
        Grantee::Overlay,
        Grantee::Settings,
        Grantee::History,
        Grantee::NewTab,
        Grantee::Content,
    ];

    /// Column heading used in the documented grant table.
    pub fn label(self) -> &'static str {
        match self {
            Grantee::Chrome => "Z1 chrome",
            Grantee::Overlay => "Z1 overlay",
            Grantee::Settings => "Z2 settings",
            Grantee::History => "Z2 history",
            Grantee::NewTab => "Z2 new-tab",
            Grantee::Content => "Z3 content",
        }
    }
}

/// Who sent a message, as determined by the core from the view that delivered it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CallerContext {
    /// The zone.
    pub zone: Zone,
    /// The window the delivering view belongs to.
    pub window_id: Option<WindowId>,
    /// The tab hosting the delivering view (internal pages and content).
    pub tab_id: Option<TabId>,
    /// The internal page shown by the delivering view (zone [`Zone::Internal`] only).
    pub page: Option<InternalPage>,
    /// The caller's origin for logs: `chrome`, `overlay`, `vietbrowser://<page>`, or the
    /// redacted origin (scheme and host) of the content view's committed page.
    pub origin: String,
}

impl CallerContext {
    /// The matrix column this caller falls under; `None` for the core (never a router caller).
    pub fn grantee(&self) -> Option<Grantee> {
        match (self.zone, self.page) {
            (Zone::Chrome, _) => Some(Grantee::Chrome),
            (Zone::Overlay, _) => Some(Grantee::Overlay),
            (Zone::Internal, Some(InternalPage::Settings)) => Some(Grantee::Settings),
            (Zone::Internal, Some(InternalPage::History)) => Some(Grantee::History),
            (Zone::Internal, Some(InternalPage::NewTab)) => Some(Grantee::NewTab),
            // An internal view that shows no registered page has no grants at all.
            (Zone::Internal, None) => None,
            (Zone::Content, _) => Some(Grantee::Content),
            (Zone::Core, _) => None,
        }
    }
}

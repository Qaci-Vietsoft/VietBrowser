//! Data types shared by commands, responses and events.

use crate::ids::{TabId, VisitId, WindowId};
use serde::{Deserialize, Serialize};
use ts_rs::TS;

/// An empty payload: `{}`.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(deny_unknown_fields)]
pub struct Empty {}

/// Where a navigation or a submitted omnibox entry opens.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum Disposition {
    /// The given (or active) tab.
    CurrentTab,
    /// A new tab next to the current one, activated.
    NewForegroundTab,
    /// A new tab next to the current one, not activated.
    NewBackgroundTab,
    /// A new window.
    NewWindow,
}

/// Internal pages served from the internal scheme in the privileged environment (zone Z2).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum InternalPage {
    /// `vietbrowser://settings`
    Settings,
    /// `vietbrowser://history`
    History,
    /// `vietbrowser://newtab`
    NewTab,
}

impl InternalPage {
    /// Every internal page.
    pub const ALL: [InternalPage; 3] = [
        InternalPage::Settings,
        InternalPage::History,
        InternalPage::NewTab,
    ];

    /// The host part of the page's internal-scheme URL.
    pub fn host(self) -> &'static str {
        match self {
            InternalPage::Settings => "settings",
            InternalPage::History => "history",
            InternalPage::NewTab => "newtab",
        }
    }
}

/// Whether a tab hosts web content or an internal page.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", tag = "kind", content = "page")]
pub enum TabKind {
    /// Web content in the content environment (zone Z3).
    Web,
    /// An internal page in the privileged environment (zone Z2).
    Internal(InternalPage),
}

/// Load state of a tab.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum LoadState {
    /// Nothing is loading.
    Idle,
    /// A navigation is in progress.
    Loading,
    /// The last navigation failed; an error page is shown.
    Failed,
    /// The renderer terminated; a failure page is shown.
    Crashed,
    /// The renderer is unresponsive; the user is offered to wait or reload.
    Unresponsive,
}

/// Connection security state of the committed top-level document.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum SecurityState {
    /// Valid HTTPS with no mixed content.
    Secure,
    /// Plain HTTP.
    NotSecure,
    /// HTTPS with a certificate error the user bypassed, or with mixed content.
    BrokenHttps,
    /// An internal page.
    Internal,
    /// A local file opened by the user.
    LocalFile,
    /// No committed document that has a security state (for example `about:blank`).
    Neutral,
}

/// Certificate fields shown by the security popover, when the engine provides them.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct CertificateInfo {
    /// Subject distinguished name (or common name).
    pub subject: String,
    /// Issuer distinguished name (or common name).
    pub issuer: String,
    /// Start of validity, milliseconds since the Unix epoch.
    pub valid_from_ms: i64,
    /// End of validity, milliseconds since the Unix epoch.
    pub valid_to_ms: i64,
    /// SHA-256 fingerprint of the DER certificate, upper-case hex pairs separated by `:`.
    pub sha256_fingerprint: String,
}

/// How the omnibox shows a URL's host. The core computes it with its host display policy
/// (`vb_omnibox::display_host` and `vb_omnibox::registrable_domain`); the UI has no Public Suffix
/// List and never guesses a registrable domain.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct UrlDisplay {
    /// The host as the omnibox shows it: Unicode, or punycode when a label is confusable.
    pub host: String,
    /// The registrable domain in the same form as `host` (the part the omnibox emphasizes);
    /// absent for IP addresses, unknown suffixes and hosts that are a public suffix.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub registrable_domain: Option<String>,
}

/// Where keyboard focus goes in the chrome when the core hands it back from a web view.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum ChromeFocusRegion {
    /// The toolbar (F6 in a web view): the omnibox takes focus.
    Toolbar,
    /// The tab strip (Shift+F6 in a web view): the active tab takes focus.
    TabStrip,
    /// The omnibox (Ctrl+L or Alt+D in a web view, and a new tab).
    Omnibox,
}

/// Class of a failed navigation, used to choose the error page.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum NavErrorClass {
    /// The host name did not resolve.
    NameNotResolved,
    /// The server refused the connection.
    ConnectionRefused,
    /// The connection timed out.
    TimedOut,
    /// The device has no network connectivity.
    Offline,
    /// Another connection failure (reset, closed, unreachable).
    ConnectionFailed,
    /// The navigation was blocked by the browser's URL policy.
    BlockedByPolicy,
    /// Any other failure.
    Other,
}

/// Kind of certificate error.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum CertErrorKind {
    /// The certificate has expired.
    Expired,
    /// The certificate is not yet valid.
    NotYetValid,
    /// The issuer is not trusted.
    UntrustedIssuer,
    /// The certificate does not match the host name.
    HostnameMismatch,
    /// The certificate was revoked.
    Revoked,
    /// The certificate is malformed or otherwise invalid.
    Invalid,
}

/// Powerful-feature permission kinds. Every kind is denied in this foundation (site-permissions).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum PermissionKind {
    /// Camera.
    Camera,
    /// Microphone.
    Microphone,
    /// Geolocation.
    Geolocation,
    /// Notifications.
    Notifications,
    /// Clipboard read.
    ClipboardRead,
    /// MIDI with system-exclusive messages.
    MidiSysex,
    /// Window management.
    WindowManagement,
    /// Local fonts.
    LocalFonts,
    /// Any other kind the engine reports, including kinds the browser does not recognize.
    Other,
}

/// A denied permission request shown by the blocked-permission indicator.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct BlockedPermission {
    /// The permission kind.
    pub kind: PermissionKind,
    /// The requesting origin (for example `https://b.example`).
    pub origin: String,
    /// The top-level origin embedding the requester, when it differs from the requester.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub embedding_origin: Option<String>,
}

/// Everything the chrome shows about one tab.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct TabInfo {
    /// The tab.
    pub tab_id: TabId,
    /// Web content or internal page.
    pub kind: TabKind,
    /// The committed URL (never a pending one), or the attempted URL on an error page.
    pub url: String,
    /// How the omnibox shows the host of `url`; absent when `url` has no host (`about:blank`,
    /// `data:`).
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub display: Option<UrlDisplay>,
    /// The title; the host when the page has no title.
    pub title: String,
    /// The favicon URL, if any.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub favicon_url: Option<String>,
    /// Load state.
    pub load: LoadState,
    /// Whether back is available.
    pub can_back: bool,
    /// Whether forward is available.
    pub can_forward: bool,
    /// Security state of the committed document.
    pub security: SecurityState,
    /// Certificate details of the committed document as last reported by `security.state`, so
    /// that `window.snapshot` restores the security popover. Absent when the page is not HTTPS,
    /// when the engine does not provide them, and while an error page or interstitial is shown.
    /// Later changes arrive in `security.state`, never in `tab.updated`.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub certificate: Option<CertificateInfo>,
    /// Denied permissions for the current page.
    pub blocked: Vec<BlockedPermission>,
    /// Whether a popup was blocked on the current page.
    pub popup_blocked: bool,
    /// Unsubmitted omnibox text for this tab, restored when the tab is activated again.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub omnibox_draft: Option<String>,
    /// The tab that opened this one, while the opener relationship exists.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub opener_tab_id: Option<TabId>,
}

/// The complete state of one window, sent on request and after a sequence gap.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct WindowSnapshot {
    /// The window.
    pub window_id: WindowId,
    /// Tabs in strip order.
    pub tabs: Vec<TabInfo>,
    /// The active tab (every open window has one).
    pub active_tab_id: TabId,
    /// Whether web content is fullscreen.
    pub fullscreen: bool,
    /// Sequence number of the last event included in this snapshot.
    pub seq: u64,
    /// Script dialogs currently shown, one per tab at most (the front of each tab's queue).
    #[ts(as = "Option<Vec<crate::event::DialogShow>>", optional)]
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub dialogs: Vec<crate::event::DialogShow>,
    /// Interstitials currently shown, one per tab at most.
    #[ts(as = "Option<Vec<crate::event::InterstitialShow>>", optional)]
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub interstitials: Vec<crate::event::InterstitialShow>,
    /// External-application prompts waiting for an answer, one per tab at most.
    #[ts(as = "Option<Vec<crate::event::ExternalSchemePrompt>>", optional)]
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub external_prompts: Vec<crate::event::ExternalSchemePrompt>,
}

/// Time ranges offered by history deletion and browsing-data clearing.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum TimeRange {
    /// The last hour.
    LastHour,
    /// The last 24 hours.
    LastDay,
    /// The last 7 days.
    Last7Days,
    /// The last 4 weeks.
    Last4Weeks,
    /// Everything.
    AllTime,
}

impl TimeRange {
    /// Length of the range in milliseconds; `None` for all time.
    pub fn duration_ms(self) -> Option<i64> {
        const HOUR: i64 = 60 * 60 * 1000;
        match self {
            TimeRange::LastHour => Some(HOUR),
            TimeRange::LastDay => Some(24 * HOUR),
            TimeRange::Last7Days => Some(7 * 24 * HOUR),
            TimeRange::Last4Weeks => Some(28 * 24 * HOUR),
            TimeRange::AllTime => None,
        }
    }
}

/// Engine browsing data that can be cleared together with history.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct DataKinds {
    /// Browsing history (the browser's own database).
    pub history: bool,
    /// Cookies and site data of the content environment.
    pub cookies: bool,
    /// The content environment's HTTP cache.
    pub cache: bool,
}

/// One history visit as listed by the history page.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct HistoryEntry {
    /// The visit.
    pub id: VisitId,
    /// The visited URL.
    pub url: String,
    /// The page title (may be empty).
    pub title: String,
    /// Visit time, milliseconds since the Unix epoch.
    pub visit_ms: i64,
}

/// A page of history results, newest first.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct HistoryPage {
    /// The visits.
    pub entries: Vec<HistoryEntry>,
    /// Pass as `before` to get the next page; absent on the last page.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub next_before: Option<i64>,
}

/// A frequently visited site for the new-tab page.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct TopSite {
    /// The URL.
    pub url: String,
    /// The title (may be empty).
    pub title: String,
}

/// Kind of an omnibox suggestion.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum SuggestionKind {
    /// A page from local history.
    History,
    /// Navigate to what the user typed (it classified as a URL).
    Url,
    /// Search the default search engine for what the user typed.
    Search,
}

/// One omnibox suggestion.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct Suggestion {
    /// The kind.
    pub kind: SuggestionKind,
    /// Where the suggestion navigates.
    pub url: String,
    /// Main text: the page title, the URL, or the search text.
    pub title: String,
    /// Whether Shift+Delete may remove it (history suggestions only).
    pub removable: bool,
}

/// Type of a setting's value, used by the settings page to choose a control.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", tag = "type")]
pub enum SettingKind {
    /// `true` / `false`.
    Bool,
    /// Free text (validated by the core).
    Text,
    /// One of a fixed set of values.
    Choice {
        /// The allowed values.
        options: Vec<String>,
    },
}

/// A setting as the settings page sees it.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct SettingEntry {
    /// The key, for example `search.defaultEngine`.
    pub key: String,
    /// The settings page section, for example `search`.
    pub section: String,
    /// The value type.
    pub kind: SettingKind,
    /// The current value (the default when unset).
    pub value: serde_json::Value,
    /// Whether the current value is the default.
    pub is_default: bool,
    /// Whether changing it takes effect only after a restart.
    pub restart_required: bool,
    /// Whether changing it to a less safe value needs confirmation.
    pub sensitive: bool,
    /// Whether the platform supports it; unavailable settings are shown as such, never as enabled.
    pub available: bool,
}

/// Browser notices that are not tied to a page.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum NoticeKind {
    /// Stored settings were unreadable; defaults are in effect and a backup was kept.
    SettingsReset,
    /// The history database was unreadable; a backup was kept and a new database created.
    HistoryReset,
    /// A new tab could not be created.
    TabCreationFailed,
    /// The content environment failed repeatedly; automatic recovery stopped.
    RecoveryStopped,
}

/// Kind of a browser-owned script dialog.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum DialogKind {
    /// `alert()`
    Alert,
    /// `confirm()`
    Confirm,
    /// `prompt()`
    Prompt,
    /// A before-unload confirmation.
    BeforeUnload,
}

/// Kind of interstitial.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum InterstitialKind {
    /// A certificate error on a top-level navigation.
    CertificateError,
    /// The HTTPS-first upgrade failed; offer to continue over HTTP.
    HttpsFirst,
}

/// The user's choice on an interstitial.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub enum InterstitialAction {
    /// Primary action: go back to safety.
    GoBack,
    /// Secondary action: proceed (certificate error) or continue over HTTP (HTTPS-first).
    Proceed,
}

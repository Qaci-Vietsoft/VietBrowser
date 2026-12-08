//! Events (core -> UI). Each carries the window it is for and a per-window, strictly increasing
//! `seq`; on a gap the UI requests `window.snapshot`.

use crate::PROTOCOL_VERSION;
use crate::ids::{DialogId, InterstitialId, PromptId, QueryId, TabId, WindowId};
use crate::serde_util::double_option;
use crate::types::*;
use serde::{Deserialize, Serialize};
use ts_rs::TS;

/// An event from the core.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
#[serde(tag = "type", content = "payload")]
pub enum Event {
    /// Full window state (after `window.snapshot`, or pushed after the core detects divergence).
    #[serde(rename = "window.snapshot")]
    WindowSnapshot(WindowSnapshot),
    /// The window is closing; the UI should stop sending commands for it.
    #[serde(rename = "window.closing")]
    WindowClosing(Empty),
    /// A tab was created.
    #[serde(rename = "tab.created")]
    TabCreated(TabCreatedEvent),
    /// Some fields of a tab changed (absent fields are unchanged).
    #[serde(rename = "tab.updated")]
    TabUpdated(TabUpdate),
    /// A tab was closed.
    #[serde(rename = "tab.closed")]
    TabClosed(TabEvent),
    /// A tab moved within the window.
    #[serde(rename = "tab.moved")]
    TabMoved(TabMovedEvent),
    /// A tab became the active tab.
    #[serde(rename = "tab.activated")]
    TabActivated(TabEvent),
    /// Load progress of a tab.
    #[serde(rename = "nav.progress")]
    NavProgress(NavProgress),
    /// A navigation failed; the tab shows an error page for the attempted URL.
    #[serde(rename = "nav.error")]
    NavError(NavError),
    /// The security state of a tab's committed document changed.
    #[serde(rename = "security.state")]
    SecurityStateChanged(SecurityStateEvent),
    /// A permission request was denied.
    #[serde(rename = "permission.blocked")]
    PermissionBlocked(PermissionBlockedEvent),
    /// A popup without a user gesture was blocked.
    #[serde(rename = "popup.blocked")]
    PopupBlocked(TabEvent),
    /// Suggestions for an `omnibox.query`.
    #[serde(rename = "omnibox.suggestions")]
    OmniboxSuggestions(OmniboxSuggestions),
    /// Web content entered or left fullscreen.
    #[serde(rename = "fullscreen.changed")]
    FullscreenChanged(FullscreenChanged),
    /// Show a browser-owned script dialog.
    #[serde(rename = "dialog.show")]
    DialogShow(DialogShow),
    /// A dialog was dismissed by the core (tab closed or navigated).
    #[serde(rename = "dialog.dismissed")]
    DialogDismissed(DialogDismissed),
    /// Show an interstitial in place of the tab's content.
    #[serde(rename = "interstitial.show")]
    InterstitialShow(InterstitialShow),
    /// An interstitial was dismissed by the core (tab closed or navigated elsewhere).
    #[serde(rename = "interstitial.dismissed")]
    InterstitialDismissed(InterstitialDismissed),
    /// Ask whether to open an external application.
    #[serde(rename = "externalScheme.prompt")]
    ExternalSchemePrompt(ExternalSchemePrompt),
    /// An external-application prompt was dismissed by the core (tab closed or navigated).
    #[serde(rename = "externalScheme.dismissed")]
    ExternalSchemeDismissed(ExternalSchemeDismissed),
    /// History changed (visits added or deleted).
    #[serde(rename = "history.changed")]
    HistoryChanged(Empty),
    /// A setting changed.
    #[serde(rename = "settings.changed")]
    SettingsChanged(SettingsChanged),
    /// Browsing data was cleared.
    #[serde(rename = "browsingData.cleared")]
    BrowsingDataCleared(BrowsingDataCleared),
    /// Show a browser notice.
    #[serde(rename = "notice.show")]
    NoticeShow(NoticeShow),
    /// Move keyboard focus to a region of the chrome: a browser shortcut that leaves the page
    /// (F6, Shift+F6, Ctrl+L, Alt+D) was pressed while a tab's web view had focus, and the engine
    /// adapter intercepted it before the page (design D2); or a tab opened by a shortcut in a web
    /// view wants the omnibox.
    #[serde(rename = "focus.chrome")]
    FocusChrome(FocusChrome),
}

/// An event with its envelope.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct EventEnvelope {
    /// Protocol version (1).
    pub v: u32,
    /// The window the event is for.
    pub window_id: WindowId,
    /// Per-window sequence number, strictly increasing by 1.
    pub seq: u64,
    /// The event.
    #[serde(flatten)]
    pub event: Event,
}

impl EventEnvelope {
    /// A v1 envelope.
    pub fn new(window_id: WindowId, seq: u64, event: Event) -> Self {
        Self {
            v: PROTOCOL_VERSION,
            window_id,
            seq,
            event,
        }
    }
}

/// `{ tabId }`
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct TabEvent {
    /// The tab.
    pub tab_id: TabId,
}

/// Payload of `tab.created`.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct TabCreatedEvent {
    /// The new tab.
    pub tab: TabInfo,
    /// Its index in the strip.
    pub index: u32,
}

/// Payload of `tab.moved`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct TabMovedEvent {
    /// The tab.
    pub tab_id: TabId,
    /// Its new index.
    pub to_index: u32,
}

/// Payload of `tab.updated`: only the fields that changed are present. Nullable fields use
/// `null` to clear a value.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct TabUpdate {
    /// The tab.
    pub tab_id: TabId,
    /// New committed URL.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub url: Option<String>,
    /// How the omnibox shows the host of the new `url`, or `null` when it has none. Present
    /// exactly when `url` is: a display form belongs to one URL.
    #[ts(optional)]
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        deserialize_with = "double_option"
    )]
    pub display: Option<Option<UrlDisplay>>,
    /// New title.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub title: Option<String>,
    /// New favicon URL, or `null` for none.
    #[ts(optional)]
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        deserialize_with = "double_option"
    )]
    pub favicon_url: Option<Option<String>>,
    /// Web content or internal page (changes when a tab moves between environments).
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub kind: Option<TabKind>,
    /// New load state.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub load: Option<LoadState>,
    /// Back availability.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub can_back: Option<bool>,
    /// Forward availability.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub can_forward: Option<bool>,
    /// New security state.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub security: Option<SecurityState>,
    /// The full list of denied permissions (replaces the previous list).
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub blocked: Option<Vec<BlockedPermission>>,
    /// Whether a popup was blocked on the current page.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub popup_blocked: Option<bool>,
    /// New unsubmitted omnibox draft, or `null` for none.
    #[ts(optional)]
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        deserialize_with = "double_option"
    )]
    pub omnibox_draft: Option<Option<String>>,
    /// New opener, or `null` when the opener relationship ended.
    #[ts(optional)]
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        deserialize_with = "double_option"
    )]
    pub opener_tab_id: Option<Option<TabId>>,
}

impl TabUpdate {
    /// An update for `tab_id` with no changed fields.
    pub fn new(tab_id: TabId) -> Self {
        Self {
            tab_id,
            url: None,
            display: None,
            title: None,
            favicon_url: None,
            kind: None,
            load: None,
            can_back: None,
            can_forward: None,
            security: None,
            blocked: None,
            popup_blocked: None,
            omnibox_draft: None,
            opener_tab_id: None,
        }
    }

    /// Whether no field changed.
    pub fn is_empty(&self) -> bool {
        *self == Self::new(self.tab_id)
    }
}

/// Payload of `nav.progress`.
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct NavProgress {
    /// The tab.
    pub tab_id: TabId,
    /// Estimated progress between 0 and 1.
    pub progress: f64,
}

/// Payload of `nav.error`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct NavError {
    /// The tab.
    pub tab_id: TabId,
    /// The attempted URL (kept in the omnibox).
    pub url: String,
    /// The error class.
    pub error: NavErrorClass,
}

/// Payload of `security.state`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct SecurityStateEvent {
    /// The tab.
    pub tab_id: TabId,
    /// The state of the committed document.
    pub state: SecurityState,
    /// Certificate details; absent when the page is not HTTPS or the engine does not provide them.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub certificate: Option<CertificateInfo>,
}

/// Payload of `permission.blocked`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct PermissionBlockedEvent {
    /// The tab.
    pub tab_id: TabId,
    /// What was denied, and for whom.
    pub permission: BlockedPermission,
}

/// Payload of `omnibox.suggestions`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct OmniboxSuggestions {
    /// The tab.
    pub tab_id: TabId,
    /// The query these suggestions answer.
    pub query_id: QueryId,
    /// At most 8 history suggestions plus the search-for-input entry.
    pub items: Vec<Suggestion>,
    /// Text to append after the typed text and select (inline autocomplete).
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub inline_completion: Option<String>,
}

/// Payload of `fullscreen.changed`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct FullscreenChanged {
    /// The tab.
    pub tab_id: TabId,
    /// Whether it is now fullscreen.
    pub fullscreen: bool,
    /// The origin shown in the exit notice.
    pub origin: String,
}

/// Payload of `dialog.show`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct DialogShow {
    /// The dialog.
    pub dialog_id: DialogId,
    /// The tab it belongs to; shown only while that tab is active.
    pub tab_id: TabId,
    /// The kind.
    pub kind: DialogKind,
    /// The requesting origin, named by the dialog.
    pub origin: String,
    /// The page's message, displayed as plain text (empty for before-unload).
    pub message: String,
    /// Default text of a `prompt()` dialog.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub default_text: Option<String>,
}

/// Payload of `dialog.dismissed`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct DialogDismissed {
    /// The dialog.
    pub dialog_id: DialogId,
}

/// Payload of `interstitial.show`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct InterstitialShow {
    /// The interstitial.
    pub interstitial_id: InterstitialId,
    /// The tab.
    pub tab_id: TabId,
    /// The kind.
    pub kind: InterstitialKind,
    /// The host the warning is about.
    pub host: String,
    /// The certificate error, for certificate interstitials.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub error: Option<CertErrorKind>,
    /// Whether the secondary (proceed / continue) action is offered; false for HSTS hosts.
    pub can_proceed: bool,
}

/// Payload of `interstitial.dismissed`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct InterstitialDismissed {
    /// The interstitial.
    pub interstitial_id: InterstitialId,
}

/// Payload of `externalScheme.dismissed`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct ExternalSchemeDismissed {
    /// The prompt.
    pub prompt_id: PromptId,
}

/// Payload of `externalScheme.prompt`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct ExternalSchemePrompt {
    /// The prompt.
    pub prompt_id: PromptId,
    /// The tab.
    pub tab_id: TabId,
    /// The requesting origin.
    pub origin: String,
    /// The scheme, for example `mailto`.
    pub scheme: String,
    /// The handling application's display name, when the platform reports it.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub app_name: Option<String>,
}

/// Payload of `settings.changed`.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct SettingsChanged {
    /// The key.
    pub key: String,
    /// The new value.
    pub value: serde_json::Value,
}

/// Payload of `browsingData.cleared`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct BrowsingDataCleared {
    /// What was cleared.
    pub kinds: DataKinds,
    /// The range.
    pub range: TimeRange,
}

/// Payload of `notice.show`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct NoticeShow {
    /// The notice.
    pub notice: NoticeKind,
}

/// Payload of `focus.chrome`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct FocusChrome {
    /// The window's active tab when focus was handed back.
    pub tab_id: TabId,
    /// Where focus goes.
    pub region: ChromeFocusRegion,
    /// Whether the omnibox text is selected when the omnibox takes focus.
    pub select_all: bool,
}

//! Commands (UI -> core) and their payload range checks.
//!
//! Payloads reject unknown fields: the chrome UI and the core ship together, so an unknown field
//! is a bug or an attack, never a newer client. Additive fields are still minor changes within v1
//! (design D7); they are added to both sides at once.

use crate::PROTOCOL_VERSION;
use crate::ids::{DialogId, InterstitialId, PromptId, QueryId, TabId, VisitId, WindowId};
use crate::limits::*;
use crate::types::{DataKinds, Disposition, Empty, InterstitialAction, TimeRange};
use serde::{Deserialize, Serialize};
use ts_rs::TS;

/// A payload field that failed a schema or range check.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct FieldError {
    /// The field name as it appears on the wire (camelCase), for example `tabId`.
    pub field: String,
    /// What is wrong, without echoing the value.
    pub message: String,
}

impl FieldError {
    /// A new field error.
    pub fn new(field: impl Into<String>, message: impl Into<String>) -> Self {
        Self {
            field: field.into(),
            message: message.into(),
        }
    }
}

/// Range checks applied after a payload has been deserialized.
pub trait Validate {
    /// Checks every field; returns the first failure.
    fn validate(&self) -> Result<(), FieldError>;
}

impl Validate for Empty {
    fn validate(&self) -> Result<(), FieldError> {
        Ok(())
    }
}

macro_rules! commands {
    ($( $(#[$doc:meta])* $wire:literal => $variant:ident($payload:ty) ),+ $(,)?) => {
        /// A command from the chrome UI, an overlay, or an internal page to the core.
        #[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
        #[serde(tag = "type", content = "payload")]
        pub enum Command {
            $( $(#[$doc])* #[serde(rename = $wire)] $variant($payload), )+
        }

        /// The type of a command, known before its payload is parsed (used for authorization).
        #[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
        pub enum CommandType {
            $( $(#[$doc])* $variant, )+
        }

        impl CommandType {
            /// Every command type, in declaration order.
            pub const ALL: &'static [CommandType] = &[ $( CommandType::$variant, )+ ];

            /// The wire name, for example `tab.close`.
            pub fn as_str(self) -> &'static str {
                match self { $( CommandType::$variant => $wire, )+ }
            }

            /// Looks up a wire name; `None` for anything not in the schema.
            pub fn from_wire(name: &str) -> Option<Self> {
                match name { $( $wire => Some(CommandType::$variant), )+ _ => None }
            }

            /// The namespace, for example `tab` for `tab.close`.
            pub fn namespace(self) -> &'static str {
                let s = self.as_str();
                s.split_once('.').map_or(s, |(ns, _)| ns)
            }
        }

        impl Command {
            /// The command's type.
            pub fn command_type(&self) -> CommandType {
                match self { $( Command::$variant(_) => CommandType::$variant, )+ }
            }

            /// Deserializes `payload` with the schema of `command_type`, tracking the path of the
            /// field that failed.
            pub(crate) fn from_payload(
                command_type: CommandType,
                payload: serde_json::Value,
            ) -> Result<Command, serde_path_to_error::Error<serde_json::Error>> {
                match command_type {
                    $( CommandType::$variant => serde_path_to_error::deserialize(payload).map(Command::$variant), )+
                }
            }
        }

        impl Validate for Command {
            fn validate(&self) -> Result<(), FieldError> {
                match self { $( Command::$variant(p) => p.validate(), )+ }
            }
        }
    };
}

commands! {
    /// Open a new window with one new-tab page. Result: [`WindowCreated`].
    "window.new" => WindowNew(Empty),
    /// Close a window and all its tabs.
    "window.close" => WindowClose(WindowRef),
    /// Request the full window state. Result: [`crate::WindowSnapshot`].
    "window.snapshot" => WindowSnapshot(WindowRef),
    /// Create a tab after `afterTabId` (default: after the active tab). Result: [`TabCreated`].
    "tab.create" => TabCreate(TabCreate),
    /// Close a tab (a before-unload handler may ask for confirmation first).
    "tab.close" => TabClose(TabRef),
    /// Activate a tab.
    "tab.activate" => TabActivate(TabRef),
    /// Move a tab to a new index in its window.
    "tab.move" => TabMove(TabMove),
    /// Reopen the most recently closed tab, if any.
    "tab.reopenClosed" => TabReopenClosed(WindowRef),
    /// Navigate to a URL.
    "nav.open" => NavOpen(NavOpen),
    /// Go back in the tab's session history.
    "nav.back" => NavBack(TabRef),
    /// Go forward in the tab's session history.
    "nav.forward" => NavForward(TabRef),
    /// Reload, optionally bypassing the cache.
    "nav.reload" => NavReload(NavReload),
    /// Stop loading.
    "nav.stop" => NavStop(TabRef),
    /// Navigate to the home page.
    "nav.home" => NavHome(TabRef),
    /// The user typed in the omnibox; also records the tab's unsubmitted draft.
    "omnibox.query" => OmniboxQuery(OmniboxQuery),
    /// The user submitted the omnibox.
    "omnibox.submit" => OmniboxSubmit(OmniboxSubmit),
    /// The user pressed Escape: drop the tab's unsubmitted draft.
    "omnibox.revert" => OmniboxRevert(TabRef),
    /// Shift+Delete on a history suggestion: delete that URL from history.
    "omnibox.removeSuggestion" => OmniboxRemoveSuggestion(OmniboxRemoveSuggestion),
    /// The chrome's layout changed: the content area is the window minus these insets.
    "layout.setContentInsets" => LayoutSetContentInsets(ContentInsets),
    /// Move keyboard focus into the active tab's web view (F6 from the tab strip, the second
    /// Escape in the omnibox): a native view that the chrome document cannot focus itself.
    "focus.content" => FocusContent(WindowRef),
    /// Leave web-content fullscreen.
    "fullscreen.exit" => FullscreenExit(WindowRef),
    /// Answer a browser-owned script dialog.
    "dialog.respond" => DialogRespond(DialogRespond),
    /// Answer an interstitial.
    "interstitial.respond" => InterstitialRespond(InterstitialRespond),
    /// Answer an external-application prompt.
    "externalScheme.respond" => ExternalSchemeRespond(ExternalSchemeRespond),
    /// Query history. Result: [`crate::HistoryPage`].
    "history.query" => HistoryQuery(HistoryQuery),
    /// Delete history entries, a site, or a time range.
    "history.delete" => HistoryDelete(HistoryDelete),
    /// Most visited sites for the new-tab page. Result: [`TopSites`].
    "history.top" => HistoryTop(HistoryTop),
    /// Read settings (all when `keys` is empty). Result: [`SettingsValues`].
    "settings.get" => SettingsGet(SettingsGet),
    /// Change one setting.
    "settings.set" => SettingsSet(SettingsSet),
    /// Reset one settings section to defaults.
    "settings.reset" => SettingsReset(SettingsReset),
    /// Clear browsing data for a time range.
    "browsingData.clear" => BrowsingDataClear(BrowsingDataClear),
    /// Restart the browser, offered after automatic recovery stopped (notice
    /// `recoveryStopped`). The core asks the shell for a graceful restart.
    "app.restart" => AppRestart(Empty),
}

/// A command with its envelope: `{ "v": 1, "id": "c-1", "type": "...", "payload": {...} }`.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
pub struct CommandEnvelope {
    /// Protocol version; must be 1.
    pub v: u32,
    /// Caller-chosen id echoed in the response.
    pub id: String,
    /// The command.
    #[serde(flatten)]
    pub command: Command,
}

impl CommandEnvelope {
    /// A v1 envelope.
    pub fn new(id: impl Into<String>, command: Command) -> Self {
        Self {
            v: PROTOCOL_VERSION,
            id: id.into(),
            command,
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Payloads

/// `{ windowId }`
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct WindowRef {
    /// The window.
    pub window_id: WindowId,
}

/// `{ windowId, tabId }`
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct TabRef {
    /// The window.
    pub window_id: WindowId,
    /// The tab.
    pub tab_id: TabId,
}

/// Payload of `tab.create`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct TabCreate {
    /// The window.
    pub window_id: WindowId,
    /// Insert after this tab (default: after the active tab).
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub after_tab_id: Option<TabId>,
    /// Open this URL instead of the new-tab page.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub url: Option<String>,
}

/// Payload of `tab.move`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct TabMove {
    /// The window.
    pub window_id: WindowId,
    /// The tab.
    pub tab_id: TabId,
    /// Target index in the window's tab strip.
    pub to_index: u32,
}

/// Payload of `nav.open`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct NavOpen {
    /// The window.
    pub window_id: WindowId,
    /// The tab (default: the active tab).
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub tab_id: Option<TabId>,
    /// The URL; the core applies the URL policy before navigating.
    pub url: String,
    /// Where to open it.
    pub disposition: Disposition,
}

/// Payload of `nav.reload`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct NavReload {
    /// The window.
    pub window_id: WindowId,
    /// The tab.
    pub tab_id: TabId,
    /// Hard reload.
    pub bypass_cache: bool,
}

/// Payload of `omnibox.query`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct OmniboxQuery {
    /// The window.
    pub window_id: WindowId,
    /// The tab whose omnibox is being edited.
    pub tab_id: TabId,
    /// Chosen by the UI; echoed in `omnibox.suggestions` so stale results can be dropped.
    pub query_id: QueryId,
    /// The current omnibox text.
    pub text: String,
    /// Caret position, in UTF-16 code units (as reported by the DOM).
    pub cursor: u32,
    /// Whether inline autocomplete may be offered (false right after Backspace or Delete).
    pub allow_inline: bool,
}

/// Payload of `omnibox.submit`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct OmniboxSubmit {
    /// The window.
    pub window_id: WindowId,
    /// The tab whose omnibox was submitted.
    pub tab_id: TabId,
    /// The submitted text.
    pub text: String,
    /// Where to open the result (Alt+Enter: a new foreground tab).
    pub disposition: Disposition,
}

/// Payload of `omnibox.removeSuggestion`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct OmniboxRemoveSuggestion {
    /// The suggestion's URL; every visit to it is deleted.
    pub url: String,
}

/// Payload of `layout.setContentInsets`, in CSS pixels.
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct ContentInsets {
    /// The window.
    pub window_id: WindowId,
    /// Space taken by the chrome at the top.
    pub top: f64,
    /// Space taken at the right.
    pub right: f64,
    /// Space taken at the bottom.
    pub bottom: f64,
    /// Space taken at the left.
    pub left: f64,
    /// Device scale factor (`window.devicePixelRatio`).
    pub scale: f64,
}

/// Payload of `dialog.respond`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct DialogRespond {
    /// The dialog.
    pub dialog_id: DialogId,
    /// OK / Leave (true) or Cancel / Stay (false).
    pub accept: bool,
    /// Text entered in a `prompt()` dialog.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub text: Option<String>,
}

/// Payload of `interstitial.respond`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct InterstitialRespond {
    /// The interstitial.
    pub interstitial_id: InterstitialId,
    /// The user's choice.
    pub action: InterstitialAction,
}

/// Payload of `externalScheme.respond`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct ExternalSchemeRespond {
    /// The prompt.
    pub prompt_id: PromptId,
    /// Whether to launch the external application.
    pub allow: bool,
}

/// Payload of `history.query`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct HistoryQuery {
    /// Search text (matched literally, case- and diacritic-insensitive); absent lists everything.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub text: Option<String>,
    /// Only visits strictly before this time (milliseconds since the Unix epoch), for paging.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub before: Option<i64>,
    /// Maximum number of entries.
    pub limit: u32,
}

/// Payload of `history.delete`: exactly one of `ids`, `host` and `range`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct HistoryDelete {
    /// Delete these visits.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ids: Option<Vec<VisitId>>,
    /// Delete every visit to this host.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub host: Option<String>,
    /// Delete every visit in this range.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub range: Option<TimeRange>,
}

/// Payload of `history.top`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct HistoryTop {
    /// Maximum number of sites.
    pub limit: u32,
}

/// Payload of `settings.get`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct SettingsGet {
    /// Keys to read; empty reads every setting the caller may read.
    pub keys: Vec<String>,
}

/// Payload of `settings.set`.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct SettingsSet {
    /// The key.
    pub key: String,
    /// The new value; validated against the setting's schema by the core.
    pub value: serde_json::Value,
    /// Set by the settings page after the user confirmed a less-safe change.
    #[serde(default)]
    pub confirmed: bool,
}

/// Payload of `settings.reset`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct SettingsReset {
    /// The section, for example `search`.
    pub section: String,
}

/// Payload of `browsingData.clear`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct BrowsingDataClear {
    /// What to clear.
    pub kinds: DataKinds,
    /// The time range.
    pub range: TimeRange,
}

// ---------------------------------------------------------------------------------------------
// Results

/// Result of `window.new`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct WindowCreated {
    /// The new window.
    pub window_id: WindowId,
}

/// Result of `tab.create`.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct TabCreated {
    /// The new tab.
    pub tab_id: TabId,
}

/// Result of `history.top`.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct TopSites {
    /// Most visited first.
    pub sites: Vec<crate::types::TopSite>,
}

/// Result of `settings.get`.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct SettingsValues {
    /// The requested settings.
    pub settings: Vec<crate::types::SettingEntry>,
}

// ---------------------------------------------------------------------------------------------
// Range checks

fn check_id(field: &str, valid: bool) -> Result<(), FieldError> {
    if valid {
        Ok(())
    } else {
        Err(FieldError::new(field, "must be a positive integer"))
    }
}

fn check_len(field: &str, s: &str, max: usize, allow_empty: bool) -> Result<(), FieldError> {
    if !allow_empty && s.is_empty() {
        return Err(FieldError::new(field, "must not be empty"));
    }
    if s.len() > max {
        return Err(FieldError::new(
            field,
            format!("must be at most {max} bytes"),
        ));
    }
    if s.contains('\0') {
        return Err(FieldError::new(field, "must not contain NUL"));
    }
    Ok(())
}

fn check_key(field: &str, key: &str) -> Result<(), FieldError> {
    check_len(field, key, MAX_KEY_LEN, false)?;
    let ok = key
        .chars()
        .all(|c| c.is_ascii_alphanumeric() || c == '.' || c == '_');
    if ok {
        Ok(())
    } else {
        Err(FieldError::new(
            field,
            "must contain only ASCII letters, digits, '.' and '_'",
        ))
    }
}

impl Validate for WindowRef {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("windowId", self.window_id.is_valid())
    }
}

impl Validate for TabRef {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("windowId", self.window_id.is_valid())?;
        check_id("tabId", self.tab_id.is_valid())
    }
}

impl Validate for TabCreate {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("windowId", self.window_id.is_valid())?;
        if let Some(t) = self.after_tab_id {
            check_id("afterTabId", t.is_valid())?;
        }
        if let Some(u) = &self.url {
            check_len("url", u, MAX_URL_LEN, false)?;
        }
        Ok(())
    }
}

impl Validate for TabMove {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("windowId", self.window_id.is_valid())?;
        check_id("tabId", self.tab_id.is_valid())?;
        if self.to_index > MAX_TAB_INDEX {
            return Err(FieldError::new(
                "toIndex",
                format!("must be at most {MAX_TAB_INDEX}"),
            ));
        }
        Ok(())
    }
}

impl Validate for NavOpen {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("windowId", self.window_id.is_valid())?;
        if let Some(t) = self.tab_id {
            check_id("tabId", t.is_valid())?;
        }
        check_len("url", &self.url, MAX_URL_LEN, false)
    }
}

impl Validate for NavReload {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("windowId", self.window_id.is_valid())?;
        check_id("tabId", self.tab_id.is_valid())
    }
}

impl Validate for OmniboxQuery {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("windowId", self.window_id.is_valid())?;
        check_id("tabId", self.tab_id.is_valid())?;
        check_id("queryId", self.query_id.is_valid())?;
        check_len("text", &self.text, MAX_TEXT_LEN, true)?;
        let utf16_len = self.text.encode_utf16().count();
        if self.cursor as usize > utf16_len {
            return Err(FieldError::new(
                "cursor",
                "must not be past the end of text",
            ));
        }
        Ok(())
    }
}

impl Validate for OmniboxSubmit {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("windowId", self.window_id.is_valid())?;
        check_id("tabId", self.tab_id.is_valid())?;
        check_len("text", &self.text, MAX_TEXT_LEN, false)
    }
}

impl Validate for OmniboxRemoveSuggestion {
    fn validate(&self) -> Result<(), FieldError> {
        check_len("url", &self.url, MAX_URL_LEN, false)
    }
}

impl Validate for ContentInsets {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("windowId", self.window_id.is_valid())?;
        for (name, v) in [
            ("top", self.top),
            ("right", self.right),
            ("bottom", self.bottom),
            ("left", self.left),
        ] {
            if !v.is_finite() || !(0.0..=MAX_INSET).contains(&v) {
                return Err(FieldError::new(
                    name,
                    format!("must be between 0 and {MAX_INSET}"),
                ));
            }
        }
        let (lo, hi) = SCALE_RANGE;
        if !self.scale.is_finite() || !(lo..=hi).contains(&self.scale) {
            return Err(FieldError::new(
                "scale",
                format!("must be between {lo} and {hi}"),
            ));
        }
        Ok(())
    }
}

impl Validate for DialogRespond {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("dialogId", self.dialog_id.is_valid())?;
        if let Some(t) = &self.text {
            check_len("text", t, MAX_DIALOG_TEXT_LEN, true)?;
        }
        Ok(())
    }
}

impl Validate for InterstitialRespond {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("interstitialId", self.interstitial_id.is_valid())
    }
}

impl Validate for ExternalSchemeRespond {
    fn validate(&self) -> Result<(), FieldError> {
        check_id("promptId", self.prompt_id.is_valid())
    }
}

impl Validate for HistoryQuery {
    fn validate(&self) -> Result<(), FieldError> {
        if let Some(t) = &self.text {
            check_len("text", t, MAX_TEXT_LEN, true)?;
        }
        if let Some(b) = self.before
            && b < 0
        {
            return Err(FieldError::new("before", "must not be negative"));
        }
        if self.limit == 0 || self.limit > MAX_HISTORY_PAGE {
            return Err(FieldError::new(
                "limit",
                format!("must be between 1 and {MAX_HISTORY_PAGE}"),
            ));
        }
        Ok(())
    }
}

impl Validate for HistoryDelete {
    fn validate(&self) -> Result<(), FieldError> {
        let given = [
            self.ids.is_some(),
            self.host.is_some(),
            self.range.is_some(),
        ];
        if given.iter().filter(|g| **g).count() != 1 {
            return Err(FieldError::new(
                "ids",
                "exactly one of ids, host and range is required",
            ));
        }
        if let Some(ids) = &self.ids {
            if ids.is_empty() || ids.len() > MAX_DELETE_IDS {
                return Err(FieldError::new(
                    "ids",
                    format!("must list 1 to {MAX_DELETE_IDS} ids"),
                ));
            }
            if ids.iter().any(|i| !i.is_valid()) {
                return Err(FieldError::new("ids", "must be positive integers"));
            }
        }
        if let Some(h) = &self.host {
            check_len("host", h, MAX_HOST_LEN, false)?;
        }
        Ok(())
    }
}

impl Validate for HistoryTop {
    fn validate(&self) -> Result<(), FieldError> {
        if self.limit == 0 || self.limit > MAX_TOP_SITES {
            return Err(FieldError::new(
                "limit",
                format!("must be between 1 and {MAX_TOP_SITES}"),
            ));
        }
        Ok(())
    }
}

impl Validate for SettingsGet {
    fn validate(&self) -> Result<(), FieldError> {
        if self.keys.len() > MAX_SETTINGS_KEYS {
            return Err(FieldError::new(
                "keys",
                format!("must list at most {MAX_SETTINGS_KEYS} keys"),
            ));
        }
        self.keys.iter().try_for_each(|k| check_key("keys", k))
    }
}

impl Validate for SettingsSet {
    fn validate(&self) -> Result<(), FieldError> {
        check_key("key", &self.key)
    }
}

impl Validate for SettingsReset {
    fn validate(&self) -> Result<(), FieldError> {
        check_key("section", &self.section)
    }
}

impl Validate for BrowsingDataClear {
    fn validate(&self) -> Result<(), FieldError> {
        if !(self.kinds.history || self.kinds.cookies || self.kinds.cache) {
            return Err(FieldError::new("kinds", "must select at least one kind"));
        }
        Ok(())
    }
}

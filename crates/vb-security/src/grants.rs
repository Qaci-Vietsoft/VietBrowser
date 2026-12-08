//! The grant matrix (design D5): which caller may invoke which command.
//!
//! Authorization runs in two steps:
//!
//! 1. [`is_granted`] on the command type alone, before the payload is parsed. Web content
//!    (Z3) is granted nothing.
//! 2. [`authorize_command`] on the parsed command: window-scoped callers may target only their
//!    own window, and the new-tab page may read only its subset of settings.
//!
//! Commands that the D5 table does not list (`fullscreen.*`, `dialog.*`, `interstitial.*`,
//! `externalScheme.*`, `focus.*`, `app.*`, `settings.reset`) follow the most restrictive reading:
//! browser-owned UI answers, moving focus into the web view and restarting the browser are
//! chrome-only, and `settings.reset` is a settings write (settings page only). The table is
//! documented in `docs/architecture/trust-boundaries.md`; a test compares the two.

use crate::zone::{CallerContext, Grantee};
use vb_protocol::{Command, CommandType};

/// Settings keys the new-tab page may read (`settings.get`: "yes (read subset)").
pub const NEW_TAB_READABLE_SETTINGS: &[&str] = &["general.language", "search.defaultEngine"];

/// Whether `grantee` may invoke commands of type `command`.
pub fn is_granted(grantee: Grantee, command: CommandType) -> bool {
    use CommandType as C;
    use Grantee as G;
    match grantee {
        // Z3 web content: never.
        G::Content => false,
        // Z1 chrome: everything but history and settings writes, including the chrome-only
        // commands (`focus.content`, `app.restart`, answers to browser-owned UI).
        G::Chrome => !matches!(
            command,
            C::HistoryQuery
                | C::HistoryDelete
                | C::HistoryTop
                | C::SettingsSet
                | C::SettingsReset
                | C::BrowsingDataClear
        ),
        G::Overlay => matches!(
            command,
            C::TabActivate
                | C::OmniboxQuery
                | C::OmniboxSubmit
                | C::OmniboxRevert
                | C::OmniboxRemoveSuggestion
        ),
        G::Settings => matches!(
            command,
            C::SettingsGet | C::SettingsSet | C::SettingsReset | C::BrowsingDataClear
        ),
        G::History => matches!(
            command,
            C::NavOpen | C::HistoryQuery | C::HistoryDelete | C::BrowsingDataClear
        ),
        G::NewTab => matches!(
            command,
            C::NavOpen
                | C::OmniboxQuery
                | C::OmniboxSubmit
                | C::OmniboxRevert
                | C::OmniboxRemoveSuggestion
                | C::HistoryTop
                | C::SettingsGet
        ),
    }
}

/// Why a command was refused.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Denial {
    /// The caller has no grants (web content, the core, an unregistered or empty internal view).
    NoGrants,
    /// The caller's column of the matrix does not include the command.
    NotGranted,
    /// A window-scoped caller targeted another window.
    OtherWindow,
    /// The new-tab page asked for a setting outside its read subset.
    SettingNotReadable,
}

impl Denial {
    /// Developer-facing description.
    pub fn message(self) -> &'static str {
        match self {
            Denial::NoGrants => "caller has no command grants",
            Denial::NotGranted => "command not granted to caller",
            Denial::OtherWindow => "caller may only target its own window",
            Denial::SettingNotReadable => "setting not readable by caller",
        }
    }
}

/// Step 1: authorizes a command type for a caller, before the payload is examined.
pub fn authorize_type(ctx: &CallerContext, command: CommandType) -> Result<(), Denial> {
    let grantee = ctx.grantee().ok_or(Denial::NoGrants)?;
    if grantee == Grantee::Content {
        return Err(Denial::NoGrants);
    }
    if is_granted(grantee, command) {
        Ok(())
    } else {
        Err(Denial::NotGranted)
    }
}

/// Step 2: payload-dependent checks on a parsed, validated command.
pub fn authorize_command(ctx: &CallerContext, command: &Command) -> Result<(), Denial> {
    if let (Some(own), Some(target)) = (ctx.window_id, target_window(command))
        && own != target
    {
        return Err(Denial::OtherWindow);
    }
    if ctx.grantee() == Some(Grantee::NewTab)
        && let Command::SettingsGet(get) = command
    {
        // An empty key list means "everything the caller may read"; the settings handler
        // narrows it with `readable_settings`.
        if get
            .keys
            .iter()
            .any(|k| !NEW_TAB_READABLE_SETTINGS.contains(&k.as_str()))
        {
            return Err(Denial::SettingNotReadable);
        }
    }
    Ok(())
}

/// Settings keys the caller may read with `settings.get`; `None` means every key.
pub fn readable_settings(ctx: &CallerContext) -> Option<&'static [&'static str]> {
    match ctx.grantee() {
        Some(Grantee::NewTab) => Some(NEW_TAB_READABLE_SETTINGS),
        _ => None,
    }
}

/// The window a command targets, when it names one.
pub fn target_window(command: &Command) -> Option<vb_protocol::WindowId> {
    use Command as C;
    Some(match command {
        C::WindowClose(p)
        | C::WindowSnapshot(p)
        | C::TabReopenClosed(p)
        | C::FullscreenExit(p)
        | C::FocusContent(p) => p.window_id,
        C::TabCreate(p) => p.window_id,
        C::TabClose(p)
        | C::TabActivate(p)
        | C::NavBack(p)
        | C::NavForward(p)
        | C::NavStop(p)
        | C::NavHome(p)
        | C::OmniboxRevert(p) => p.window_id,
        C::TabMove(p) => p.window_id,
        C::NavOpen(p) => p.window_id,
        C::NavReload(p) => p.window_id,
        C::OmniboxQuery(p) => p.window_id,
        C::OmniboxSubmit(p) => p.window_id,
        C::LayoutSetContentInsets(p) => p.window_id,
        C::WindowNew(_)
        | C::OmniboxRemoveSuggestion(_)
        | C::DialogRespond(_)
        | C::InterstitialRespond(_)
        | C::ExternalSchemeRespond(_)
        | C::HistoryQuery(_)
        | C::HistoryDelete(_)
        | C::HistoryTop(_)
        | C::SettingsGet(_)
        | C::SettingsSet(_)
        | C::SettingsReset(_)
        | C::BrowsingDataClear(_)
        | C::AppRestart(_) => return None,
    })
}

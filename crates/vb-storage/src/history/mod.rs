//! Browsing history: recording visits, listing, search and deletion (design D8; browsing-history
//! spec). The database is owned by the IO actor; [`HistoryHandle`] is the public interface.

mod db;
mod handle;
mod search;

#[cfg(test)]
mod bench;

pub(crate) use db::HistoryDb;
pub use handle::HistoryHandle;
pub(crate) use handle::{HistoryRequest, dispatch};

/// How many of a URL's latest visits [`SuggestCandidate::recent_visits`] carries (design D8:
/// frecency is computed over the last 10 visits).
pub const RECENT_VISITS: usize = 10;

/// How the user reached a visited page. Stored as [`Transition::code`].
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Transition {
    /// Typed or pasted into the omnibox (or chosen from its suggestions).
    Typed,
    /// Followed a link.
    Link,
    /// Reloaded the current page.
    Reload,
    /// Submitted a form.
    Form,
    /// Reached through a redirect.
    Redirect,
    /// Anything else (bookmarks, session restore, external open).
    Other,
}

impl Transition {
    /// Every transition.
    pub const ALL: [Transition; 6] = [
        Transition::Typed,
        Transition::Link,
        Transition::Reload,
        Transition::Form,
        Transition::Redirect,
        Transition::Other,
    ];

    /// The stable integer stored in `visits.transition`.
    pub fn code(self) -> i64 {
        match self {
            Transition::Typed => 0,
            Transition::Link => 1,
            Transition::Reload => 2,
            Transition::Form => 3,
            Transition::Redirect => 4,
            Transition::Other => 5,
        }
    }

    /// Whether the visit adds to the URL's `visit_count`. A reload is recorded as a visit but does
    /// not inflate the count (browsing-history "Reload does not inflate count").
    pub fn counts_as_visit(self) -> bool {
        self != Transition::Reload
    }

    /// Whether the visit adds to the URL's `typed_count` (typed visits only).
    pub fn counts_as_typed(self) -> bool {
        self == Transition::Typed
    }

    /// The transition stored as `code` ([`Transition::code`]); unknown codes read as
    /// [`Transition::Other`].
    pub fn from_code(code: i64) -> Transition {
        Transition::ALL
            .into_iter()
            .find(|t| t.code() == code)
            .unwrap_or(Transition::Other)
    }
}

/// A visit to record ([`HistoryHandle::record_visits`]).
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct NewVisit {
    /// The visited URL.
    pub url: String,
    /// The page title known at the time (may be empty).
    pub title: String,
    /// Visit time, milliseconds since the Unix epoch.
    pub visit_ms: i64,
    /// How the user reached the page.
    pub transition: Transition,
}

/// A URL that may be suggested for omnibox text ([`HistoryHandle::suggest`]), with what the
/// core needs to rank it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SuggestCandidate {
    /// The URL.
    pub url: String,
    /// The latest title (may be empty).
    pub title: String,
    /// Visits counted toward frequency (reloads excluded).
    pub visit_count: i64,
    /// Typed visits.
    pub typed_count: i64,
    /// Time of the latest visit, milliseconds since the Unix epoch.
    pub last_visit_ms: i64,
    /// Whether the text is a prefix of the URL after its scheme and an optional `www.`.
    pub url_prefix_match: bool,
    /// The latest visits (at most 10), newest first: time and transition.
    pub recent_visits: Vec<(i64, Transition)>,
}

/// What a deletion removed.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct DeleteSummary {
    /// Visits deleted.
    pub visits: u64,
    /// URL entries deleted because no visit to them remained (their search-index rows went too).
    pub urls: u64,
}

/// A URL found by ranked search ([`HistoryHandle::search`]).
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct UrlMatch {
    /// The URL.
    pub url: String,
    /// The latest title (may be empty).
    pub title: String,
    /// Visits counted toward frequency (reloads excluded).
    pub visit_count: i64,
    /// Typed visits.
    pub typed_count: i64,
    /// Time of the latest visit, milliseconds since the Unix epoch.
    pub last_visit_ms: i64,
}

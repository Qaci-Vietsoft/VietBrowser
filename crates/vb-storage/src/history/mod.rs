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

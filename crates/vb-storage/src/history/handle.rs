//! The public history interface: typed requests to the IO actor.

use super::{DeleteSummary, HistoryDb, NewVisit, SuggestCandidate, Transition, UrlMatch};
use crate::actor::{Client, Pending, Reply, Request};
use crate::error::Result;
use vb_protocol::{HistoryPage, TimeRange, TopSite, VisitId};

/// A request to the history database, answered on its reply channel.
#[derive(Debug)]
pub(crate) enum HistoryRequest {
    RecordVisit {
        url: String,
        title: String,
        visit_ms: i64,
        transition: Transition,
        reply: Reply<VisitId>,
    },
    RecordVisits {
        visits: Vec<NewVisit>,
        reply: Reply<Vec<VisitId>>,
    },
    UpdateTitle {
        url: String,
        title: String,
        reply: Reply<bool>,
    },
    Suggest {
        text: String,
        limit: u32,
        reply: Reply<Vec<SuggestCandidate>>,
    },
    DeleteUrl {
        url: String,
        reply: Reply<DeleteSummary>,
    },
    Query {
        text: Option<String>,
        before: Option<i64>,
        limit: u32,
        reply: Reply<HistoryPage>,
    },
    Search {
        text: String,
        limit: u32,
        reply: Reply<Vec<UrlMatch>>,
    },
    DeleteVisits {
        ids: Vec<VisitId>,
        reply: Reply<DeleteSummary>,
    },
    DeleteHost {
        host: String,
        reply: Reply<DeleteSummary>,
    },
    DeleteRange {
        from_ms: i64,
        to_ms: i64,
        reply: Reply<DeleteSummary>,
    },
    TopSites {
        limit: u32,
        reply: Reply<Vec<TopSite>>,
    },
}

/// Serves one request on the actor thread. A requester that stopped waiting is ignored.
pub(crate) fn dispatch(db: &mut HistoryDb, request: HistoryRequest) {
    use HistoryRequest as R;
    match request {
        R::RecordVisit {
            url,
            title,
            visit_ms,
            transition,
            reply,
        } => drop(reply.send(db.record_visit(&url, &title, visit_ms, transition))),
        R::RecordVisits { visits, reply } => drop(reply.send(db.record_visits(&visits))),
        R::UpdateTitle { url, title, reply } => drop(reply.send(db.update_title(&url, &title))),
        R::Suggest { text, limit, reply } => drop(reply.send(db.suggest(&text, limit))),
        R::DeleteUrl { url, reply } => drop(reply.send(db.delete_url(&url))),
        R::Query {
            text,
            before,
            limit,
            reply,
        } => drop(reply.send(db.query(text.as_deref(), before, limit))),
        R::Search { text, limit, reply } => drop(reply.send(db.search(&text, limit))),
        R::DeleteVisits { ids, reply } => drop(reply.send(db.delete_visits(&ids))),
        R::DeleteHost { host, reply } => drop(reply.send(db.delete_host(&host))),
        R::DeleteRange {
            from_ms,
            to_ms,
            reply,
        } => drop(reply.send(db.delete_range(from_ms, to_ms))),
        R::TopSites { limit, reply } => drop(reply.send(db.top_sites(limit))),
    }
}

/// Access to browsing history, served by the IO actor thread. Cheap to clone; every method
/// blocks until the actor has answered. Times are milliseconds since the Unix epoch and are
/// always supplied by the caller (the store never reads the clock). Text is stored in NFC.
#[derive(Debug, Clone)]
pub struct HistoryHandle {
    client: Client,
}

impl HistoryHandle {
    pub(crate) fn new(client: Client) -> Self {
        HistoryHandle { client }
    }

    /// Records a visit to `url` at `visit_ms` and returns its id. Written immediately, in its
    /// own transaction. A new URL is added with `title`; for a known URL a non-empty `title`
    /// replaces the stored one and an empty one keeps it. `visit_count` grows for every
    /// transition except [`Transition::Reload`]; `typed_count` grows only for
    /// [`Transition::Typed`]. Deciding which navigations are recorded (top-level, committed,
    /// `http`/`https` only) is the caller's job.
    pub fn record_visit(
        &self,
        url: &str,
        title: &str,
        visit_ms: i64,
        transition: Transition,
    ) -> Result<VisitId> {
        self.client.call(|reply| {
            Request::History(HistoryRequest::RecordVisit {
                url: url.to_owned(),
                title: title.to_owned(),
                visit_ms,
                transition,
                reply,
            })
        })
    }

    /// Records several visits in one transaction (the core's batched flush, design D6) and returns
    /// their ids in order. Each visit is recorded as by [`HistoryHandle::record_visit`]; if one
    /// fails, none is recorded.
    pub fn record_visits(&self, visits: &[NewVisit]) -> Result<Vec<VisitId>> {
        self.client.call(|reply| {
            Request::History(HistoryRequest::RecordVisits {
                visits: visits.to_vec(),
                reply,
            })
        })
    }

    /// Sets the title of `url`. Returns `false` when the URL is not in history.
    pub fn update_title(&self, url: &str, title: &str) -> Result<bool> {
        self.client.call(|reply| {
            Request::History(HistoryRequest::UpdateTitle {
                url: url.to_owned(),
                title: title.to_owned(),
                reply,
            })
        })
    }

    /// One page of visits, newest first (the `history.query` command). `text` restricts the
    /// visits to URLs whose title or URL contains every word of it, as a word prefix,
    /// case- and Vietnamese diacritic-insensitively; it is matched literally, never as query
    /// syntax. Absent or blank `text` lists every visit. `before` returns only visits strictly
    /// older than it. A page holds at most `limit` visits, except that it is extended to keep
    /// visits sharing its last timestamp together; `next_before` is set when older visits exist.
    pub fn query(
        &self,
        text: Option<&str>,
        before: Option<i64>,
        limit: u32,
    ) -> Result<HistoryPage> {
        self.client.call(|reply| {
            Request::History(HistoryRequest::Query {
                text: text.map(str::to_owned),
                before,
                limit,
                reply,
            })
        })
    }

    /// Distinct URLs matching `text` (same matching as [`HistoryHandle::query`]), ranked by
    /// relevance (BM25, a title hit weighing twice a URL hit), then by most recent visit. Blank
    /// `text` returns nothing.
    pub fn search(&self, text: &str, limit: u32) -> Result<Vec<UrlMatch>> {
        self.client.call(|reply| {
            Request::History(HistoryRequest::Search {
                text: text.to_owned(),
                limit,
                reply,
            })
        })
    }

    /// Starts looking up omnibox suggestion candidates for `text` and returns without waiting
    /// (the browser thread polls the answer). Candidates are the URLs that `text` is a prefix of
    /// (after the scheme and an optional `www.`; most typed and visited first), then the URLs
    /// [`HistoryHandle::search`] finds, without duplicates and at most `limit` in all, each with
    /// its latest visits for ranking. Blank `text` finds nothing.
    pub fn suggest(&self, text: &str, limit: u32) -> Pending<Vec<SuggestCandidate>> {
        self.client.send(|reply| {
            Request::History(HistoryRequest::Suggest {
                text: text.to_owned(),
                limit,
                reply,
            })
        })
    }

    /// Deletes every visit to exactly `url` (omnibox suggestion removal) and the URL entry with
    /// its search-index row. An unknown URL deletes nothing.
    pub fn delete_url(&self, url: &str) -> Result<DeleteSummary> {
        self.client.call(|reply| {
            Request::History(HistoryRequest::DeleteUrl {
                url: url.to_owned(),
                reply,
            })
        })
    }

    /// Deletes the given visits; a URL left without visits is removed with its search-index
    /// row. Unknown ids are ignored.
    pub fn delete_visits(&self, ids: &[VisitId]) -> Result<DeleteSummary> {
        self.client.call(|reply| {
            Request::History(HistoryRequest::DeleteVisits {
                ids: ids.to_vec(),
                reply,
            })
        })
    }

    /// Deletes every visit to a site: all URLs whose host equals `host` exactly (compared
    /// case-insensitively, IDNA-normalized, ignoring scheme, port and a trailing dot).
    /// Subdomains are separate sites: `example.com` does not delete `www.example.com`.
    /// Returns [`crate::StorageError::InvalidInput`] when `host` is not a bare host name.
    pub fn delete_host(&self, host: &str) -> Result<DeleteSummary> {
        self.client.call(|reply| {
            Request::History(HistoryRequest::DeleteHost {
                host: host.to_owned(),
                reply,
            })
        })
    }

    /// Deletes every visit with `from_ms <= visit_ms < to_ms`.
    pub fn delete_range(&self, from_ms: i64, to_ms: i64) -> Result<DeleteSummary> {
        self.client.call(|reply| {
            Request::History(HistoryRequest::DeleteRange {
                from_ms,
                to_ms,
                reply,
            })
        })
    }

    /// Deletes every visit in `range` counted back from `now_ms` (visits dated after `now_ms`
    /// are included); [`TimeRange::AllTime`] deletes everything.
    pub fn delete_time_range(&self, range: TimeRange, now_ms: i64) -> Result<DeleteSummary> {
        let from_ms = range
            .duration_ms()
            .map_or(i64::MIN, |d| now_ms.saturating_sub(d));
        self.delete_range(from_ms, i64::MAX)
    }

    /// The most visited URLs (reloads not counted), most recent first among equals.
    pub fn top_sites(&self, limit: u32) -> Result<Vec<TopSite>> {
        self.client
            .call(|reply| Request::History(HistoryRequest::TopSites { limit, reply }))
    }

    /// Returns once every request sent before it has been applied.
    pub fn flush(&self) -> Result<()> {
        self.client.flush()
    }

    /// Stops the IO actor (history and preferences), closing the databases, and waits for its
    /// thread to end. Later calls on any handle return [`crate::StorageError::Closed`].
    pub fn shutdown(&self) -> Result<()> {
        self.client.shutdown()
    }
}

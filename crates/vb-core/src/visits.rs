//! Visit recording (browsing-history "record visits", design D6 batching).
//!
//! The browser records a visit for every committed top-level navigation of web content to an
//! `http` or `https` URL. Visits are buffered on the browser thread and written in one batch when
//! [`FLUSH_COUNT`] are waiting, [`FLUSH_AFTER_MS`] after the oldest was buffered, before any
//! history deletion, and on shutdown. Title changes patch the buffered visit, or are written with
//! the next batch when the visit was already written.

use url::Url;
use vb_engine::NavId;
use vb_protocol::TabId;
use vb_storage::{NewVisit, Transition};

/// Buffered visits that trigger an immediate write.
pub const FLUSH_COUNT: usize = 50;
/// Longest time a visit waits in the buffer.
pub const FLUSH_AFTER_MS: u64 = 1000;

/// Whether a committed top-level URL is recorded: `http` and `https` only (internal pages,
/// `data:`, `about:`, `file:` and other schemes are not).
pub fn is_recorded(url: &Url) -> bool {
    matches!(url.scheme(), "http" | "https")
}

#[derive(Debug, Clone, PartialEq, Eq)]
struct Entry {
    visit: NewVisit,
    tab: TabId,
    nav: NavId,
    buffered_at: u64,
}

/// What a flush writes.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct Batch {
    /// Visits, oldest first.
    pub visits: Vec<NewVisit>,
    /// Title changes for visits written earlier: URL and new title.
    pub titles: Vec<(String, String)>,
}

impl Batch {
    /// Whether there is nothing to write.
    pub fn is_empty(&self) -> bool {
        self.visits.is_empty() && self.titles.is_empty()
    }
}

/// The buffer of visits not yet written.
#[derive(Debug, Default)]
pub struct VisitBuffer {
    entries: Vec<Entry>,
    titles: Vec<(String, String)>,
}

impl VisitBuffer {
    /// Buffers a visit to `url` committed by navigation `nav` of `tab`. Returns whether the buffer
    /// is full and must be written now.
    #[allow(clippy::too_many_arguments)]
    pub fn record(
        &mut self,
        tab: TabId,
        nav: NavId,
        url: &Url,
        title: &str,
        transition: Transition,
        unix_ms: i64,
        now_ms: u64,
    ) -> bool {
        self.entries.push(Entry {
            visit: NewVisit {
                url: url.to_string(),
                title: title.to_owned(),
                visit_ms: unix_ms,
                transition,
            },
            tab,
            nav,
            buffered_at: now_ms,
        });
        self.entries.len() >= FLUSH_COUNT
    }

    /// The page of `tab` at `url` changed its title. An empty title is ignored.
    pub fn set_title(&mut self, tab: TabId, url: &str, title: &str) {
        if title.is_empty() {
            return;
        }
        match self.entries.iter_mut().rev().find(|e| e.tab == tab) {
            Some(e) if e.visit.url == url => e.visit.title = title.to_owned(),
            _ => {
                self.titles.retain(|(u, _)| u != url);
                self.titles.push((url.to_owned(), title.to_owned()));
            }
        }
    }

    /// Drops the visit buffered for navigation `nav` of `tab` (it failed after committing).
    pub fn discard(&mut self, tab: TabId, nav: NavId) {
        self.entries.retain(|e| !(e.tab == tab && e.nav == nav));
    }

    /// When the buffer must be written (monotonic ms), if it holds anything.
    pub fn deadline(&self) -> Option<u64> {
        let oldest = self.entries.iter().map(|e| e.buffered_at).min();
        match (oldest, self.titles.is_empty()) {
            (Some(t), _) => Some(t + FLUSH_AFTER_MS),
            // Title-only changes go out with the regular cadence too.
            (None, false) => Some(0),
            (None, true) => None,
        }
    }

    /// Whether the buffer must be written at `now_ms`.
    pub fn due(&self, now_ms: u64) -> bool {
        self.entries.len() >= FLUSH_COUNT || self.deadline().is_some_and(|d| d <= now_ms)
    }

    /// Takes everything buffered.
    pub fn take(&mut self) -> Batch {
        Batch {
            visits: std::mem::take(&mut self.entries)
                .into_iter()
                .map(|e| e.visit)
                .collect(),
            titles: std::mem::take(&mut self.titles),
        }
    }

    /// Number of buffered visits.
    pub fn len(&self) -> usize {
        self.entries.len()
    }

    /// Whether nothing is buffered.
    pub fn is_empty(&self) -> bool {
        self.entries.is_empty() && self.titles.is_empty()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn url(s: &str) -> Url {
        Url::parse(s).unwrap()
    }

    #[test]
    fn records_only_web_urls() {
        assert!(is_recorded(&url("https://example.com/")));
        assert!(is_recorded(&url("http://example.com/")));
        for s in [
            "vietbrowser://settings/",
            "about:blank",
            "data:text/plain,hi",
            "file:///tmp/x",
        ] {
            assert!(!is_recorded(&url(s)), "{s}");
        }
    }

    #[test]
    fn flushes_after_fifty_visits_or_one_second() {
        let mut b = VisitBuffer::default();
        assert_eq!(b.deadline(), None);
        for i in 0..49 {
            let full = b.record(
                TabId(1),
                NavId(i),
                &url("https://example.com/"),
                "",
                Transition::Link,
                0,
                100,
            );
            assert!(!full);
        }
        assert_eq!(b.deadline(), Some(1100));
        assert!(!b.due(1099));
        assert!(b.due(1100));
        assert!(b.record(
            TabId(1),
            NavId(50),
            &url("https://example.com/"),
            "",
            Transition::Link,
            0,
            100
        ));
        assert!(b.due(100));
        assert_eq!(b.take().visits.len(), 50);
        assert!(b.is_empty());
    }

    #[test]
    fn titles_patch_the_buffered_visit_or_wait_for_the_next_batch() {
        let mut b = VisitBuffer::default();
        let u = url("https://example.com/");
        b.record(TabId(1), NavId(1), &u, "", Transition::Typed, 5, 0);
        b.set_title(TabId(1), u.as_str(), "Trang chủ");
        let batch = b.take();
        assert_eq!(batch.visits[0].title, "Trang chủ");
        assert!(batch.titles.is_empty());
        b.set_title(TabId(1), u.as_str(), "Mới");
        b.set_title(TabId(1), u.as_str(), "");
        assert_eq!(b.take().titles, [(u.to_string(), "Mới".to_owned())]);
    }

    #[test]
    fn a_discarded_navigation_leaves_no_visit() {
        let mut b = VisitBuffer::default();
        b.record(
            TabId(1),
            NavId(1),
            &url("https://a.example/"),
            "",
            Transition::Link,
            0,
            0,
        );
        b.record(
            TabId(2),
            NavId(1),
            &url("https://b.example/"),
            "",
            Transition::Link,
            0,
            0,
        );
        b.discard(TabId(1), NavId(1));
        assert_eq!(b.len(), 1);
        assert_eq!(b.take().visits[0].url, "https://b.example/");
    }
}

//! The history database. Owned by the IO actor thread; every write is one transaction that
//! keeps `urls`, `visits` and `urls_fts` consistent.

use super::search::{TextFilter, text_filter};
use super::{DeleteSummary, NewVisit, RECENT_VISITS, SuggestCandidate, Transition, UrlMatch};
use crate::error::{Result, StorageError};
use rusqlite::types::Value;
use rusqlite::{
    Connection, OptionalExtension, Transaction, TransactionBehavior, params, params_from_iter,
};
use std::collections::BTreeSet;
use vb_i18n::{fold, nfc};
use vb_protocol::{HistoryEntry, HistoryPage, TopSite, VisitId};

/// The history database (`history.sqlite`, schema in `migrations/history/`).
#[derive(Debug)]
pub(crate) struct HistoryDb {
    conn: Connection,
}

/// A restriction of visits to URLs matching search text, as an SQL condition on `v.url_id`
/// with its parameters.
struct UrlFilter {
    sql: &'static str,
    params: Vec<Value>,
}

impl UrlFilter {
    fn new(filter: TextFilter) -> Self {
        match filter {
            TextFilter::All => UrlFilter {
                sql: "1",
                params: Vec::new(),
            },
            TextFilter::Match(expr) => UrlFilter {
                sql: "v.url_id IN (SELECT rowid FROM urls_fts WHERE urls_fts MATCH ?)",
                params: vec![Value::Text(expr)],
            },
            TextFilter::Substring(text) => UrlFilter {
                sql: "v.url_id IN (SELECT rowid FROM urls_fts \
                      WHERE instr(title_f, ?) > 0 OR instr(url_f, ?) > 0)",
                params: vec![Value::Text(text.clone()), Value::Text(text)],
            },
        }
    }
}

impl HistoryDb {
    /// Wraps a connection opened and migrated by [`crate::open::open_store`].
    pub(crate) fn new(conn: Connection) -> Self {
        HistoryDb { conn }
    }

    /// The underlying connection (tests only).
    #[cfg(test)]
    pub(crate) fn conn(&self) -> &Connection {
        &self.conn
    }

    fn write_tx(&mut self) -> Result<Transaction<'_>> {
        Ok(self
            .conn
            .transaction_with_behavior(TransactionBehavior::Immediate)?)
    }

    /// Records one visit and returns its id. See [`super::HistoryHandle::record_visit`].
    pub(crate) fn record_visit(
        &mut self,
        url: &str,
        title: &str,
        visit_ms: i64,
        transition: Transition,
    ) -> Result<VisitId> {
        let tx = self.write_tx()?;
        let id = insert_visit(&tx, url, title, visit_ms, transition)?;
        tx.commit()?;
        Ok(id)
    }

    /// Records visits in one transaction. See [`super::HistoryHandle::record_visits`].
    pub(crate) fn record_visits(&mut self, visits: &[NewVisit]) -> Result<Vec<VisitId>> {
        let tx = self.write_tx()?;
        let mut ids = Vec::with_capacity(visits.len());
        for v in visits {
            ids.push(insert_visit(
                &tx,
                &v.url,
                &v.title,
                v.visit_ms,
                v.transition,
            )?);
        }
        tx.commit()?;
        Ok(ids)
    }

    /// Records many visits in one transaction (benchmark set-up).
    #[cfg(test)]
    pub(crate) fn record_visits_bulk<'a>(
        &mut self,
        visits: impl IntoIterator<Item = (&'a str, &'a str, i64, Transition)>,
    ) -> Result<()> {
        let tx = self.write_tx()?;
        for (url, title, visit_ms, transition) in visits {
            insert_visit(&tx, url, title, visit_ms, transition)?;
        }
        tx.commit()?;
        Ok(())
    }

    /// Sets the title of a recorded URL. Returns whether the URL is in history.
    pub(crate) fn update_title(&mut self, url: &str, title: &str) -> Result<bool> {
        let tx = self.write_tx()?;
        let Some((id, old)) = find_url(&tx, &nfc(url))? else {
            return Ok(false);
        };
        let title = nfc(title);
        if title != old {
            set_title(&tx, id, &title)?;
        }
        tx.commit()?;
        Ok(true)
    }

    /// One page of visits, newest first. See [`super::HistoryHandle::query`].
    pub(crate) fn query(
        &self,
        text: Option<&str>,
        before: Option<i64>,
        limit: u32,
    ) -> Result<HistoryPage> {
        let filter = UrlFilter::new(text_filter(text));
        let limit = limit as usize;
        if limit == 0 {
            return Ok(page(Vec::new(), None));
        }
        let mut entries = self.visits(
            &filter,
            "v.visit_ms < ? ORDER BY v.visit_ms DESC, v.id DESC LIMIT ?",
            &[
                Value::Integer(before.unwrap_or(i64::MAX)),
                Value::Integer(limit as i64 + 1),
            ],
        )?;
        if entries.len() <= limit {
            return Ok(page(entries, None));
        }
        let boundary = entries[limit - 1].visit_ms;
        if entries[limit].visit_ms != boundary {
            entries.truncate(limit);
            return Ok(page(entries, Some(boundary)));
        }
        // The page would end inside a group of visits sharing one timestamp (a redirect chain,
        // for example). Paging resumes strictly before a timestamp, so the page takes the whole
        // group rather than skip part of it.
        entries.retain(|e| e.visit_ms > boundary);
        entries.extend(self.visits(
            &filter,
            "v.visit_ms = ? ORDER BY v.id DESC",
            &[Value::Integer(boundary)],
        )?);
        let more: bool = self.conn.query_row(
            &format!(
                "SELECT EXISTS (SELECT 1 FROM visits v WHERE {} AND v.visit_ms < ?)",
                filter.sql
            ),
            params_from_iter(filter.params.iter().chain([&Value::Integer(boundary)])),
            |r| r.get(0),
        )?;
        Ok(page(entries, more.then_some(boundary)))
    }

    fn visits(&self, filter: &UrlFilter, tail: &str, extra: &[Value]) -> Result<Vec<HistoryEntry>> {
        let sql = format!(
            "SELECT v.id, u.url, u.title, v.visit_ms FROM visits v JOIN urls u ON u.id = v.url_id \
             WHERE {} AND {tail}",
            filter.sql
        );
        let mut stmt = self.conn.prepare_cached(&sql)?;
        let rows = stmt.query_map(params_from_iter(filter.params.iter().chain(extra)), |r| {
            Ok(HistoryEntry {
                id: VisitId(r.get(0)?),
                url: r.get(1)?,
                title: r.get(2)?,
                visit_ms: r.get(3)?,
            })
        })?;
        Ok(rows.collect::<rusqlite::Result<_>>()?)
    }

    /// URLs matching `text`, best first. See [`super::HistoryHandle::search`].
    pub(crate) fn search(&self, text: &str, limit: u32) -> Result<Vec<UrlMatch>> {
        const COLUMNS: &str = "u.url, u.title, u.visit_count, u.typed_count, u.last_visit_ms";
        let (sql, mut params) = match text_filter(Some(text)) {
            TextFilter::All => return Ok(Vec::new()),
            // bm25: lower is better; a title hit weighs twice a URL hit.
            TextFilter::Match(expr) => (
                format!(
                    "SELECT {COLUMNS} FROM urls_fts JOIN urls u ON u.id = urls_fts.rowid \
                     WHERE urls_fts MATCH ? \
                     ORDER BY bm25(urls_fts, 2.0, 1.0), u.last_visit_ms DESC LIMIT ?"
                ),
                vec![Value::Text(expr)],
            ),
            TextFilter::Substring(s) => (
                format!(
                    "SELECT {COLUMNS} FROM urls_fts JOIN urls u ON u.id = urls_fts.rowid \
                     WHERE instr(title_f, ?) > 0 OR instr(url_f, ?) > 0 \
                     ORDER BY u.last_visit_ms DESC LIMIT ?"
                ),
                vec![Value::Text(s.clone()), Value::Text(s)],
            ),
        };
        params.push(Value::Integer(i64::from(limit)));
        let mut stmt = self.conn.prepare_cached(&sql)?;
        let rows = stmt.query_map(params_from_iter(params), |r| {
            Ok(UrlMatch {
                url: r.get(0)?,
                title: r.get(1)?,
                visit_count: r.get(2)?,
                typed_count: r.get(3)?,
                last_visit_ms: r.get(4)?,
            })
        })?;
        Ok(rows.collect::<rusqlite::Result<_>>()?)
    }

    /// Suggestion candidates for omnibox text. See [`super::HistoryHandle::suggest`].
    pub(crate) fn suggest(&self, text: &str, limit: u32) -> Result<Vec<SuggestCandidate>> {
        let typed = nfc(text.trim()).to_lowercase();
        if typed.is_empty() || limit == 0 {
            return Ok(Vec::new());
        }
        let mut out: Vec<SuggestCandidate> = Vec::new();
        if !typed.contains(char::is_whitespace) {
            let prefixes: Vec<String> =
                if typed.starts_with("http://") || typed.starts_with("https://") {
                    vec![typed.clone()]
                } else {
                    ["https://", "http://", "https://www.", "http://www."]
                        .iter()
                        .map(|s| format!("{s}{typed}"))
                        .collect()
                };
            // `char(1114111)` (U+10FFFF) sorts after every character a URL can continue with,
            // so the range is exactly the URLs starting with the prefix and uses the URL index.
            let mut stmt = self.conn.prepare_cached(
                "SELECT url, title, visit_count, typed_count, last_visit_ms FROM urls \
                 WHERE url >= ?1 AND url < ?1 || char(1114111) \
                 ORDER BY typed_count DESC, visit_count DESC, last_visit_ms DESC LIMIT ?2",
            )?;
            for prefix in prefixes {
                let rows = stmt.query_map(params![prefix, i64::from(limit)], |r| {
                    Ok(SuggestCandidate {
                        url: r.get(0)?,
                        title: r.get(1)?,
                        visit_count: r.get(2)?,
                        typed_count: r.get(3)?,
                        last_visit_ms: r.get(4)?,
                        url_prefix_match: true,
                        recent_visits: Vec::new(),
                    })
                })?;
                for c in rows {
                    let c = c?;
                    if !out.iter().any(|o| o.url == c.url) {
                        out.push(c);
                    }
                }
            }
            out.sort_by(|a, b| {
                (b.typed_count, b.visit_count, b.last_visit_ms).cmp(&(
                    a.typed_count,
                    a.visit_count,
                    a.last_visit_ms,
                ))
            });
            out.truncate(limit as usize);
        }
        for m in self.search(text, limit)? {
            if out.len() >= limit as usize {
                break;
            }
            if !out.iter().any(|o| o.url == m.url) {
                out.push(SuggestCandidate {
                    url: m.url,
                    title: m.title,
                    visit_count: m.visit_count,
                    typed_count: m.typed_count,
                    last_visit_ms: m.last_visit_ms,
                    url_prefix_match: false,
                    recent_visits: Vec::new(),
                });
            }
        }
        let mut recent = self.conn.prepare_cached(
            "SELECT v.visit_ms, v.transition FROM visits v JOIN urls u ON u.id = v.url_id \
             WHERE u.url = ?1 ORDER BY v.visit_ms DESC, v.id DESC LIMIT ?2",
        )?;
        for c in &mut out {
            c.recent_visits = recent
                .query_map(params![c.url, RECENT_VISITS as i64], |r| {
                    Ok((r.get(0)?, Transition::from_code(r.get(1)?)))
                })?
                .collect::<rusqlite::Result<_>>()?;
        }
        Ok(out)
    }

    /// Most visited URLs first (ties: most recent first).
    pub(crate) fn top_sites(&self, limit: u32) -> Result<Vec<TopSite>> {
        let mut stmt = self.conn.prepare_cached(
            "SELECT url, title FROM urls WHERE visit_count > 0 \
             ORDER BY visit_count DESC, last_visit_ms DESC LIMIT ?1",
        )?;
        let rows = stmt.query_map([i64::from(limit)], |r| {
            Ok(TopSite {
                url: r.get(0)?,
                title: r.get(1)?,
            })
        })?;
        Ok(rows.collect::<rusqlite::Result<_>>()?)
    }

    /// Deletes visits by id. See [`super::HistoryHandle::delete_visits`].
    pub(crate) fn delete_visits(&mut self, ids: &[VisitId]) -> Result<DeleteSummary> {
        self.delete_with(|tx| {
            let mut visits = 0;
            let mut touched = BTreeSet::new();
            let mut delete =
                tx.prepare_cached("DELETE FROM visits WHERE id = ?1 RETURNING url_id")?;
            for id in ids {
                if let Some(url_id) = delete.query_row([id.get()], |r| r.get(0)).optional()? {
                    visits += 1;
                    touched.insert(url_id);
                }
            }
            let urls = prune_urls(tx, &touched)?;
            Ok(DeleteSummary { visits, urls })
        })
    }

    /// Deletes every visit to exactly `url`. See [`super::HistoryHandle::delete_url`].
    pub(crate) fn delete_url(&mut self, url: &str) -> Result<DeleteSummary> {
        let url = nfc(url);
        self.delete_with(|tx| {
            let Some((id, _)) = find_url(tx, &url)? else {
                return Ok(DeleteSummary::default());
            };
            let visits = tx
                .prepare_cached("DELETE FROM visits WHERE url_id = ?1")?
                .execute([id])? as u64;
            remove_url(tx, id)?;
            Ok(DeleteSummary { visits, urls: 1 })
        })
    }

    /// Deletes every visit in `[from_ms, to_ms)`. See [`super::HistoryHandle::delete_range`].
    pub(crate) fn delete_range(&mut self, from_ms: i64, to_ms: i64) -> Result<DeleteSummary> {
        self.delete_with(|tx| {
            let touched: BTreeSet<i64> = tx
                .prepare(
                    "SELECT DISTINCT url_id FROM visits WHERE visit_ms >= ?1 AND visit_ms < ?2",
                )?
                .query_map(params![from_ms, to_ms], |r| r.get(0))?
                .collect::<rusqlite::Result<_>>()?;
            let visits = tx.execute(
                "DELETE FROM visits WHERE visit_ms >= ?1 AND visit_ms < ?2",
                params![from_ms, to_ms],
            )? as u64;
            let urls = prune_urls(tx, &touched)?;
            Ok(DeleteSummary { visits, urls })
        })
    }

    /// Deletes every visit to URLs whose host is exactly `host`. See
    /// [`super::HistoryHandle::delete_host`].
    pub(crate) fn delete_host(&mut self, host: &str) -> Result<DeleteSummary> {
        let host = normalize_host(host)?;
        self.delete_with(|tx| {
            let mut ids = Vec::new();
            {
                let mut stmt = tx.prepare("SELECT id, url FROM urls")?;
                let mut rows = stmt.query([])?;
                while let Some(row) = rows.next()? {
                    let url: String = row.get(1)?;
                    if url_host(&url).as_deref() == Some(host.as_str()) {
                        ids.push(row.get::<_, i64>(0)?);
                    }
                }
            }
            let mut summary = DeleteSummary::default();
            let mut delete_visits = tx.prepare_cached("DELETE FROM visits WHERE url_id = ?1")?;
            for id in ids {
                summary.visits += delete_visits.execute([id])? as u64;
                remove_url(tx, id)?;
                summary.urls += 1;
            }
            Ok(summary)
        })
    }

    /// Runs a deletion in one transaction and scrubs what it leaves behind: the full-text index
    /// is optimized in the same transaction (merging its segments drops every trace of deleted
    /// rows), then the WAL is checkpointed and truncated so deleted text does not linger there.
    /// With `secure_delete` on, freed pages are zeroed.
    fn delete_with(
        &mut self,
        delete: impl FnOnce(&Transaction<'_>) -> Result<DeleteSummary>,
    ) -> Result<DeleteSummary> {
        let tx = self.write_tx()?;
        let summary = delete(&tx)?;
        if summary == DeleteSummary::default() {
            tx.commit()?;
            return Ok(summary);
        }
        tx.execute("INSERT INTO urls_fts(urls_fts) VALUES ('optimize')", [])?;
        tx.commit()?;
        self.checkpoint_truncate()?;
        Ok(summary)
    }

    /// Copies the WAL into the database file and truncates the WAL to zero bytes.
    pub(crate) fn checkpoint_truncate(&self) -> Result<()> {
        self.conn
            .query_row("PRAGMA wal_checkpoint(TRUNCATE)", [], |_| Ok(()))?;
        Ok(())
    }

    /// Closes the connection, reporting any error.
    pub(crate) fn close(self) -> Result<()> {
        self.conn.close().map_err(|(_, e)| e.into())
    }
}

fn page(entries: Vec<HistoryEntry>, next_before: Option<i64>) -> HistoryPage {
    HistoryPage {
        entries,
        next_before,
    }
}

fn find_url(conn: &Connection, url: &str) -> Result<Option<(i64, String)>> {
    Ok(conn
        .prepare_cached("SELECT id, title FROM urls WHERE url = ?1")?
        .query_row([url], |r| Ok((r.get(0)?, r.get(1)?)))
        .optional()?)
}

/// Inserts a visit, creating or updating its URL row and search-index row.
fn insert_visit(
    conn: &Connection,
    url: &str,
    title: &str,
    visit_ms: i64,
    transition: Transition,
) -> Result<VisitId> {
    if url.is_empty() {
        return Err(StorageError::InvalidInput("empty URL".into()));
    }
    let url = nfc(url);
    let title = nfc(title);
    let counted = i64::from(transition.counts_as_visit());
    let typed = i64::from(transition.counts_as_typed());
    let url_id = match find_url(conn, &url)? {
        None => {
            conn.prepare_cached(
                "INSERT INTO urls (url, title, visit_count, typed_count, last_visit_ms) \
                 VALUES (?1, ?2, ?3, ?4, ?5)",
            )?
            .execute(params![url, title, counted, typed, visit_ms])?;
            let id = conn.last_insert_rowid();
            conn.prepare_cached(
                "INSERT INTO urls_fts (rowid, title_f, url_f) VALUES (?1, ?2, ?3)",
            )?
            .execute(params![id, fold(&title), fold(&url)])?;
            id
        }
        Some((id, old_title)) => {
            conn.prepare_cached(
                "UPDATE urls SET visit_count = visit_count + ?2, typed_count = typed_count + ?3, \
                 last_visit_ms = max(last_visit_ms, ?4) WHERE id = ?1",
            )?
            .execute(params![id, counted, typed, visit_ms])?;
            // A visit committed before the page has a title keeps the title already known.
            if !title.is_empty() && title != old_title {
                set_title(conn, id, &title)?;
            }
            id
        }
    };
    conn.prepare_cached("INSERT INTO visits (url_id, visit_ms, transition) VALUES (?1, ?2, ?3)")?
        .execute(params![url_id, visit_ms, transition.code()])?;
    Ok(VisitId(conn.last_insert_rowid()))
}

fn set_title(conn: &Connection, id: i64, title: &str) -> Result<()> {
    conn.prepare_cached("UPDATE urls SET title = ?2 WHERE id = ?1")?
        .execute(params![id, title])?;
    conn.prepare_cached("UPDATE urls_fts SET title_f = ?2 WHERE rowid = ?1")?
        .execute(params![id, fold(title)])?;
    Ok(())
}

/// Deletes a URL row and its search-index row (its visits must already be gone).
fn remove_url(conn: &Connection, id: i64) -> Result<()> {
    conn.prepare_cached("DELETE FROM urls_fts WHERE rowid = ?1")?
        .execute([id])?;
    conn.prepare_cached("DELETE FROM urls WHERE id = ?1")?
        .execute([id])?;
    Ok(())
}

/// After visits were deleted: removes the URLs in `touched` that have no visit left and
/// recomputes the counters of the others. Returns the number of URLs removed.
fn prune_urls(conn: &Connection, touched: &BTreeSet<i64>) -> Result<u64> {
    let mut removed = 0;
    let mut stats = conn.prepare_cached(
        "SELECT count(*), coalesce(sum(transition <> ?2), 0), coalesce(sum(transition = ?3), 0), \
         max(visit_ms) FROM visits WHERE url_id = ?1",
    )?;
    let mut update = conn.prepare_cached(
        "UPDATE urls SET visit_count = ?2, typed_count = ?3, last_visit_ms = ?4 WHERE id = ?1",
    )?;
    for &id in touched {
        let (count, counted, typed, last): (i64, i64, i64, Option<i64>) = stats.query_row(
            params![id, Transition::Reload.code(), Transition::Typed.code()],
            |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?)),
        )?;
        match last {
            Some(last) if count > 0 => {
                update.execute(params![id, counted, typed, last])?;
            }
            _ => {
                remove_url(conn, id)?;
                removed += 1;
            }
        }
    }
    Ok(removed)
}

/// The host of `url` without a trailing dot, if it parses and has one.
fn url_host(url: &str) -> Option<String> {
    let parsed = url::Url::parse(url).ok()?;
    Some(parsed.host_str()?.trim_end_matches('.').to_owned())
}

/// Normalizes a host given for site deletion the way stored URLs are normalized (lowercase,
/// IDNA to punycode, no trailing dot). Rejects anything that is not a bare host.
fn normalize_host(host: &str) -> Result<String> {
    let invalid = || StorageError::InvalidInput(format!("not a host name: {host:?}"));
    let h = host.trim().trim_end_matches('.');
    if h.is_empty() || h.contains(['/', '\\', '?', '#', '@']) || h.contains(char::is_whitespace) {
        return Err(invalid());
    }
    let parsed = url::Url::parse(&format!("http://{h}/")).map_err(|_| invalid())?;
    if parsed.port().is_some() {
        return Err(invalid());
    }
    parsed.host_str().map(str::to_owned).ok_or_else(invalid)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn hosts_normalize_like_urls() {
        assert_eq!(normalize_host("Example.COM").unwrap(), "example.com");
        assert_eq!(normalize_host("example.com.").unwrap(), "example.com");
        assert_eq!(normalize_host("bücher.de").unwrap(), "xn--bcher-kva.de");
        assert_eq!(normalize_host("[::1]").unwrap(), "[::1]");
        for bad in [
            "",
            " ",
            "a b",
            "a/b",
            "user@host",
            "host:8080",
            "a?b",
            "a#b",
        ] {
            assert!(normalize_host(bad).is_err(), "{bad:?}");
        }
        assert_eq!(
            url_host("https://WWW.Example.com.:8443/x?y").as_deref(),
            Some("www.example.com")
        );
        assert_eq!(url_host("not a url"), None);
    }
}

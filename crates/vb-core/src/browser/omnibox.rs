//! Omnibox queries and submissions (omnibox spec). Suggestion lookups run on the IO actor and
//! are polled; an answer for a query that is no longer the tab's latest is dropped.

use super::{Core, not_found, storage_error};
use crate::settings::PrefsBackend;
use crate::suggest::{self, Query};
use serde_json::Value;
use url::Url;
use vb_engine::EngineHost;
use vb_omnibox::{Classification, classify};
use vb_protocol::{
    Disposition, ErrorBody, Event, OmniboxQuery, OmniboxSubmit, OmniboxSuggestions, QueryId, TabId,
    WindowId,
};
use vb_security::url_policy::internal_url;
use vb_storage::{Pending, SuggestCandidate, Transition};

/// What a suggestion lookup is for.
#[derive(Debug)]
pub(crate) struct SuggestMeta {
    tab: TabId,
    window: WindowId,
    query: QueryId,
    text: String,
    cursor: u32,
    allow_inline: bool,
}

/// A suggestion lookup in flight.
#[derive(Debug)]
pub(crate) struct PendingSuggest {
    meta: SuggestMeta,
    answer: Pending<Vec<SuggestCandidate>>,
}

impl<E: EngineHost, B: PrefsBackend> Core<E, B> {
    /// `omnibox.query`: records the tab's draft and starts the suggestion lookup.
    pub fn omnibox_query(&mut self, q: OmniboxQuery) -> Result<Value, ErrorBody> {
        let tab = self.tab_in(q.window_id, q.tab_id)?;
        // Backspace or Delete removed the completion: never complete this input again.
        let allow_inline = {
            let t = self.tabs.get_mut(&tab).ok_or_else(|| not_found("tab"))?;
            if !q.allow_inline {
                t.inline_suppressed = Some(q.text.clone());
            } else if t.inline_suppressed.as_deref() != Some(q.text.as_str()) {
                t.inline_suppressed = None;
            }
            t.latest_query = Some(q.query_id);
            q.allow_inline && t.inline_suppressed.is_none()
        };
        let draft = q.text.clone();
        self.update_tab(tab, |t| t.draft = Some(draft));
        // Older lookups for the tab are stale.
        self.suggest.retain(|s| s.meta.tab != tab);
        if q.text.trim().is_empty() {
            self.emit(
                q.window_id,
                Event::OmniboxSuggestions(OmniboxSuggestions {
                    tab_id: tab,
                    query_id: q.query_id,
                    items: Vec::new(),
                    inline_completion: None,
                }),
            );
            return Ok(Value::Null);
        }
        // The lookup is local: nothing typed leaves the device.
        let answer = self.history.suggest(&q.text, suggest::CANDIDATES);
        self.suggest.push(PendingSuggest {
            meta: SuggestMeta {
                tab,
                window: q.window_id,
                query: q.query_id,
                text: q.text,
                cursor: q.cursor,
                allow_inline,
            },
            answer,
        });
        Ok(Value::Null)
    }

    /// Emits suggestions for lookups that have answered (all of them, waiting, with `block`).
    pub fn poll_suggestions(&mut self, block: bool) {
        let mut ready = Vec::new();
        for mut p in std::mem::take(&mut self.suggest) {
            if block {
                let PendingSuggest { meta, answer } = p;
                ready.push((meta, answer.wait()));
                continue;
            }
            match p.answer.try_take() {
                Some(r) => ready.push((p.meta, r)),
                None => self.suggest.push(p),
            }
        }
        let now = self.clock.unix_ms();
        for (p, result) in ready {
            let current = self
                .tabs
                .get(&p.tab)
                .is_some_and(|t| t.latest_query == Some(p.query));
            if !current {
                continue;
            }
            // A failed lookup shows only the entry for the input itself.
            let candidates = result.unwrap_or_default();
            let s = suggest::build(
                Query {
                    text: &p.text,
                    cursor: p.cursor,
                    allow_inline: p.allow_inline,
                },
                candidates,
                now,
                &self.settings.search_template(),
            );
            self.emit(
                p.window,
                Event::OmniboxSuggestions(OmniboxSuggestions {
                    tab_id: p.tab,
                    query_id: p.query,
                    items: s.items,
                    inline_completion: s.inline_completion,
                }),
            );
        }
    }

    fn clear_omnibox(&mut self, tab: TabId) {
        self.suggest.retain(|s| s.meta.tab != tab);
        if let Some(t) = self.tabs.get_mut(&tab) {
            t.latest_query = None;
            t.inline_suppressed = None;
        }
        self.update_tab(tab, |t| t.draft = None);
    }

    /// `omnibox.revert`: Escape drops the draft; the omnibox shows the committed URL again.
    pub fn omnibox_revert(&mut self, window: WindowId, tab: TabId) -> Result<Value, ErrorBody> {
        let tab = self.tab_in(window, tab)?;
        self.clear_omnibox(tab);
        Ok(Value::Null)
    }

    /// `omnibox.submit`: classifies the text and opens the URL, internal page or search.
    pub fn omnibox_submit(&mut self, s: OmniboxSubmit) -> Result<Value, ErrorBody> {
        let tab = self.tab_in(s.window_id, s.tab_id)?;
        let (url, transition) = match classify(&s.text) {
            Classification::Empty => return Ok(Value::Null),
            Classification::Url(u) => (u, Transition::Typed),
            Classification::Internal(p) => (
                Url::parse(&internal_url(p)).map_err(|_| not_found("page"))?,
                Transition::Typed,
            ),
            Classification::Search(q) => (
                self.settings.search_template().url_for(&q),
                Transition::Other,
            ),
        };
        self.clear_omnibox(tab);
        self.open_in(s.window_id, tab, url, transition, s.disposition)?;
        Ok(Value::Null)
    }

    /// Opens `url` from `tab` with a disposition.
    pub fn open_in(
        &mut self,
        window: WindowId,
        tab: TabId,
        url: Url,
        transition: Transition,
        disposition: Disposition,
    ) -> Result<(), ErrorBody> {
        match disposition {
            Disposition::CurrentTab => self.navigate(tab, url, transition),
            Disposition::NewForegroundTab | Disposition::NewBackgroundTab => {
                let index = self.index_of(tab).map_or(0, |i| i + 1);
                let foreground = disposition == Disposition::NewForegroundTab;
                self.create_tab(window, index, url, transition, foreground, None)
                    .map(|_| ())
            }
            Disposition::NewWindow => self.open_window(Some(url)).map(|_| ()),
        }
    }

    /// `omnibox.removeSuggestion`: deletes every visit to the URL.
    pub fn remove_suggestion(&mut self, url: &str) -> Result<Value, ErrorBody> {
        self.flush_visits()?;
        self.history
            .delete_url(url)
            .map_err(|e| storage_error(&e))?;
        self.broadcast(&Event::HistoryChanged(vb_protocol::Empty {}));
        Ok(Value::Null)
    }
}

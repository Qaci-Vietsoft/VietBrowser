//! Omnibox history suggestions (omnibox "history suggestions", design D8 ranking).
//!
//! The history store finds candidates for the typed text (URL-prefix matches first, then
//! diacritic-insensitive title and URL matches) with each candidate's latest visits. This module
//! ranks them by frecency, picks the inline completion, and adds the search-for-input entry:
//!
//! - **Frecency** = sum over the last 10 visits of a transition weight (typed 2, link and form 1,
//!   other 0.5, redirect 0.25, reload 0) times a recency weight (4 days 1, 14 days 0.7,
//!   31 days 0.5, 90 days 0.3, older 0.1).
//! - URL-prefix matches (the text starts the URL after its scheme and `www.`) rank above every
//!   title-only match, and typed URLs among them are boosted.
//! - **Inline completion** is offered only when inline completion is allowed for the input, the
//!   caret is at the end, the text is one word, and the best URL-prefix match was typed before or
//!   visited at least twice. It completes the host, or the whole URL once the text reaches past
//!   the host.

use url::Url;
use vb_omnibox::{Classification, SearchTemplate, classify};
use vb_protocol::{Suggestion, SuggestionKind};
use vb_security::url_policy::internal_url;
use vb_storage::{SuggestCandidate, Transition};

/// Most history suggestions shown.
pub const MAX_HISTORY_ITEMS: usize = 8;
/// Candidates requested from the store, ranked here down to [`MAX_HISTORY_ITEMS`].
pub const CANDIDATES: u32 = 24;

const DAY_MS: i64 = 24 * 60 * 60 * 1000;
/// Visits counted by frecency (design D8: the last 10).
const RANKED_VISITS: usize = 10;

/// Weight of one visit by how it was reached.
pub fn transition_weight(t: Transition) -> f64 {
    match t {
        Transition::Typed => 2.0,
        Transition::Link | Transition::Form => 1.0,
        Transition::Other => 0.5,
        Transition::Redirect => 0.25,
        Transition::Reload => 0.0,
    }
}

/// Weight of one visit by its age.
pub fn recency_weight(age_ms: i64) -> f64 {
    match age_ms {
        a if a <= 4 * DAY_MS => 1.0,
        a if a <= 14 * DAY_MS => 0.7,
        a if a <= 31 * DAY_MS => 0.5,
        a if a <= 90 * DAY_MS => 0.3,
        _ => 0.1,
    }
}

/// Frecency of a URL from its latest visits (time, transition).
pub fn frecency(visits: &[(i64, Transition)], now_ms: i64) -> f64 {
    visits
        .iter()
        .take(RANKED_VISITS)
        .map(|(at, t)| transition_weight(*t) * recency_weight(now_ms.saturating_sub(*at)))
        .sum()
}

fn score(c: &SuggestCandidate, now_ms: i64) -> f64 {
    let f = frecency(&c.recent_visits, now_ms);
    if c.url_prefix_match && c.typed_count > 0 {
        f * 1.5 + 1.0
    } else {
        f
    }
}

/// Candidates in suggestion order: URL-prefix matches first, then by score, then most recent.
pub fn rank(mut candidates: Vec<SuggestCandidate>, now_ms: i64) -> Vec<SuggestCandidate> {
    let mut scored: Vec<(f64, SuggestCandidate)> = candidates
        .drain(..)
        .map(|c| (score(&c, now_ms), c))
        .collect();
    scored.sort_by(|(sa, a), (sb, b)| {
        b.url_prefix_match
            .cmp(&a.url_prefix_match)
            .then(sb.total_cmp(sa))
            .then(b.last_visit_ms.cmp(&a.last_visit_ms))
            .then(a.url.cmp(&b.url))
    });
    scored.into_iter().map(|(_, c)| c).collect()
}

/// The URL as typed users write it: without scheme and, unless `keep_www`, without `www.`.
fn typed_form(url: &str, keep_www: bool) -> Option<String> {
    let parsed = Url::parse(url).ok()?;
    if !matches!(parsed.scheme(), "http" | "https") {
        return None;
    }
    let rest = &url[parsed.scheme().len() + 3..];
    Some(match rest.strip_prefix("www.") {
        Some(r) if !keep_www => r.to_owned(),
        _ => rest.to_owned(),
    })
}

/// The text to append after `text` for an inline completion from `candidate`, if it qualifies.
fn completion_from(text: &str, candidate: &SuggestCandidate) -> Option<String> {
    if !candidate.url_prefix_match || (candidate.typed_count == 0 && candidate.visit_count < 2) {
        return None;
    }
    let typed = text.to_lowercase();
    let form = typed_form(&candidate.url, typed.starts_with("www."))?;
    if !form.to_lowercase().starts_with(&typed) {
        return None;
    }
    let target = if typed.contains('/') {
        form.trim_end_matches('/')
    } else {
        form.split(['/', '?', '#']).next().unwrap_or_default()
    };
    if target.len() <= typed.len() || !target.is_char_boundary(typed.len()) {
        return None;
    }
    Some(target[typed.len()..].to_owned())
}

/// What the omnibox shows for one query.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Suggestions {
    /// History items (at most [`MAX_HISTORY_ITEMS`]) and the entry for the input itself.
    pub items: Vec<Suggestion>,
    /// Text to append after the input, selected.
    pub inline_completion: Option<String>,
}

/// The input of one omnibox query.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Query<'a> {
    /// The text.
    pub text: &'a str,
    /// Caret position in UTF-16 code units.
    pub cursor: u32,
    /// Whether inline completion is allowed (false right after Backspace or Delete, and for an
    /// input whose completion the user removed).
    pub allow_inline: bool,
}

fn input_item(text: &str, search: &SearchTemplate) -> Option<Suggestion> {
    match classify(text) {
        Classification::Empty => None,
        Classification::Url(u) => Some(Suggestion {
            kind: SuggestionKind::Url,
            url: u.to_string(),
            title: text.trim().to_owned(),
            removable: false,
        }),
        Classification::Internal(p) => Some(Suggestion {
            kind: SuggestionKind::Url,
            url: internal_url(p),
            title: text.trim().to_owned(),
            removable: false,
        }),
        Classification::Search(q) => Some(Suggestion {
            kind: SuggestionKind::Search,
            url: search.url_for(&q).to_string(),
            title: q,
            removable: false,
        }),
    }
}

/// Builds the suggestions for `query` from the store's candidates.
pub fn build(
    query: Query<'_>,
    candidates: Vec<SuggestCandidate>,
    now_ms: i64,
    search: &SearchTemplate,
) -> Suggestions {
    let text = query.text;
    let input = input_item(text, search);
    let mut ranked: Vec<SuggestCandidate> = rank(candidates, now_ms)
        .into_iter()
        .filter(|c| input.as_ref().is_none_or(|i| i.url != c.url))
        .collect();
    ranked.truncate(MAX_HISTORY_ITEMS);

    let at_end = query.cursor as usize == text.encode_utf16().count();
    let one_word = !text.is_empty() && !text.chars().any(char::is_whitespace);
    let mut completion = None;
    if query.allow_inline && at_end && one_word && !text.contains("://") {
        completion = ranked
            .iter()
            .enumerate()
            .find_map(|(i, c)| completion_from(text, c).map(|s| (i, s)));
    }

    let history = |c: SuggestCandidate| Suggestion {
        kind: SuggestionKind::History,
        title: if c.title.is_empty() {
            c.url.clone()
        } else {
            c.title
        },
        url: c.url,
        removable: true,
    };
    let mut items = Vec::with_capacity(ranked.len() + 1);
    let inline_completion = match completion {
        Some((i, s)) => {
            // The completed page comes first: Enter opens what the omnibox shows.
            let first = ranked.remove(i);
            items.push(history(first));
            items.extend(input);
            Some(s)
        }
        None => {
            items.extend(input);
            None
        }
    };
    items.extend(ranked.into_iter().map(history));
    Suggestions {
        items,
        inline_completion,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const NOW: i64 = 1_800_000_000_000;

    fn cand(url: &str, prefix: bool, typed: i64, visits: &[(i64, Transition)]) -> SuggestCandidate {
        SuggestCandidate {
            url: url.into(),
            title: String::new(),
            visit_count: visits.iter().filter(|(_, t)| t.counts_as_visit()).count() as i64,
            typed_count: typed,
            last_visit_ms: visits.iter().map(|(a, _)| *a).max().unwrap_or(0),
            url_prefix_match: prefix,
            recent_visits: visits.to_vec(),
        }
    }

    fn google() -> SearchTemplate {
        SearchTemplate::parse("https://www.google.com/search?q={searchTerms}").unwrap()
    }

    fn q(text: &str, allow_inline: bool) -> Query<'_> {
        Query {
            text,
            cursor: text.encode_utf16().count() as u32,
            allow_inline,
        }
    }

    #[test]
    fn frecency_weighs_transitions_and_age() {
        let fresh = frecency(&[(NOW, Transition::Typed)], NOW);
        let old = frecency(&[(NOW - 100 * DAY_MS, Transition::Typed)], NOW);
        assert_eq!(fresh, 2.0);
        assert!((old - 0.2).abs() < 1e-9);
        assert_eq!(frecency(&[(NOW, Transition::Reload)], NOW), 0.0);
        let link_week = frecency(&[(NOW - 7 * DAY_MS, Transition::Link)], NOW);
        assert!((link_week - 0.7).abs() < 1e-9);
    }

    #[test]
    fn prefix_matches_rank_above_title_matches() {
        let title_only = cand(
            "https://a.example/",
            false,
            5,
            &[(NOW, Transition::Typed); 10],
        );
        let prefix = cand(
            "https://vnexpress.net/",
            true,
            0,
            &[(NOW - 60 * DAY_MS, Transition::Link)],
        );
        let ranked = rank(vec![title_only, prefix], NOW);
        assert_eq!(ranked[0].url, "https://vnexpress.net/");
    }

    #[test]
    fn inline_completion_completes_the_host_of_a_frequent_prefix_match() {
        let c = cand(
            "https://vnexpress.net/",
            true,
            3,
            &[(NOW, Transition::Typed)],
        );
        let s = build(q("vnex", true), vec![c.clone()], NOW, &google());
        assert_eq!(s.inline_completion.as_deref(), Some("press.net"));
        assert_eq!(s.items[0].url, "https://vnexpress.net/");
        assert_eq!(s.items[1].kind, SuggestionKind::Search);
        // Not allowed, caret inside, two words, already complete: no completion.
        assert_eq!(
            build(q("vnex", false), vec![c.clone()], NOW, &google()).inline_completion,
            None
        );
        let mut inside = q("vnex", true);
        inside.cursor = 2;
        assert_eq!(
            build(inside, vec![c.clone()], NOW, &google()).inline_completion,
            None
        );
        assert_eq!(
            build(q("vnexpress.net", true), vec![c.clone()], NOW, &google()).inline_completion,
            None
        );
        // A deep page completes to its host; past the host, to the page.
        let deep = cand(
            "https://www.vnexpress.net/the-thao/bong-da",
            true,
            1,
            &[(NOW, Transition::Typed)],
        );
        assert_eq!(
            build(q("vnex", true), vec![deep.clone()], NOW, &google())
                .inline_completion
                .as_deref(),
            Some("press.net")
        );
        assert_eq!(
            build(
                q("vnexpress.net/the", true),
                vec![deep.clone()],
                NOW,
                &google()
            )
            .inline_completion
            .as_deref(),
            Some("-thao/bong-da")
        );
        assert_eq!(
            build(q("www.vn", true), vec![deep], NOW, &google())
                .inline_completion
                .as_deref(),
            Some("express.net")
        );
    }

    #[test]
    fn rarely_visited_pages_are_not_inline_completed() {
        let once = cand(
            "https://vnexpress.net/",
            true,
            0,
            &[(NOW, Transition::Link)],
        );
        let s = build(q("vnex", true), vec![once], NOW, &google());
        assert_eq!(s.inline_completion, None);
        assert_eq!(s.items[0].kind, SuggestionKind::Search);
        assert_eq!(s.items[1].kind, SuggestionKind::History);
    }

    #[test]
    fn at_most_eight_history_items_plus_the_input_entry() {
        let cands: Vec<SuggestCandidate> = (0..20)
            .map(|i| {
                cand(
                    &format!("https://site{i}.example/"),
                    false,
                    0,
                    &[(NOW - i64::from(i) * DAY_MS, Transition::Link)],
                )
            })
            .collect();
        let s = build(q("site", true), cands, NOW, &google());
        assert_eq!(s.items.len(), MAX_HISTORY_ITEMS + 1);
        assert_eq!(s.items[0].kind, SuggestionKind::Search);
        assert!(
            s.items[0]
                .url
                .starts_with("https://www.google.com/search?q=site")
        );
        assert!(
            s.items[1..]
                .iter()
                .all(|i| i.removable && i.kind == SuggestionKind::History)
        );
        assert_eq!(s.items[1].url, "https://site0.example/");
    }

    #[test]
    fn url_input_is_offered_once() {
        let c = cand("https://example.com/", true, 0, &[(NOW, Transition::Link)]);
        let s = build(q("example.com", true), vec![c], NOW, &google());
        assert_eq!(s.items.len(), 1);
        assert_eq!(s.items[0].kind, SuggestionKind::Url);
        assert_eq!(s.items[0].url, "https://example.com/");
        assert!(build(q("", true), vec![], NOW, &google()).items.is_empty());
    }
}

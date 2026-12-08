//! Turning user search text into a full-text filter (design D8 "Query building").
//!
//! User text is never passed to FTS5 as query syntax. It is folded with [`vb_i18n::fold`], split
//! on whitespace, and each piece becomes an FTS5 string literal (`"` doubled inside) with a
//! prefix `*`; the pieces are joined with `AND`. Inside a string literal FTS5 operators (`OR`,
//! `NOT`, `NEAR`, `AND`, `*`, `^`, `-`, `+`, `:`, parentheses) are plain text, so they are matched
//! literally, and a piece containing punctuation (`vnexpress.net`, `C++`) becomes a phrase of its
//! words.
//!
//! A piece with no letter or digit (`-`, `"`, `*`) would be an empty phrase, which matches
//! nothing, so it is left out. Text made only of such pieces cannot use the word index at all;
//! it is matched as a literal substring of the folded title or URL instead.

use vb_i18n::fold;

/// How search text selects URLs.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) enum TextFilter {
    /// No text (absent, empty or whitespace): every URL.
    All,
    /// An FTS5 `MATCH` expression of quoted prefix terms joined with `AND`.
    Match(String),
    /// Folded text with no letters or digits, matched as a substring of `title_f` or `url_f`.
    Substring(String),
}

/// Builds the filter for optional user text.
pub(crate) fn text_filter(text: Option<&str>) -> TextFilter {
    let Some(text) = text else {
        return TextFilter::All;
    };
    // Control characters separate words for the tokenizer; in the query they become spaces
    // (a NUL would otherwise end the FTS5 expression early).
    let folded: String = fold(text)
        .chars()
        .map(|c| if c.is_control() { ' ' } else { c })
        .collect();
    let folded = folded.trim();
    if folded.is_empty() {
        return TextFilter::All;
    }
    match match_expression(folded) {
        Some(expr) => TextFilter::Match(expr),
        None => TextFilter::Substring(folded.to_owned()),
    }
}

/// The FTS5 expression for already folded text, or `None` when no piece has a letter or digit.
pub(crate) fn match_expression(folded: &str) -> Option<String> {
    let terms: Vec<String> = folded
        .split_whitespace()
        .filter(|piece| piece.chars().any(char::is_alphanumeric))
        .map(|piece| format!("\"{}\"*", piece.replace('"', "\"\"")))
        .collect();
    (!terms.is_empty()).then(|| terms.join(" AND "))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn words_become_quoted_prefix_terms() {
        assert_eq!(
            text_filter(Some("Hướng dẫn  nấu\tphở")),
            TextFilter::Match(r#""huong"* AND "dan"* AND "nau"* AND "pho"*"#.into())
        );
        assert_eq!(
            text_filter(Some("Đà Lạt")),
            TextFilter::Match(r#""da"* AND "lat"*"#.into())
        );
    }

    #[test]
    fn operators_and_quotes_stay_inside_literals() {
        assert_eq!(
            text_filter(Some(r#"a OR b"#)),
            TextFilter::Match(r#""a"* AND "or"* AND "b"*"#.into())
        );
        assert_eq!(
            text_filter(Some(r#"say "hi""#)),
            TextFilter::Match(r#""say"* AND """hi"""*"#.into())
        );
        assert_eq!(
            text_filter(Some("title:x NEAR(y)")),
            TextFilter::Match(r#""title:x"* AND "near(y)"*"#.into())
        );
    }

    #[test]
    fn punctuation_only_pieces_are_dropped_or_matched_as_substring() {
        assert_eq!(
            text_filter(Some("Hà Nội - du lịch")),
            TextFilter::Match(r#""ha"* AND "noi"* AND "du"* AND "lich"*"#.into())
        );
        assert_eq!(
            text_filter(Some(r#" "*" "#)),
            TextFilter::Substring(r#""*""#.into())
        );
    }

    #[test]
    fn empty_text_lists_everything() {
        assert_eq!(text_filter(None), TextFilter::All);
        assert_eq!(text_filter(Some("")), TextFilter::All);
        assert_eq!(text_filter(Some(" \t\n")), TextFilter::All);
    }
}

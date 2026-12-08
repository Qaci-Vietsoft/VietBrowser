//! Omnibox input classification, search URL construction and history suggestions.
//!
//! - [`classify`]: decides whether submitted text is a URL, an internal page or a search query
//!   (omnibox/input-classification, omnibox/default-scheme-is-https).
//! - [`display_host`] and [`registrable_domain`]: how a host is shown in the omnibox, including the
//!   confusable-host policy and the emphasized registrable domain (omnibox/omnibox-display).
//!
//! The crate is pure: it makes no network calls and never sends input anywhere. The Public Suffix
//! List and the Unicode data are compiled in.
#![forbid(unsafe_code)]

pub mod classification;
pub mod display;
mod host;

use std::borrow::Cow;

pub use classification::{Classification, classify};
pub use display::{display_host, registrable_domain};

/// Unicode NFC normalization, so that text typed with decomposed diacritics (for example a
/// Telex input method emitting combining marks) is the same query as precomposed text.
fn nfc(text: &str) -> Cow<'_, str> {
    icu_normalizer::ComposingNormalizerBorrowed::new_nfc().normalize(text)
}

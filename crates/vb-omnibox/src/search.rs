//! Search URL construction (task 2.14; omnibox/search-engine-query-construction).
//!
//! A search engine is an OpenSearch-style URL template with a `{searchTerms}` placeholder. The
//! query is NFC-normalized, encoded as UTF-8 and percent-encoded, with every byte outside the
//! URL "unreserved" characters (`A-Z a-z 0-9 - . _ ~`) escaped. Spaces become `%20`, not `+`:
//! `%20` means a space in every part of a URL, while `+` means a space only to form decoders. A
//! query can therefore never add parameters or a fragment (`&`, `=`, `#`, `+`, `/`, `?` are all
//! escaped). This module only builds URLs; it sends nothing anywhere.

use std::fmt;

use percent_encoding::{AsciiSet, NON_ALPHANUMERIC, utf8_percent_encode};
use url::Url;

use crate::nfc;

/// The placeholder replaced by the encoded query (OpenSearch 1.1 syntax).
pub const SEARCH_TERMS: &str = "{searchTerms}";

/// The placeholder users type in the settings page; [`SearchTemplate::parse`] maps it to
/// [`SEARCH_TERMS`].
pub const USER_PLACEHOLDER: &str = "%s";

/// Bytes escaped in the query: everything except the unreserved characters of RFC 3986.
const QUERY_ESCAPES: &AsciiSet = &NON_ALPHANUMERIC
    .remove(b'-')
    .remove(b'.')
    .remove(b'_')
    .remove(b'~');

/// Substituted while validating a template; together they use every character class an encoded
/// query can contain (letters, digits, unreserved punctuation and `%XX` escapes).
const PROBES: [&str; 2] = ["q", "Az09-._~%2F"];

/// Why a search URL template was rejected.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum TemplateError {
    /// The template does not contain [`SEARCH_TERMS`].
    MissingPlaceholder,
    /// The template is not a valid absolute URL once the placeholder is filled in.
    InvalidUrl,
    /// The template does not use `https`.
    NotHttps,
    /// The placeholder is in the scheme, user name, password, host or port, so the query would
    /// decide where it is sent.
    PlaceholderInAuthority,
    /// The template contains a user name or password, which can disguise the real host
    /// (`https://www.google.com@example.net/`).
    Credentials,
}

impl TemplateError {
    /// Stable reason code, for the settings validator and logs.
    pub fn as_str(self) -> &'static str {
        match self {
            TemplateError::MissingPlaceholder => "missing_placeholder",
            TemplateError::InvalidUrl => "invalid_url",
            TemplateError::NotHttps => "not_https",
            TemplateError::PlaceholderInAuthority => "placeholder_in_authority",
            TemplateError::Credentials => "credentials",
        }
    }
}

impl fmt::Display for TemplateError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        let message = match self {
            TemplateError::MissingPlaceholder => "the template has no {searchTerms} placeholder",
            TemplateError::InvalidUrl => "the template is not a valid URL",
            TemplateError::NotHttps => "the template does not use https",
            TemplateError::PlaceholderInAuthority => {
                "the {searchTerms} placeholder is in the scheme, credentials, host or port"
            }
            TemplateError::Credentials => "the template contains a user name or password",
        };
        f.write_str(message)
    }
}

impl std::error::Error for TemplateError {}

/// A validated search URL template: `https`, a valid URL, with [`SEARCH_TERMS`] in the path,
/// query or fragment at least once, and no credentials.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SearchTemplate {
    template: String,
}

impl SearchTemplate {
    /// Validates a template such as `https://www.google.com/search?q={searchTerms}`. Surrounding
    /// whitespace is ignored.
    pub fn parse(template: &str) -> Result<SearchTemplate, TemplateError> {
        // `%s` (the form the settings page asks for) is an alias of the placeholder; it is never
        // a valid percent-escape, so no real address contains it.
        let normalized = template.trim().replace(USER_PLACEHOLDER, SEARCH_TERMS);
        let template = normalized.as_str();
        if !template.contains(SEARCH_TERMS) {
            return Err(TemplateError::MissingPlaceholder);
        }
        let fill = |probe| Url::parse(&template.replace(SEARCH_TERMS, probe));
        let first = fill(PROBES[0]).map_err(|_| TemplateError::InvalidUrl)?;
        if first.scheme() != "https" {
            return Err(TemplateError::NotHttps);
        }
        // In the path, query or fragment any encoded query parses the same way; a placeholder
        // whose content can break the URL or move its authority is in the authority.
        match fill(PROBES[1]) {
            Ok(second) if authority(&first) == authority(&second) => {}
            _ => return Err(TemplateError::PlaceholderInAuthority),
        }
        if !first.username().is_empty() || first.password().is_some() {
            return Err(TemplateError::Credentials);
        }
        Ok(SearchTemplate {
            template: template.to_owned(),
        })
    }

    /// The template text, for storing in settings.
    pub fn as_str(&self) -> &str {
        &self.template
    }

    /// The search URL for `query`: every placeholder replaced by the NFC-normalized, UTF-8
    /// percent-encoded query (see the [encoding rules](crate::search)).
    pub fn url_for(&self, query: &str) -> Url {
        let encoded = utf8_percent_encode(&nfc(query), QUERY_ESCAPES).to_string();
        Url::parse(&self.template.replace(SEARCH_TERMS, &encoded))
            // Invariant: `parse` accepted the template with probes covering every character class
            // of `encoded`, and the placeholder lies after the authority, where those characters
            // never make the URL parser fail.
            .expect("a validated search template yields a valid URL for every encoded query")
    }
}

/// The parts of a URL a query must not be able to change.
fn authority(url: &Url) -> (&str, &str, Option<&str>, Option<&str>, Option<u16>) {
    (
        url.scheme(),
        url.username(),
        url.password(),
        url.host_str(),
        url.port(),
    )
}

/// A search engine offered in settings (browser-settings/foundation-settings).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct BuiltinEngine {
    /// Stable identifier stored in settings.
    pub id: &'static str,
    /// Brand name shown in settings (not translated).
    pub name: &'static str,
    /// The engine's search URL template.
    pub template: &'static str,
}

impl BuiltinEngine {
    /// The engine's template, validated.
    pub fn search_template(&self) -> SearchTemplate {
        // Built-in templates are constants checked by the crate's tests.
        SearchTemplate {
            template: self.template.to_owned(),
        }
    }

    /// The built-in engine with this identifier.
    pub fn by_id(id: &str) -> Option<BuiltinEngine> {
        BUILTIN_ENGINES.into_iter().find(|engine| engine.id == id)
    }
}

/// Google.
pub const GOOGLE: BuiltinEngine = BuiltinEngine {
    id: "google",
    name: "Google",
    template: "https://www.google.com/search?q={searchTerms}",
};

/// Microsoft Bing.
pub const BING: BuiltinEngine = BuiltinEngine {
    id: "bing",
    name: "Bing",
    template: "https://www.bing.com/search?q={searchTerms}",
};

/// Cốc Cốc, a Vietnamese search engine.
pub const COC_COC: BuiltinEngine = BuiltinEngine {
    id: "coccoc",
    name: "Cốc Cốc",
    template: "https://coccoc.com/search?query={searchTerms}",
};

/// Every built-in engine, in the order settings offers them.
pub const BUILTIN_ENGINES: [BuiltinEngine; 3] = [GOOGLE, BING, COC_COC];

//! Input classification (task 2.13; omnibox/input-classification,
//! omnibox/default-scheme-is-https, navigation/navigate-to-url#script-url-from-omnibox).

use std::net::Ipv4Addr;

use url::{Host, Url};
use vb_protocol::InternalPage;
use vb_security::url_policy::{INTERNAL_SCHEME, internal_page};

use crate::host::{has_known_suffix, is_local_ipv4, is_local_ipv6, is_localhost};
use crate::nfc;

/// What submitted omnibox input means.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Classification {
    /// The input was blank: there is nothing to navigate to.
    Empty,
    /// Navigate to this URL. The core's URL policy still decides whether, and where, it may load.
    Url(Url),
    /// Open this internal page.
    Internal(InternalPage),
    /// Search for this text (trimmed and NFC-normalized) with the default search engine.
    Search(String),
}

/// Schemes whose URLs run script. Typed into the omnibox they are a search query.
const SCRIPT_SCHEMES: [&str; 3] = ["javascript", "vbscript", "livescript"];

/// Well-known schemes recognized without a following `//`. Any other `word:` prefix without `//`
/// is treated as text, because that is far more common in typed input than an unusual URL.
const OPAQUE_SCHEMES: &[&str] = &[
    "about",
    "blob",
    "data",
    "file",
    "http",
    "https",
    "magnet",
    "mailto",
    "sms",
    "tel",
    "view-source",
    INTERNAL_SCHEME,
];

/// Classifies text submitted in the omnibox.
///
/// Rules, in order:
///
/// 1. Surrounding whitespace and control characters are ignored; blank input is
///    [`Classification::Empty`].
/// 2. Text that starts with a script scheme (`javascript:`, `vbscript:`, `livescript:`, in any
///    case, even with whitespace or control characters inside the scheme) is a search query. It is
///    never a URL, so typed or pasted script cannot run in the current page.
/// 3. An explicit scheme makes the input a URL, even when it contains spaces (the URL parser
///    percent-encodes them). A scheme is explicit when it is followed by `//`
///    (`https://…`, `ftp://…`), or when it is one of the well-known schemes usually written
///    without slashes (`about`, `blob`, `data`, `file`, `http`, `https`, `magnet`, `mailto`,
///    `sms`, `tel`, `view-source`, `vietbrowser`) and is not followed by whitespace. Other
///    `word:` prefixes are ordinary text (`std::vector`, `Note: …`, `localhost:3000`,
///    `re:invent`), as are these schemes followed by a space (`data: science`). Input with an
///    explicit scheme that does not parse as a URL is a search query. `vietbrowser:` URLs are
///    [`Classification::Internal`] when they name a known page, otherwise a search query.
/// 4. Without a scheme, input containing whitespace is a search query.
/// 5. Without a scheme, input with `@` before the path (`user@host`, `user:pass@host`) is a search
///    query: userinfo in front of a host is a spoofing device, and such text is usually an e-mail
///    address.
/// 6. Otherwise the input is read as `host[:port][/path][?query][#fragment]`. It is a URL when the
///    host is `localhost` (or a name under it), a dotted-quad IPv4 address in plain decimal, a
///    bracketed IPv6 address, or a domain of two or more labels whose suffix is in the bundled
///    Public Suffix List. Anything else (`weather`, `example.notarealtld`, `3.14`) is a search
///    query. Internationalized domains are converted to punycode by the URL parser.
/// 7. The scheme for such a URL is `https`, except for `localhost` and local-network addresses
///    (loopback, private, link-local, unspecified, IPv6 unique local), which use `http`.
pub fn classify(input: &str) -> Classification {
    let text = input.trim_matches(|c: char| c.is_whitespace() || c.is_control());
    if text.is_empty() {
        return Classification::Empty;
    }
    if starts_with_script_scheme(text) {
        return search(text);
    }
    if has_explicit_scheme(text) {
        classify_with_scheme(text)
    } else if text.contains(char::is_whitespace) || authority(text).contains('@') {
        search(text)
    } else {
        classify_without_scheme(text)
    }
}

fn search(text: &str) -> Classification {
    Classification::Search(nfc(text).into_owned())
}

/// Whether the text, with every whitespace and control character removed, starts with a script
/// scheme. This covers everything the URL parser would read as one: it drops leading control
/// characters and spaces and ASCII tabs and newlines anywhere.
fn starts_with_script_scheme(text: &str) -> bool {
    let probe: String = text
        .chars()
        .filter(|c| !c.is_whitespace() && !c.is_control())
        .take(16)
        .map(|c| c.to_ascii_lowercase())
        .collect();
    SCRIPT_SCHEMES.iter().any(|s| {
        probe
            .strip_prefix(s)
            .is_some_and(|rest| rest.starts_with(':'))
    })
}

/// URL scheme syntax: an ASCII letter followed by ASCII letters, digits, `+`, `-` or `.`.
fn is_scheme_syntax(s: &str) -> bool {
    let mut chars = s.chars();
    chars.next().is_some_and(|c| c.is_ascii_alphabetic())
        && chars.all(|c| c.is_ascii_alphanumeric() || matches!(c, '+' | '-' | '.'))
}

fn has_explicit_scheme(text: &str) -> bool {
    let Some((scheme, rest)) = text.split_once(':') else {
        return false;
    };
    if !is_scheme_syntax(scheme) {
        return false;
    }
    if rest.starts_with("//") {
        return true;
    }
    let known = OPAQUE_SCHEMES
        .iter()
        .any(|s| s.eq_ignore_ascii_case(scheme));
    known && !rest.starts_with(char::is_whitespace)
}

/// The part of scheme-less input before the path, query or fragment: `[userinfo@]host[:port]`.
fn authority(text: &str) -> &str {
    let end = text.find(['/', '?', '#', '\\']).unwrap_or(text.len());
    &text[..end]
}

fn classify_with_scheme(text: &str) -> Classification {
    let Ok(url) = Url::parse(text) else {
        return search(text);
    };
    // Defense in depth: rule 2 already caught script schemes.
    if SCRIPT_SCHEMES.contains(&url.scheme()) {
        return search(text);
    }
    if url.scheme() == INTERNAL_SCHEME {
        return internal_page(&url).map_or_else(|| search(text), Classification::Internal);
    }
    Classification::Url(url)
}

fn classify_without_scheme(text: &str) -> Classification {
    // Parse once with `http` to learn the host; the port is kept as typed because the scheme is
    // only changed by parsing again (changing it on the parsed URL would drop a default port).
    let Ok(url) = Url::parse(&format!("http://{text}")) else {
        return search(text);
    };
    let local = match url.host() {
        Some(Host::Domain(domain)) => {
            let domain = domain.trim_end_matches('.');
            if is_localhost(domain) {
                true
            } else if has_known_suffix(domain) {
                false
            } else {
                return search(text);
            }
        }
        Some(Host::Ipv4(addr)) => {
            // The URL parser also accepts `1`, `3.14`, `0x7f.1` and octal parts as IPv4; only
            // a plain dotted quad typed by the user counts as an address.
            if typed_host(text).parse::<Ipv4Addr>() != Ok(addr) {
                return search(text);
            }
            is_local_ipv4(addr)
        }
        Some(Host::Ipv6(addr)) => is_local_ipv6(addr),
        None => return search(text),
    };
    if local {
        return Classification::Url(url);
    }
    Url::parse(&format!("https://{text}")).map_or_else(|_| search(text), Classification::Url)
}

/// The host as typed in scheme-less input without userinfo: the authority without the port and
/// a trailing dot.
fn typed_host(text: &str) -> &str {
    let authority = authority(text);
    let host = authority.split(':').next().unwrap_or(authority);
    host.strip_suffix('.').unwrap_or(host)
}

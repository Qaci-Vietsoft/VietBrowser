//! Input classification table tests (task 2.13).

use vb_omnibox::{Classification, classify, display_host};
use vb_protocol::InternalPage;

/// The expected outcome of classifying one input.
enum Want {
    Url(&'static str),
    Search(&'static str),
    Internal(InternalPage),
}

fn check(table: &[(&str, Want)]) {
    for (input, want) in table {
        let got = classify(input);
        match want {
            Want::Url(url) => assert!(
                matches!(&got, Classification::Url(u) if u.as_str() == *url),
                "{input:?}: want URL {url}, got {got:?}"
            ),
            Want::Search(text) => {
                assert_eq!(got, Classification::Search((*text).to_owned()), "{input:?}")
            }
            Want::Internal(page) => assert_eq!(got, Classification::Internal(*page), "{input:?}"),
        }
    }
}

// covers: omnibox/input-classification#bare-domain
#[test]
fn bare_domains_are_urls() {
    check(&[
        ("vnexpress.net", Want::Url("https://vnexpress.net/")),
        ("  vnexpress.net  ", Want::Url("https://vnexpress.net/")),
        ("VNExpress.NET", Want::Url("https://vnexpress.net/")),
        (
            "www.example.com.vn/path?q=1#top",
            Want::Url("https://www.example.com.vn/path?q=1#top"),
        ),
        (
            "example.com:8080/a",
            Want::Url("https://example.com:8080/a"),
        ),
        // A port typed explicitly is kept, even the http default.
        ("example.com:80", Want::Url("https://example.com:80/")),
        ("example.com.", Want::Url("https://example.com./")),
        // Suffixes from the private section of the Public Suffix List count too.
        ("user.github.io", Want::Url("https://user.github.io/")),
        ("github.io", Want::Url("https://github.io/")),
        // `@` in the path is not userinfo.
        ("example.com/@user", Want::Url("https://example.com/@user")),
        // Internationalized top-level domains (Russian `.рф`).
        ("пример.рф", Want::Url("https://xn--e1afmkfd.xn--p1ai/")),
    ]);
}

// covers: omnibox/input-classification#search-phrase
#[test]
fn phrases_are_searches() {
    // NFD input (base letters followed by combining marks) is normalized to NFC.
    let nfd = "tho\u{031B}\u{0300}i tie\u{0302}\u{0301}t Ha\u{0300} No\u{0302}\u{0323}i";
    check(&[
        ("thời tiết Hà Nội", Want::Search("thời tiết Hà Nội")),
        (nfd, Want::Search("thời tiết Hà Nội")),
        ("  thời tiết  ", Want::Search("thời tiết")),
        // Whitespace without a scheme makes a query, even around a domain.
        (
            "vnexpress.net tin tức",
            Want::Search("vnexpress.net tin tức"),
        ),
        ("example.com/a b", Want::Search("example.com/a b")),
        // `word:` is text unless the scheme is explicit.
        ("std::vector", Want::Search("std::vector")),
        ("Note: buy milk", Want::Search("Note: buy milk")),
        ("re:invent", Want::Search("re:invent")),
        ("data: science", Want::Search("data: science")),
        (
            "what is http://example.com",
            Want::Search("what is http://example.com"),
        ),
    ]);
}

// covers: omnibox/input-classification#single-word-without-suffix
#[test]
fn single_words_are_searches() {
    check(&[
        ("weather", Want::Search("weather")),
        ("phởbò", Want::Search("phởbò")),
        ("vn", Want::Search("vn")),
        ("intranet:8080", Want::Search("intranet:8080")),
        // Numbers the URL parser would accept as IPv4 addresses.
        ("42", Want::Search("42")),
        ("3.14", Want::Search("3.14")),
        ("0x7f.1", Want::Search("0x7f.1")),
        ("010.0.0.1", Want::Search("010.0.0.1")),
    ]);
}

// covers: omnibox/input-classification#unknown-suffix
#[test]
fn unknown_suffixes_are_searches() {
    check(&[
        ("example.notarealtld", Want::Search("example.notarealtld")),
        ("README.notarealtld/x", Want::Search("README.notarealtld/x")),
        ("file.txt", Want::Search("file.txt")),
    ]);
}

// covers: omnibox/input-classification#localhost-with-port
#[test]
fn localhost_uses_http() {
    check(&[
        ("localhost:3000", Want::Url("http://localhost:3000/")),
        ("localhost", Want::Url("http://localhost/")),
        (
            "LOCALHOST:8080/api?x=1",
            Want::Url("http://localhost:8080/api?x=1"),
        ),
        (
            "app.localhost:5173",
            Want::Url("http://app.localhost:5173/"),
        ),
        ("localhost:99999", Want::Search("localhost:99999")),
    ]);
}

// covers: omnibox/input-classification#ipv4-address
#[test]
fn ip_addresses_are_urls() {
    check(&[
        ("192.168.1.1", Want::Url("http://192.168.1.1/")),
        (
            "192.168.1.1:8080/admin",
            Want::Url("http://192.168.1.1:8080/admin"),
        ),
        ("10.0.0.5", Want::Url("http://10.0.0.5/")),
        ("172.16.0.1", Want::Url("http://172.16.0.1/")),
        ("127.0.0.1:8000", Want::Url("http://127.0.0.1:8000/")),
        ("169.254.1.1", Want::Url("http://169.254.1.1/")),
        ("0.0.0.0:8000", Want::Url("http://0.0.0.0:8000/")),
        // Public addresses use https.
        ("8.8.8.8", Want::Url("https://8.8.8.8/")),
        ("172.32.0.1", Want::Url("https://172.32.0.1/")),
        // IPv6 addresses must be bracketed.
        ("[::1]:8080", Want::Url("http://[::1]:8080/")),
        ("[fd00::1]", Want::Url("http://[fd00::1]/")),
        ("[fe80::1]", Want::Url("http://[fe80::1]/")),
        (
            "[::ffff:192.168.1.1]",
            Want::Url("http://[::ffff:c0a8:101]/"),
        ),
        ("[2001:db8::1]", Want::Url("https://[2001:db8::1]/")),
        ("::1", Want::Search("::1")),
        ("1.2.3.4.5", Want::Search("1.2.3.4.5")),
        ("256.1.1.1", Want::Search("256.1.1.1")),
    ]);
}

// covers: omnibox/input-classification#explicit-scheme-with-spaces
#[test]
fn explicit_schemes_are_urls() {
    check(&[
        (
            "https://example.com/a b",
            Want::Url("https://example.com/a%20b"),
        ),
        ("HTTP://Example.COM", Want::Url("http://example.com/")),
        ("http://intranet/", Want::Url("http://intranet/")),
        (
            "https://example.notarealtld/",
            Want::Url("https://example.notarealtld/"),
        ),
        (
            "https://user@example.com/",
            Want::Url("https://user@example.com/"),
        ),
        (
            "file:///home/user/a b.html",
            Want::Url("file:///home/user/a%20b.html"),
        ),
        ("about:blank", Want::Url("about:blank")),
        ("mailto:a@b.c", Want::Url("mailto:a@b.c")),
        ("tel:0912345678", Want::Url("tel:0912345678")),
        ("ftp://example.com/", Want::Url("ftp://example.com/")),
        // The core's URL policy decides what these do.
        ("data:text/plain,hello", Want::Url("data:text/plain,hello")),
        (
            "view-source:https://example.com/",
            Want::Url("view-source:https://example.com/"),
        ),
        // An explicit scheme that does not parse is a query.
        (
            "https://exa mple.com/",
            Want::Search("https://exa mple.com/"),
        ),
        ("https://", Want::Search("https://")),
    ]);
}

#[test]
fn internal_pages() {
    check(&[
        (
            "vietbrowser://settings",
            Want::Internal(InternalPage::Settings),
        ),
        (
            "vietbrowser://history/",
            Want::Internal(InternalPage::History),
        ),
        ("VietBrowser://NewTab", Want::Internal(InternalPage::NewTab)),
        (
            "vietbrowser:settings",
            Want::Internal(InternalPage::Settings),
        ),
        (
            "vietbrowser://unknown",
            Want::Search("vietbrowser://unknown"),
        ),
    ]);
}

#[test]
fn userinfo_without_scheme_is_a_search() {
    check(&[
        ("user@example.com", Want::Search("user@example.com")),
        (
            "user:pass@example.com",
            Want::Search("user:pass@example.com"),
        ),
        (
            "www.google.com:x@example.net/login",
            Want::Search("www.google.com:x@example.net/login"),
        ),
        ("a@localhost:3000", Want::Search("a@localhost:3000")),
    ]);
}

#[test]
fn blank_input_is_empty() {
    for input in ["", "   ", "\t\n", "\u{3000}"] {
        assert_eq!(classify(input), Classification::Empty, "{input:?}");
    }
}

// covers: omnibox/input-classification#internationalized-domain
#[test]
fn internationalized_domain_navigates_to_punycode_and_displays_unicode() {
    let Classification::Url(url) = classify("tênmiền.vn") else {
        panic!("tênmiền.vn should be a URL");
    };
    let host = url.host_str().unwrap();
    assert!(host.is_ascii() && host.starts_with("xn--"), "{host}");
    assert!(host.ends_with(".vn"), "{host}");
    assert_eq!(url.scheme(), "https");
    assert_eq!(display_host(host), "tênmiền.vn");

    // Upper case and decomposed diacritics map to the same host.
    let Classification::Url(same) = classify("TÊNMIÊ\u{0300}N.VN") else {
        panic!("upper-case IDN should be a URL");
    };
    assert_eq!(same, url);
}

// covers: omnibox/default-scheme-is-https#scheme-less-public-host
#[test]
fn scheme_less_public_hosts_use_https() {
    check(&[
        ("example.com", Want::Url("https://example.com/")),
        ("sub.example.com/x", Want::Url("https://sub.example.com/x")),
        ("1.1.1.1", Want::Url("https://1.1.1.1/")),
        // Local hosts are the exception.
        ("localhost:3000", Want::Url("http://localhost:3000/")),
        ("192.168.1.1", Want::Url("http://192.168.1.1/")),
    ]);
}

// covers: navigation/navigate-to-url#script-url-from-omnibox
#[test]
fn script_urls_are_searches() {
    check(&[
        ("javascript:alert(1)", Want::Search("javascript:alert(1)")),
        ("JavaScript:alert(1)", Want::Search("JavaScript:alert(1)")),
        (
            "   javascript:alert(1)",
            Want::Search("javascript:alert(1)"),
        ),
        (
            "JAVASCRIPT://example.com/%0Aalert(1)",
            Want::Search("JAVASCRIPT://example.com/%0Aalert(1)"),
        ),
        (
            "java\tscript:alert(1)",
            Want::Search("java\tscript:alert(1)"),
        ),
        (
            "java\nscript:alert(1)",
            Want::Search("java\nscript:alert(1)"),
        ),
        (
            "\u{1}javascript:alert(1)",
            Want::Search("javascript:alert(1)"),
        ),
        ("vbscript:msgbox(1)", Want::Search("vbscript:msgbox(1)")),
        ("livescript:x", Want::Search("livescript:x")),
        ("javascript: alert(1)", Want::Search("javascript: alert(1)")),
    ]);
}

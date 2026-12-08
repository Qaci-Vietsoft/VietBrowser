//! Search URL construction tests (task 2.14).

use vb_omnibox::{BING, BUILTIN_ENGINES, BuiltinEngine, COC_COC, GOOGLE, SearchTemplate};
use vb_omnibox::{Classification, TemplateError as E, classify};

fn query_param(url: &url::Url, name: &str) -> Vec<String> {
    url.query_pairs()
        .filter(|(k, _)| k == name)
        .map(|(_, v)| v.into_owned())
        .collect()
}

// covers: omnibox/search-engine-query-construction#vietnamese-query-encoding
#[test]
fn vietnamese_query_is_utf8_percent_encoded() {
    let google = GOOGLE.search_template();
    let url = google.url_for("phở bò");
    assert_eq!(
        url.as_str(),
        "https://www.google.com/search?q=ph%E1%BB%9F%20b%C3%B2"
    );
    // Decomposed input (o + horn + hook above) is normalized to NFC first.
    assert_eq!(google.url_for("pho\u{031B}\u{0309} bo\u{0300}"), url);
    assert_eq!(query_param(&url, "q"), ["phở bò"]);

    // The omnibox path end to end: a phrase classifies as a search for the NFC text.
    let Classification::Search(text) = classify("  thời tiết Hà Nội ") else {
        panic!("phrase should be a search");
    };
    assert_eq!(
        google.url_for(&text).as_str(),
        "https://www.google.com/search?q=th%E1%BB%9Di%20ti%E1%BA%BFt%20H%C3%A0%20N%E1%BB%99i"
    );
}

// covers: omnibox/search-engine-query-construction#search-engine-changed
#[test]
fn each_engine_uses_its_own_template() {
    let table = [
        (
            GOOGLE,
            "https://www.google.com/search?q=b%C3%BAn%20ch%E1%BA%A3",
        ),
        (BING, "https://www.bing.com/search?q=b%C3%BAn%20ch%E1%BA%A3"),
        (
            COC_COC,
            "https://coccoc.com/search?query=b%C3%BAn%20ch%E1%BA%A3",
        ),
    ];
    for (engine, want) in table {
        assert_eq!(
            engine.search_template().url_for("bún chả").as_str(),
            want,
            "{}",
            engine.id
        );
    }
    let custom = SearchTemplate::parse("https://duckduckgo.com/?q={searchTerms}&ia=web").unwrap();
    assert_eq!(
        custom.url_for("bún chả").as_str(),
        "https://duckduckgo.com/?q=b%C3%BAn%20ch%E1%BA%A3&ia=web"
    );
}

#[test]
fn queries_cannot_inject_parameters_or_fragments() {
    let google = GOOGLE.search_template();
    for query in [
        "a&b=c",
        "x#frag",
        "1+1=2",
        "c++",
        "a/b?c",
        "%41%",
        "q=1&q=2",
        "https://evil.example/?a=b#c",
        "x\r\nSet-Cookie: a=b",
        "\"<script>\"",
    ] {
        let url = google.url_for(query);
        assert_eq!(url.host_str(), Some("www.google.com"), "{query:?}");
        assert_eq!(url.path(), "/search", "{query:?}");
        assert_eq!(url.fragment(), None, "{query:?}");
        assert_eq!(url.query_pairs().count(), 1, "{query:?}");
        assert_eq!(query_param(&url, "q"), [query], "{query:?}");
    }
    assert_eq!(
        google.url_for("a&b=c#d+e/f?g").query(),
        Some("q=a%26b%3Dc%23d%2Be%2Ff%3Fg")
    );
    // Unreserved characters stay as they are.
    assert_eq!(google.url_for("a-b.c_d~e").query(), Some("q=a-b.c_d~e"));
}

#[test]
fn every_character_round_trips() {
    let templates = [
        GOOGLE.search_template(),
        SearchTemplate::parse("https://example.com/find/{searchTerms}?lang=vi").unwrap(),
    ];
    let unicode = [
        'đ', 'Đ', 'ữ', '\u{00A0}', '\u{3000}', '€', '日', '😀', '\u{FEFF}',
    ];
    let characters = (0u8..=0x7F).map(char::from).chain(unicode);
    for c in characters {
        let query = format!("a{c}b");
        let google = templates[0].url_for(&query);
        assert_eq!(query_param(&google, "q"), [query.as_str()], "{c:?}");
        let path = templates[1].url_for(&query);
        assert_eq!(path.host_str(), Some("example.com"), "{c:?}");
        assert_eq!(query_param(&path, "lang"), ["vi"], "{c:?}");
        assert_eq!(path.path_segments().map(Iterator::count), Some(2), "{c:?}");
    }
}

#[test]
fn placeholder_is_replaced_everywhere() {
    let template =
        SearchTemplate::parse("https://example.com/s/{searchTerms}?q={searchTerms}#{searchTerms}")
            .unwrap();
    assert_eq!(
        template.url_for("a b").as_str(),
        "https://example.com/s/a%20b?q=a%20b#a%20b"
    );
    assert_eq!(template.url_for("").as_str(), "https://example.com/s/?q=#");
}

#[test]
fn template_validation_errors() {
    let table = [
        ("https://www.google.com/search?q=", E::MissingPlaceholder),
        (
            "https://www.google.com/search?q={searchterms}",
            E::MissingPlaceholder,
        ),
        ("", E::MissingPlaceholder),
        ("http://www.google.com/search?q={searchTerms}", E::NotHttps),
        ("ftp://example.com/{searchTerms}", E::NotHttps),
        ("javascript:alert('{searchTerms}')", E::NotHttps),
        ("data:text/html,{searchTerms}", E::NotHttps),
        ("{searchTerms}", E::InvalidUrl),
        ("www.google.com/search?q={searchTerms}", E::InvalidUrl),
        ("https://exa mple.com/?q={searchTerms}", E::InvalidUrl),
        ("https://example.com:{searchTerms}/", E::InvalidUrl),
        ("https://{searchTerms}/", E::PlaceholderInAuthority),
        (
            "https://{searchTerms}.example.com/",
            E::PlaceholderInAuthority,
        ),
        (
            "https://example.com{searchTerms}",
            E::PlaceholderInAuthority,
        ),
        (
            "https://{searchTerms}@example.com/",
            E::PlaceholderInAuthority,
        ),
        (
            "https:{searchTerms}//example.com/",
            E::PlaceholderInAuthority,
        ),
        (
            "https://www.google.com@example.net/?q={searchTerms}",
            E::Credentials,
        ),
        ("https://u:p@example.com/?q={searchTerms}", E::Credentials),
    ];
    for (template, want) in table {
        assert_eq!(SearchTemplate::parse(template), Err(want), "{template:?}");
    }
    assert_eq!(E::MissingPlaceholder.as_str(), "missing_placeholder");
    assert_eq!(E::NotHttps.as_str(), "not_https");
    assert_eq!(E::InvalidUrl.as_str(), "invalid_url");
}

#[test]
fn valid_templates() {
    let template = SearchTemplate::parse("  https://example.com/search?q={searchTerms}  ").unwrap();
    assert_eq!(
        template.as_str(),
        "https://example.com/search?q={searchTerms}"
    );
    for engine in BUILTIN_ENGINES {
        let parsed = SearchTemplate::parse(engine.template).unwrap();
        assert_eq!(parsed, engine.search_template(), "{}", engine.id);
        assert_eq!(BuiltinEngine::by_id(engine.id), Some(engine));
    }
    let ids: Vec<_> = BUILTIN_ENGINES.iter().map(|e| e.id).collect();
    assert_eq!(ids, ["google", "bing", "coccoc"]);
    assert_eq!(BuiltinEngine::by_id("duckduckgo"), None);
}

#[test]
fn percent_s_is_an_alias_of_the_placeholder() {
    let a = SearchTemplate::parse("https://search.example/?q=%s").unwrap();
    let b = SearchTemplate::parse("https://search.example/?q={searchTerms}").unwrap();
    assert_eq!(a, b);
    assert_eq!(a.as_str(), "https://search.example/?q={searchTerms}");
    assert_eq!(
        a.url_for("phở bò").as_str(),
        "https://search.example/?q=ph%E1%BB%9F%20b%C3%B2"
    );
    assert_eq!(
        SearchTemplate::parse("http://search.example/?q=%s"),
        Err(E::NotHttps)
    );
}

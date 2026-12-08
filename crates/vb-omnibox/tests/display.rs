//! Host display policy and registrable-domain tests (task 2.13).

use vb_omnibox::{display_host, registrable_domain};

// covers: omnibox/input-classification#confusable-mixed-script-domain
#[test]
fn mixed_script_hosts_display_as_punycode() {
    // Latin with a Cyrillic `а` (U+0430) or Greek `ο` (U+03BF).
    let cyrillic = "\u{0430}pple.com";
    let greek = "g\u{03BF}\u{03BF}gle.com";
    for host in [cyrillic, greek, "xn--pple-43d.com", "safe.\u{0430}pple.com"] {
        let shown = display_host(host);
        assert!(shown.is_ascii(), "{host:?} shown as {shown:?}");
        assert_eq!(shown, idna::domain_to_ascii(host).unwrap());
    }
    assert_eq!(display_host(cyrillic), "xn--pple-43d.com");

    // Single-script and accepted combinations display in Unicode.
    let unicode = [
        "tênmiền.vn",
        "phở-bò.vn",
        "đàlạt.vn",
        "nghỉdưỡng.com.vn",
        "яндекс.рф",
        "παράδειγμα.ελ",
        "日本語ひらがなカタカナ.jp",
        "abc日本.jp",
        "한국abc.kr",
        "例子.中国",
    ];
    for host in unicode {
        let ascii = idna::domain_to_ascii(host).unwrap();
        assert_eq!(display_host(&ascii), host, "{ascii}");
        assert_eq!(display_host(host), host);
    }
}

#[test]
fn plain_hosts_and_addresses_display_unchanged() {
    for host in [
        "example.com",
        "localhost",
        "192.168.1.1",
        "[::1]",
        "[2001:db8::1]",
    ] {
        assert_eq!(display_host(host), host);
    }
    assert_eq!(display_host("EXAMPLE.com"), "example.com");
}

#[test]
fn registrable_domain_for_emphasis() {
    let table = [
        ("accounts.example.com.vn", Some("example.com.vn")),
        ("example.com.vn", Some("example.com.vn")),
        ("www.vnexpress.net", Some("vnexpress.net")),
        ("WWW.Example.COM.", Some("example.com")),
        ("user.github.io", Some("user.github.io")),
        ("a.b.tênmiền.vn", Some("tênmiền.vn")),
        ("a.xn--tnmin-hsa0954c.vn", Some("tênmiền.vn")),
        ("www.\u{0430}pple.com", Some("xn--pple-43d.com")),
        ("com.vn", None),
        ("localhost", None),
        ("example.notarealtld", None),
        ("192.168.1.1", None),
        ("[::1]", None),
    ];
    for (host, want) in table {
        let got = registrable_domain(host);
        assert_eq!(got.as_deref(), want, "{host}");
        if let Some(domain) = got {
            let shown = display_host(host);
            assert!(
                shown.trim_end_matches('.').ends_with(&domain),
                "{shown} / {domain}"
            );
        }
    }
}

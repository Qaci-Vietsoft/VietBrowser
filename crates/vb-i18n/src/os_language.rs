//! The first-run UI language decision (localization spec: initial language selection;
//! design D10).
//!
//! Both functions are pure: the platform layer reads the operating-system preference list
//! (the Windows display-language list, or the Linux locale environment through
//! [`linux_preferred_languages`]) and passes it to [`initial_language`].

use crate::Lang;

/// The UI language for the first run, from the operating system's preferred languages in
/// order of preference.
///
/// Vietnamese if a Vietnamese tag (`vi`, `vi-VN`, `vi_VN.UTF-8`, any case) appears before any
/// English tag; English otherwise, including when the list has no supported language (for
/// example French only) or is empty.
pub fn initial_language(preferred: &[&str]) -> Lang {
    preferred
        .iter()
        .find_map(|tag| Lang::from_tag(tag))
        .unwrap_or(Lang::En)
}

/// The user's preferred languages on Linux, read through `env` (normally
/// `|k| std::env::var(k).ok()`), in the order of design D10: the colon-separated `LANGUAGE`
/// list, then `LC_ALL`, `LC_MESSAGES` and `LANG`.
///
/// Encodings (`.UTF-8`) and modifiers (`@euro`) are removed and `_` becomes `-`, so
/// `vi_VN.UTF-8` yields `vi-VN`. Empty values, `C` and `POSIX` are ignored, and each tag
/// appears once, at its first position.
pub fn linux_preferred_languages(env: impl Fn(&str) -> Option<String>) -> Vec<String> {
    let mut out: Vec<String> = Vec::new();
    let language = env("LANGUAGE").unwrap_or_default();
    let locales = ["LC_ALL", "LC_MESSAGES", "LANG"].map(&env);
    let candidates = language
        .split(':')
        .map(str::to_owned)
        .chain(locales.into_iter().flatten());
    for raw in candidates {
        if let Some(tag) = normalize_locale(&raw)
            && !out.contains(&tag)
        {
            out.push(tag);
        }
    }
    out
}

/// `vi_VN.UTF-8@mod` -> `vi-VN`; `None` for empty values, `C` and `POSIX`.
fn normalize_locale(raw: &str) -> Option<String> {
    let base = raw.trim().split(['.', '@']).next().unwrap_or_default();
    if base.is_empty() || base == "C" || base == "POSIX" {
        return None;
    }
    Some(base.replace('_', "-"))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::HashMap;

    fn env_of(pairs: &[(&str, &str)]) -> impl Fn(&str) -> Option<String> {
        let map: HashMap<String, String> = pairs
            .iter()
            .map(|(k, v)| (k.to_string(), v.to_string()))
            .collect();
        move |k| map.get(k).cloned()
    }

    // covers: localization/initial-language-selection#vietnamese-operating-system-language
    #[test]
    fn vietnamese_before_english_selects_vietnamese() {
        for list in [
            &["vi"][..],
            &["vi-VN"],
            &["vi_VN.UTF-8"],
            &["VI-vn"],
            &["vi-VN", "en-US"],
            &["fr-FR", "vi", "en"],
            &["de", "vi_VN.utf8"],
        ] {
            assert_eq!(initial_language(list), Lang::Vi, "{list:?}");
        }
    }

    // covers: localization/initial-language-selection#unsupported-os-language
    #[test]
    fn unsupported_or_english_first_selects_english() {
        for list in [
            &["fr-FR"][..],
            &["fr", "de-DE"],
            &[],
            &["en-US"],
            &["en-GB", "vi-VN"],
            &["fr", "en", "vi"],
            &["C", "POSIX"],
            &["vie", "Vietnamese"],
        ] {
            assert_eq!(initial_language(list), Lang::En, "{list:?}");
        }
    }

    // covers: localization/initial-language-selection#vietnamese-operating-system-language
    #[test]
    fn linux_vietnamese_locale_selects_vietnamese() {
        let langs = linux_preferred_languages(env_of(&[("LANG", "vi_VN.UTF-8")]));
        assert_eq!(langs, ["vi-VN"]);
        let refs: Vec<&str> = langs.iter().map(String::as_str).collect();
        assert_eq!(initial_language(&refs), Lang::Vi);
    }

    // covers: localization/initial-language-selection#unsupported-os-language
    #[test]
    fn linux_french_locale_selects_english() {
        let langs = linux_preferred_languages(env_of(&[("LANG", "fr_FR.UTF-8")]));
        assert_eq!(langs, ["fr-FR"]);
        let refs: Vec<&str> = langs.iter().map(String::as_str).collect();
        assert_eq!(initial_language(&refs), Lang::En);
    }

    #[test]
    fn linux_order_is_language_then_lc_all_lc_messages_lang() {
        let env = env_of(&[
            ("LANGUAGE", "vi:en_GB:en"),
            ("LC_ALL", "de_DE.UTF-8"),
            ("LC_MESSAGES", "fr_FR.UTF-8@euro"),
            ("LANG", "en_US.UTF-8"),
        ]);
        assert_eq!(
            linux_preferred_languages(env),
            ["vi", "en-GB", "en", "de-DE", "fr-FR", "en-US"]
        );
    }

    #[test]
    fn linux_decision_table() {
        // (environment, expected preference list, expected first-run language)
        type Case<'a> = (&'a [(&'a str, &'a str)], &'a [&'a str], Lang);
        let cases: &[Case] = &[
            (&[], &[], Lang::En),
            (&[("LANG", "C.UTF-8")], &[], Lang::En),
            (&[("LANG", "POSIX")], &[], Lang::En),
            (&[("LANGUAGE", ""), ("LANG", "vi_VN")], &["vi-VN"], Lang::Vi),
            (
                &[("LANGUAGE", "en_US:vi"), ("LANG", "vi_VN.UTF-8")],
                &["en-US", "vi", "vi-VN"],
                Lang::En,
            ),
            (
                &[
                    ("LC_ALL", ""),
                    ("LC_MESSAGES", "vi_VN.UTF-8"),
                    ("LANG", "en_US.UTF-8"),
                ],
                &["vi-VN", "en-US"],
                Lang::Vi,
            ),
            (
                &[("LC_ALL", "en_US.UTF-8"), ("LANG", "vi_VN.UTF-8")],
                &["en-US", "vi-VN"],
                Lang::En,
            ),
            (
                &[("LANGUAGE", "fr::de"), ("LANG", "vi_VN.UTF-8")],
                &["fr", "de", "vi-VN"],
                Lang::Vi,
            ),
            (
                &[("LANGUAGE", "vi_VN"), ("LANG", "vi_VN.UTF-8")],
                &["vi-VN"],
                Lang::Vi,
            ),
            (&[("LANG", "fr_FR.UTF-8")], &["fr-FR"], Lang::En),
        ];
        for (env, want_list, want_lang) in cases {
            let list = linux_preferred_languages(env_of(env));
            assert_eq!(list, *want_list, "{env:?}");
            let refs: Vec<&str> = list.iter().map(String::as_str).collect();
            assert_eq!(initial_language(&refs), *want_lang, "{env:?}");
        }
    }
}

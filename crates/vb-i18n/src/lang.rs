//! The supported UI languages.

use std::fmt;

/// A supported UI language (localization spec: Vietnamese and English).
///
/// Each language has a catalog directory `locales/<tag>/` and a locale (`vi-VN`, `en-US`),
/// used for plural rules here and for date and number formatting in the UI
/// (`ui/src/lib/i18n`, `LOCALES`).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub enum Lang {
    /// Vietnamese (`vi`, formatted as `vi-VN`).
    Vi,
    /// English (`en`, formatted as `en-US`).
    En,
}

impl Lang {
    /// Every supported language, Vietnamese first.
    pub const ALL: [Lang; 2] = [Lang::Vi, Lang::En];

    /// The catalog tag, which is also the directory name under `locales/`: `vi` or `en`.
    pub const fn tag(self) -> &'static str {
        match self {
            Lang::Vi => "vi",
            Lang::En => "en",
        }
    }

    /// The BCP 47 locale used for formatting and plural rules: `vi-VN` or `en-US`.
    pub const fn locale(self) -> &'static str {
        match self {
            Lang::Vi => "vi-VN",
            Lang::En => "en-US",
        }
    }

    /// The language of a BCP 47 or POSIX locale tag, by its primary language subtag,
    /// case-insensitively: `vi`, `vi-VN`, `vi_VN.UTF-8` and `VI` are Vietnamese. Returns `None`
    /// for unsupported languages and for `C`/`POSIX`.
    pub fn from_tag(tag: &str) -> Option<Lang> {
        let primary = tag
            .trim()
            .split(['-', '_', '.', '@'])
            .next()
            .unwrap_or_default();
        if primary.eq_ignore_ascii_case("vi") {
            Some(Lang::Vi)
        } else if primary.eq_ignore_ascii_case("en") {
            Some(Lang::En)
        } else {
            None
        }
    }
}

impl fmt::Display for Lang {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(self.tag())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn tags_and_locales() {
        assert_eq!(Lang::Vi.tag(), "vi");
        assert_eq!(Lang::En.tag(), "en");
        assert_eq!(Lang::Vi.locale(), "vi-VN");
        assert_eq!(Lang::En.locale(), "en-US");
        assert_eq!(Lang::Vi.to_string(), "vi");
    }

    #[test]
    fn from_tag_uses_the_primary_subtag() {
        for (tag, want) in [
            ("vi", Some(Lang::Vi)),
            ("VI-vn", Some(Lang::Vi)),
            ("vi_VN.UTF-8", Some(Lang::Vi)),
            ("vi@latin", Some(Lang::Vi)),
            (" en-GB ", Some(Lang::En)),
            ("en_US.utf8", Some(Lang::En)),
            ("fr-FR", None),
            ("vie", None),
            ("eng", None),
            ("C", None),
            ("POSIX", None),
            ("", None),
        ] {
            assert_eq!(Lang::from_tag(tag), want, "{tag:?}");
        }
    }
}

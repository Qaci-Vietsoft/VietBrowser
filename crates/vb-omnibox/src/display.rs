//! How a host is shown in the omnibox (omnibox/omnibox-display,
//! omnibox/input-classification#confusable-mixed-script-domain).
//!
//! Internationalized hosts are shown in Unicode, so `xn--tnmin-hsa0954c.vn` reads `tênmiền.vn`,
//! unless a label is confusable: if any label mixes letters of several scripts (Latin with Cyrillic
//! or Greek, for example `аpple.com` with a Cyrillic `а`), the whole host is shown in punycode.
//! Vietnamese labels are Latin letters with diacritics and are shown in Unicode.
//!
//! A label counts as single-script when one script covers every letter, judged by each
//! character's Unicode `Script_Extensions`, with common characters (digits, hyphen) and
//! inherited ones (combining marks) fitting any script. Like the "Highly Restrictive" level of
//! Unicode Technical Standard #39, the combinations Latin + Han + Hiragana + Katakana (Japanese),
//! Latin + Han + Bopomofo (Chinese) and Latin + Han + Hangul (Korean) are also accepted.
//! Whole-script look-alikes (a label written entirely in Cyrillic letters that resemble Latin
//! ones) are not detected by this policy.

use std::net::Ipv4Addr;

use icu_properties::props::Script;
use icu_properties::script::{ScriptWithExtensions, ScriptWithExtensionsBorrowed};

/// Script combinations accepted in one label besides a single script (UTS #39, Highly
/// Restrictive).
const ALLOWED_COMBINATIONS: [&[Script]; 3] = [
    &[
        Script::Latin,
        Script::Han,
        Script::Hiragana,
        Script::Katakana,
    ],
    &[Script::Latin, Script::Han, Script::Bopomofo],
    &[Script::Latin, Script::Han, Script::Hangul],
];

/// The host as the omnibox shows it: Unicode for internationalized hosts, unless a label is
/// confusable (see the [display policy](crate::display)), in which case the punycode form is
/// shown.
///
/// Accepts the ASCII (punycode) or Unicode form, for example [`url::Url::host_str`]. IP addresses
/// and hosts that are not valid domain names are returned unchanged.
pub fn display_host(host: &str) -> String {
    match HostForms::of(host) {
        Some(forms) => forms.display().to_owned(),
        None => host.to_owned(),
    }
}

/// The registrable domain of `host` (the public suffix plus one label, from the bundled Public
/// Suffix List including its private section), for the omnibox's emphasis: `example.com.vn` for
/// `accounts.example.com.vn`.
///
/// The result is in the same form as [`display_host`] (Unicode or punycode) and without a trailing
/// dot, so it matches the end of the displayed host (before any trailing dot). Returns `None` for
/// IP addresses, hosts whose suffix is not in the list (`localhost`, `example.notarealtld`) and
/// hosts that are themselves a public suffix (`com.vn`).
pub fn registrable_domain(host: &str) -> Option<String> {
    let forms = HostForms::of(host)?;
    let ascii = forms.ascii.trim_end_matches('.');
    let domain = psl::domain(ascii.as_bytes())?;
    if !domain.suffix().is_known() {
        return None;
    }
    let registrable = std::str::from_utf8(domain.as_bytes()).ok()?;
    Some(if forms.unicode.is_some() {
        // IDNA converts label by label, so this is the matching tail of the Unicode host.
        idna::domain_to_unicode(registrable).0
    } else {
        registrable.to_owned()
    })
}

/// A domain name in its ASCII form, and its Unicode form when that is safe to show.
struct HostForms {
    ascii: String,
    /// `None` when the Unicode form must not be shown (confusable or not convertible).
    unicode: Option<String>,
}

impl HostForms {
    /// `None` for IP addresses and for text that is not a valid domain name.
    fn of(host: &str) -> Option<HostForms> {
        if host.starts_with('[') || host.parse::<Ipv4Addr>().is_ok() {
            return None;
        }
        let ascii = idna::domain_to_ascii(host).ok()?;
        let (unicode, result) = idna::domain_to_unicode(&ascii);
        let scripts = ScriptWithExtensions::new();
        let safe = result.is_ok() && !unicode.split('.').any(|l| is_mixed_script(scripts, l));
        Some(HostForms {
            ascii,
            unicode: safe.then_some(unicode),
        })
    }

    fn display(&self) -> &str {
        self.unicode.as_deref().unwrap_or(&self.ascii)
    }
}

/// Whether a label mixes scripts beyond the accepted combinations.
fn is_mixed_script(scripts: ScriptWithExtensionsBorrowed<'_>, label: &str) -> bool {
    // Characters whose `Script_Extensions` is Common or Inherited fit any script.
    let letters: Vec<char> = label
        .chars()
        .filter(|&c| {
            let set = scripts.get_script_extensions_val(c);
            !set.contains(&Script::Common) && !set.contains(&Script::Inherited)
        })
        .collect();
    let Some(&first) = letters.first() else {
        return false;
    };
    let single_script = scripts
        .get_script_extensions_val(first)
        .iter()
        .any(|script| letters.iter().all(|&c| scripts.has_script(c, script)));
    let allowed_combination = ALLOWED_COMBINATIONS.iter().any(|combination| {
        letters.iter().all(|&c| {
            combination
                .iter()
                .any(|&script| scripts.has_script(c, script))
        })
    });
    !single_script && !allowed_combination
}

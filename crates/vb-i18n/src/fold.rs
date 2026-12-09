//! Unicode normalization and Vietnamese text folding for search (design D8, D10).
//!
//! [`fold`] produces the key under which text is indexed and searched: case-insensitive and
//! Vietnamese diacritic-insensitive, with `đ`/`Đ` treated as `d`. [`nfc`] produces the form in
//! which browser-owned text is stored and compared.

use unicode_normalization::UnicodeNormalization;

/// Combining diacritical marks (U+0300-U+036F), dropped by [`fold`]. Every Vietnamese tone and
/// vowel mark (grave, acute, tilde, hook above, dot below, circumflex, breve, horn) is in this
/// block once the text is decomposed.
fn is_combining_mark(c: char) -> bool {
    ('\u{0300}'..='\u{036F}').contains(&c)
}

/// Normalizes `s` to Unicode NFC, so that precomposed and decomposed input compare equal.
pub fn nfc(s: &str) -> String {
    s.nfc().collect()
}

/// Folds `s` into its search key: NFC normalize, decompose (NFD), drop combining marks
/// U+0300-U+036F, map `đ`/`Đ` to `d`, and lowercase.
///
/// The NFC step is implied by the decomposition: canonically equivalent strings have the same
/// NFD, so `NFD(NFC(s)) == NFD(s)` and the input is decomposed directly. Lowercasing runs per
/// character after the marks are dropped; any mark a lowercase mapping produces (for example
/// `İ` lowercases to `i` + U+0307) is dropped as well, so the result never contains a mark from
/// the block.
///
/// Characters outside Latin are kept (lowercased where the script has case), as are whitespace,
/// digits and punctuation. The function is idempotent.
pub fn fold(s: &str) -> String {
    let mut out = String::with_capacity(s.len());
    for c in s.nfd() {
        if is_combining_mark(c) {
            continue;
        }
        if c == 'đ' || c == 'Đ' {
            out.push('d');
            continue;
        }
        out.extend(c.to_lowercase().filter(|l| !is_combining_mark(*l)));
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    /// `(input, expected fold)`. Inputs are precomposed unless written with `\u{..}` escapes;
    /// [`table`] also checks every input in decomposed form.
    const CASES: &[(&str, &str)] = &[
        // Empty and plain ASCII.
        ("", ""),
        ("pho", "pho"),
        ("Hello World", "hello world"),
        // Single words, every case.
        ("phở", "pho"),
        ("Phở", "pho"),
        ("PHỞ", "pho"),
        ("người", "nguoi"),
        ("Ứng dụng", "ung dung"),
        ("Ẩm thực", "am thuc"),
        ("xin chào", "xin chao"),
        ("cảm ơn", "cam on"),
        // The spec's search scenarios.
        ("Hướng dẫn nấu phở", "huong dan nau pho"),
        ("Đường sách Đà Lạt", "duong sach da lat"),
        ("Hà Nội", "ha noi"),
        ("Ha Noi travel guide", "ha noi travel guide"),
        ("Trang chủ", "trang chu"),
        // Letter đ / Đ.
        ("đ", "d"),
        ("Đ", "d"),
        ("đĐdD", "dddd"),
        ("Điện Biên Phủ", "dien bien phu"),
        ("ĐẠI HỌC QUỐC GIA HÀ NỘI", "dai hoc quoc gia ha noi"),
        ("Trần Hưng Đạo", "tran hung dao"),
        // Place names.
        ("Việt Nam", "viet nam"),
        ("Thành phố Hồ Chí Minh", "thanh pho ho chi minh"),
        ("Cần Thơ", "can tho"),
        ("Huế", "hue"),
        ("Đà Nẵng", "da nang"),
        ("Hải Phòng", "hai phong"),
        ("Quy Nhơn", "quy nhon"),
        ("Buôn Ma Thuột", "buon ma thuot"),
        ("Vũng Tàu", "vung tau"),
        ("Phú Quốc", "phu quoc"),
        ("Hạ Long", "ha long"),
        ("Bà Rịa – Vũng Tàu", "ba ria – vung tau"),
        // Streets and food.
        ("Nguyễn Thị Minh Khai", "nguyen thi minh khai"),
        ("Lê Lợi", "le loi"),
        ("Hai Bà Trưng", "hai ba trung"),
        ("bánh mì", "banh mi"),
        ("bún chả", "bun cha"),
        ("cà phê sữa đá", "ca phe sua da"),
        ("gỏi cuốn", "goi cuon"),
        ("nước mắm", "nuoc mam"),
        ("Tiếng Việt", "tieng viet"),
        // Every vowel mark and every tone.
        ("ă â ê ô ơ ư", "a a e o o u"),
        ("Ă Â Ê Ô Ơ Ư Đ", "a a e o o u d"),
        ("a à á ả ã ạ", "a a a a a a"),
        ("ừ ứ ử ữ ự", "u u u u u"),
        ("Ề Ế Ể Ễ Ệ", "e e e e e"),
        ("ỳ ý ỷ ỹ ỵ", "y y y y y"),
        ("ờ ớ ở ỡ ợ", "o o o o o"),
        ("ằ ắ ẳ ẵ ặ", "a a a a a"),
        // Decomposed input (base letter + combining marks).
        ("Hu\u{31B}o\u{31B}\u{301}ng", "huong"),
        ("pho\u{31B}\u{309}", "pho"),
        ("Vie\u{302}\u{323}t", "viet"),
        // Marks in non-canonical order.
        ("Vie\u{323}\u{302}t", "viet"),
        // Precomposed letter followed by a combining mark.
        ("Viê\u{323}t", "viet"),
        ("\u{110}a\u{300} La\u{323}t", "da lat"),
        ("Ha\u{300} No\u{302}\u{323}i", "ha noi"),
        // A stray mark with no base letter.
        ("\u{301}a", "a"),
        // URLs keep their punctuation.
        (
            "https://vnexpress.net/Thời-sự",
            "https://vnexpress.net/thoi-su",
        ),
        ("Giá: 50.000đ!", "gia: 50.000d!"),
        // Mixed scripts.
        ("Phở 越南 Вьетнам", "pho 越南 вьетнам"),
        ("Ελλάδα", "ελλαδα"),
        ("Café crème", "cafe creme"),
        ("Straße", "straße"),
        ("İstanbul", "istanbul"),
        ("Phở 🍜", "pho 🍜"),
        // Other d-like letters are not đ.
        ("ð Ɖ", "ð ɖ"),
        // A combining mark outside U+0300-U+036F is kept.
        ("a\u{20DD}", "a\u{20DD}"),
        // Whitespace is preserved.
        ("  Hà\tNội\n", "  ha\tnoi\n"),
    ];

    #[test]
    fn table() {
        assert!(CASES.len() >= 50, "at least 50 cases");
        for (input, expected) in CASES {
            assert_eq!(fold(input), *expected, "fold({input:?})");
            let decomposed: String = input.nfd().collect();
            assert_eq!(fold(&decomposed), *expected, "fold(nfd({input:?}))");
            assert_eq!(fold(&nfc(input)), *expected, "fold(nfc({input:?}))");
        }
    }

    #[test]
    fn idempotent() {
        for (input, _) in CASES {
            let once = fold(input);
            assert_eq!(fold(&once), once, "fold(fold({input:?}))");
        }
    }

    #[test]
    fn output_has_no_marks_or_uppercase_vietnamese() {
        for (input, _) in CASES {
            let f = fold(input);
            assert!(
                !f.chars().any(|c| ('\u{0300}'..='\u{036F}').contains(&c)),
                "{f:?}"
            );
            assert!(!f.contains('đ') && !f.contains('Đ'), "{f:?}");
        }
    }

    // covers: localization/unicode-normalization#decomposed-input-matches
    #[test]
    fn decomposed_input_matches_precomposed() {
        // (precomposed, the same words typed in decomposed form)
        let pairs = [
            (
                "Hướng dẫn nấu phở",
                "Hu\u{31B}o\u{31B}\u{301}ng da\u{302}\u{303}n na\u{302}\u{301}u pho\u{31B}\u{309}",
            ),
            (
                "Đường sách Đà Lạt",
                "\u{110}u\u{31B}o\u{31B}\u{300}ng sa\u{301}ch \u{110}a\u{300} La\u{323}t",
            ),
            ("Tiếng Việt", "Tie\u{302}\u{301}ng Vie\u{302}\u{323}t"),
            ("Trang chủ", "Trang chu\u{309}"),
            ("ăn uống", "a\u{306}n uo\u{302}\u{301}ng"),
        ];
        for (pre, dec) in pairs {
            assert_ne!(pre, dec, "the inputs differ as byte strings");
            assert_eq!(fold(pre), fold(dec), "fold matches for {pre:?}");
            assert_eq!(nfc(dec), pre, "nfc composes {dec:?}");
        }
    }

    #[test]
    fn nfc_composes_and_keeps_composed_text() {
        assert_eq!(nfc("Vie\u{302}\u{323}t"), "Việt");
        assert_eq!(nfc("Vie\u{323}\u{302}t"), "Việt");
        assert_eq!(nfc("Việt Nam"), "Việt Nam");
        assert_eq!(nfc(""), "");
        // Đ has no decomposition; NFC leaves it alone and does not fold it.
        assert_eq!(nfc("Đà"), "Đà");
    }
}

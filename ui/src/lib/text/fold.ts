// Text normalization for search and comparison in browser-owned UI (localization: unicode
// normalization; design D8 "Vietnamese folding"). Mirrors `vb_i18n::fold` in Rust:
// NFC -> NFD -> drop combining marks U+0300-U+036F -> `đ`/`Đ` to `d` -> lower case.

/** NFC form of `text`; every text input sent for search or storage goes through it. */
export function nfc(text: string): string {
  return text.normalize('NFC');
}

/** Case- and diacritic-insensitive form of `text` (`Đường Sách` -> `duong sach`). */
export function fold(text: string): string {
  return text
    .normalize('NFC')
    .normalize('NFD')
    .replace(/[̀-ͯ]/gu, '')
    .replace(/[đĐ]/gu, 'd')
    .toLowerCase();
}

/** Whether every whitespace-separated word of `query` occurs in `haystack` (both folded). */
export function matchesAllWords(haystack: string, query: string): boolean {
  const words = fold(query).split(/\s+/u).filter(Boolean);
  if (words.length === 0) return true;
  const folded = fold(haystack);
  return words.every((w) => folded.includes(w));
}

// The links from a summary's sources to the page (add-ai-page-summary,
// design D7). See source_link.h.

#include "vietbrowser/browser/ai_summary/source_link.h"

#include <algorithm>
#include <utility>

#include "base/containers/span.h"
#include "base/i18n/case_conversion.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "base/strings/utf_string_conversions.h"
#include "components/shared_highlighting/core/common/text_fragment.h"
#include "third_party/icu/source/common/unicode/normalizer2.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/unistr.h"
#include "third_party/icu/source/common/unicode/utf16.h"
#include "url/gurl.h"

namespace vietbrowser::ai_summary {

namespace {

// A start or end text has at least this many words, unless its line is
// shorter; a passage of one line of at most twice as many is the directive
// itself.
constexpr size_t kDirectiveWords = 4;

std::string Escaped(const std::string& start, const std::string& end) {
  return shared_highlighting::TextFragment(start, end, /*prefix=*/"",
                                           /*suffix=*/"")
      .ToEscapedString();
}

// A word as Chromium compares a text directive with the page: ICU collation
// at primary strength (blink::TextSearcherIcu), which ignores case and
// accents, so "Lịch sử" also matches "lịch sự" and "LICH SU". Here: case
// folded, decomposed and without combining marks, with "đ" as "d"; curly
// quotes as straight ones and no soft hyphen, as blink::FindBuffer folds
// them. Where this differs from the collation, it makes more words equal,
// so a start or end text only gets longer.
std::u16string Key(std::string_view word) {
  const std::u16string folded = base::i18n::FoldCase(base::UTF8ToUTF16(word));
  icu::UnicodeString text(folded.data(), static_cast<int32_t>(folded.size()));
  UErrorCode status = U_ZERO_ERROR;
  const icu::Normalizer2* nfd = icu::Normalizer2::getNFDInstance(status);
  if (U_SUCCESS(status)) {
    icu::UnicodeString decomposed = nfd->normalize(text, status);
    if (U_SUCCESS(status)) {
      text = std::move(decomposed);
    }
  }
  std::u16string key;
  key.reserve(static_cast<size_t>(text.length()));
  for (int32_t i = 0; i < text.length();) {
    UChar32 c = text.char32At(i);
    i += U16_LENGTH(c);
    if (u_charType(c) == U_NON_SPACING_MARK || c == 0x00AD /* soft hyphen */) {
      continue;
    }
    switch (c) {
      case 0x0111:  // đ, and Đ folded
        c = 'd';
        break;
      case 0x2018:  // ‘
      case 0x2019:  // ’
        c = '\'';
        break;
      case 0x201C:  // “
      case 0x201D:  // ”
        c = '"';
        break;
      default:
        break;
    }
    if (U_IS_BMP(c)) {
      key.push_back(static_cast<char16_t>(c));
    } else {
      key.push_back(static_cast<char16_t>(U16_LEAD(c)));
      key.push_back(static_cast<char16_t>(U16_TRAIL(c)));
    }
  }
  return key;
}

// Letters and digits of the scripts that put spaces between words. Within
// other scripts, and next to any other character, Chromium may find a word
// boundary, so a match may begin or end there.
bool IsWordChar(UChar32 c) {
  if ((c >= 0x0E00 && c <= 0x0EFF) ||  // Thai, Lao
      (c >= 0x1000 && c <= 0x109F) ||  // Myanmar
      (c >= 0x1780 && c <= 0x17FF) ||  // Khmer
      c >= 0x2E80) {                   // CJK, kana and the blocks after them
    return false;
  }
  return u_isalnum(c);
}

// Whether a match may begin or end at `pos` of the word `key`: at either
// end of the word, or where a character on either side is not part of a
// word.
bool MayBeBoundary(std::u16string_view key, size_t pos) {
  if (pos == 0 || pos >= key.size()) {
    return true;
  }
  UChar32 before = key[pos - 1];
  if (U16_IS_TRAIL(before) && pos >= 2 && U16_IS_LEAD(key[pos - 2])) {
    before = U16_GET_SUPPLEMENTARY(key[pos - 2], before);
  }
  UChar32 after = key[pos];
  if (U16_IS_LEAD(after) && pos + 1 < key.size() &&
      U16_IS_TRAIL(key[pos + 1])) {
    after = U16_GET_SUPPLEMENTARY(after, key[pos + 1]);
  }
  return !IsWordChar(before) || !IsWordChar(after);
}

// Whether `term`, the key of a whole word of the passage, may match within
// the page's word `key`, alone or as its first or last word.
bool MayContain(std::u16string_view key, std::u16string_view term) {
  for (size_t pos = key.find(term); pos != std::u16string_view::npos;
       pos = key.find(term, pos + 1)) {
    if (MayBeBoundary(key, pos) && MayBeBoundary(key, pos + term.size())) {
      return true;
    }
  }
  return false;
}

bool MayEndWith(std::u16string_view key, std::u16string_view term) {
  return key.ends_with(term) && MayBeBoundary(key, key.size() - term.size());
}

bool MayStartWith(std::u16string_view key, std::u16string_view term) {
  return key.starts_with(term) && MayBeBoundary(key, term.size());
}

// Whether `word` ends a sentence: ".", "!", "?" or "…", possibly followed by
// closing quotes or brackets.
bool EndsSentence(std::string_view word) {
  static constexpr std::string_view kClosers[] = {
      "\"",      "'", ")", "]", "\xE2\x80\x9D" /* ” */, "\xE2\x80\x99" /* ’ */,
      "\xC2\xBB" /* » */};
  bool stripped = true;
  while (stripped && !word.empty()) {
    stripped = false;
    for (std::string_view closer : kClosers) {
      if (word.ends_with(closer)) {
        word.remove_suffix(closer.size());
        stripped = true;
        break;
      }
    }
  }
  return word.ends_with(".") || word.ends_with("!") || word.ends_with("?") ||
         word.ends_with("\xE2\x80\xA6" /* … */);
}

// The length in bytes of the white space at `i` in `text`, 0 when there is
// none: ASCII white space and the other Unicode spaces. Wikipedia writes a
// no-break space in dates ("13&nbsp;tháng 9"), which the page text has
// between two spaces ("13 \u00a0 tháng"); Chromium finds "13 tháng" there, as
// it compares a no-break space like a space, but not "13 \u00a0 tháng" (found
// in a third run on the real page).
size_t SpaceAt(std::string_view text, size_t i) {
  const unsigned char c = static_cast<unsigned char>(text[i]);
  if (c < 0x80) {
    return base::IsAsciiWhitespace(c) ? 1 : 0;
  }
  size_t last = i;
  base_icu::UChar32 code_point = 0;
  if (!base::ReadUnicodeCharacter(text, &last, &code_point)) {
    return 0;
  }
  return base::IsUnicodeWhitespace(code_point) ? last + 1 - i : 0;
}

std::vector<std::string_view> Words(std::string_view line) {
  std::vector<std::string_view> words;
  size_t i = 0;
  while (i < line.size()) {
    if (const size_t space = SpaceAt(line, i)) {
      i += space;
      continue;
    }
    size_t end = i;
    while (end < line.size() && !SpaceAt(line, end)) {
      ++end;
    }
    words.push_back(line.substr(i, end - i));
    i = end;
  }
  return words;
}

std::string JoinWords(base::span<const std::string_view> words) {
  return base::JoinString(words, " ");
}

// For a passage not in the page text: the passage itself when it is one
// short line, otherwise the first words of its first line and the last
// words of its last line.
std::string DirectiveWithoutPage(std::string_view passage) {
  const std::vector<std::string_view> lines = base::SplitStringPiece(
      passage, "\n", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (lines.empty()) {
    return std::string();
  }
  const std::vector<std::string_view> first = Words(lines.front());
  const std::vector<std::string_view> last = Words(lines.back());
  if (first.empty() || last.empty()) {
    return std::string();
  }
  if (lines.size() == 1 && first.size() <= 2 * kDirectiveWords) {
    return Escaped(JoinWords(first), std::string());
  }
  return Escaped(
      JoinWords(
          base::span(first).first(std::min(first.size(), kDirectiveWords))),
      JoinWords(base::span(last).last(std::min(last.size(), kDirectiveWords))));
}

}  // namespace

SourceFinder::SourceFinder(std::string_view page_text) : text_(page_text) {
  size_t block = 0;
  size_t i = 0;
  while (i < text_.size()) {
    const char c = text_[i];
    if (c == '\n' || c == '\t') {
      ++block;
      ++i;
      continue;
    }
    if (const size_t space = SpaceAt(text_, i)) {
      i += space;
      continue;
    }
    size_t end = i;
    while (end < text_.size() && !SpaceAt(text_, end)) {
      ++end;
    }
    words_.push_back(Word{.begin = i,
                          .end = end,
                          .block = block,
                          .key = Key(text_.substr(i, end - i))});
    i = end;
  }
}

SourceFinder::~SourceFinder() = default;

std::string SourceFinder::Text(size_t first, size_t count) const {
  std::vector<std::string_view> words;
  for (size_t i = first; i < first + count; ++i) {
    words.push_back(
        text_.substr(words_[i].begin, words_[i].end - words_[i].begin));
  }
  return JoinWords(words);
}

bool SourceFinder::MayMatchAt(size_t at, size_t term, size_t count) const {
  // Chromium finds a start or end text within one block of the page.
  if (at + count > words_.size() ||
      words_[at + count - 1].block != words_[at].block) {
    return false;
  }
  if (count == 1) {
    return MayContain(words_[at].key, words_[term].key);
  }
  if (!MayEndWith(words_[at].key, words_[term].key)) {
    return false;
  }
  for (size_t i = 1; i + 1 < count; ++i) {
    if (words_[at + i].key != words_[term + i].key) {
      return false;
    }
  }
  return MayStartWith(words_[at + count - 1].key, words_[term + count - 1].key);
}

size_t SourceFinder::StartCount(size_t first, size_t available) const {
  size_t count = std::min(kDirectiveWords, available);
  // Earlier places that may match. One that does not match `count` words
  // does not match more, so the list only shrinks.
  std::vector<size_t> rivals;
  for (size_t at = 0; at < first; ++at) {
    if (MayMatchAt(at, first, count)) {
      rivals.push_back(at);
    }
  }
  while (!rivals.empty()) {
    if (count == available) {
      return 0;
    }
    ++count;
    std::erase_if(rivals,
                  [&](size_t at) { return !MayMatchAt(at, first, count); });
  }
  return count;
}

size_t SourceFinder::EndCount(size_t from, size_t end, size_t available) const {
  for (size_t count = std::min(kDirectiveWords, available); count <= available;
       ++count) {
    const size_t term = end - count;
    bool rival = false;
    for (size_t at = from; at < term && !rival; ++at) {
      rival = MayMatchAt(at, term, count);
    }
    if (!rival) {
      return count;
    }
  }
  return 0;
}

std::string SourceFinder::TextDirective(std::string_view passage) const {
  const size_t at = text_.find(passage);
  if (passage.empty() || at == std::string_view::npos) {
    return DirectiveWithoutPage(passage);
  }
  // The passage's whole words. A passage may begin or end within a word of
  // the page ("[22]" in "tô.[22]"); such a part is left out.
  size_t first = 0;
  while (first < words_.size() && words_[first].begin < at) {
    ++first;
  }
  size_t end = first;
  while (end < words_.size() && words_[end].end <= at + passage.size()) {
    ++end;
  }
  if (first == end) {
    return DirectiveWithoutPage(passage);
  }

  // The passage's blocks, as [begin, end) ranges of words.
  std::vector<std::pair<size_t, size_t>> blocks;
  for (size_t i = first; i < end; ++i) {
    if (blocks.empty() || words_[i].block != words_[i - 1].block) {
      blocks.emplace_back(i, i);
    }
    blocks.back().second = i + 1;
  }

  // Whether a block reads like the page's own sentences: 8 words or more,
  // or 4 or more with the end of a sentence. Chromium may not find the words
  // of a page's controls even where the page text has them: on Wikipedia,
  // the "[sửa | sửa mã nguồn]" links after each heading, which are inline
  // blocks that cannot be selected, with brackets drawn by the style sheet
  // (found in the run on a real page). Such blocks are short and end no
  // sentence, so start and end texts are looked for in the other blocks
  // first.
  const auto is_prose = [&](const std::pair<size_t, size_t>& block) {
    const size_t count = block.second - block.first;
    if (count >= 2 * kDirectiveWords) {
      return true;
    }
    if (count < kDirectiveWords) {
      return false;
    }
    for (size_t i = block.first; i < block.second; ++i) {
      if (EndsSentence(
              text_.substr(words_[i].begin, words_[i].end - words_[i].begin))) {
        return true;
      }
    }
    return false;
  };

  for (const bool prose_only : {true, false}) {
    for (size_t b = 0; b < blocks.size(); ++b) {
      if (prose_only && !is_prose(blocks[b])) {
        continue;
      }
      const auto [begin, stop] = blocks[b];
      const size_t start_count = StartCount(begin, stop - begin);
      if (b + 1 == blocks.size() && stop - begin <= 2 * kDirectiveWords) {
        // One short block is left: it is the directive, when nothing
        // earlier in the page may match it.
        if (start_count) {
          return Escaped(Text(begin, stop - begin), std::string());
        }
        break;
      }
      if (!start_count) {
        continue;
      }
      const size_t from = begin + start_count;
      for (size_t e = blocks.size(); e-- > b;) {
        if (prose_only && !is_prose(blocks[e])) {
          continue;
        }
        const size_t end_begin = std::max(blocks[e].first, from);
        const size_t end_stop = blocks[e].second;
        if (end_begin >= end_stop) {
          continue;
        }
        const size_t end_count = EndCount(from, end_stop, end_stop - end_begin);
        if (end_count) {
          return Escaped(Text(begin, start_count),
                         Text(end_stop - end_count, end_count));
        }
      }
      // The start text took its whole block and no end text was found
      // after it: that block alone.
      return Escaped(Text(begin, stop - begin), std::string());
    }
  }
  return DirectiveWithoutPage(passage);
}

GURL SourceLink(const GURL& url, std::string_view directive) {
  if (directive.empty() || !url.SchemeIsHTTPOrHTTPS()) {
    return GURL();
  }
  GURL::Replacements replacements;
  const std::string ref = base::StrCat({":~:", directive});
  replacements.SetRefStr(ref);
  return url.ReplaceComponents(replacements);
}

}  // namespace vietbrowser::ai_summary

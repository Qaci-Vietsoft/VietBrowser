// The links from a summary's sources to the page (add-ai-page-summary,
// design D7): a text directive for each passage, chosen with the page text
// so that Chromium highlights the passage itself.
//
// Chromium highlights from the first match of a directive's start text in
// the page to the first match of its end text after it, and it compares
// without case and without accents. The first and last words of a passage
// alone may therefore match earlier: on a real page, a passage that began
// with "Tập đoàn FPT" was highlighted from the page's title on, and one that
// began with "Lịch sử" from the table of contents (found in the run on a
// real page after task 5.2). The browser still has the page text when the
// summary arrives, so it chooses, for each passage, start and end texts that
// nothing before them in the page can match, in blocks that read like the
// page's own sentences where it can.

#ifndef VIETBROWSER_BROWSER_AI_SUMMARY_SOURCE_LINK_H_
#define VIETBROWSER_BROWSER_AI_SUMMARY_SOURCE_LINK_H_

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

class GURL;

namespace vietbrowser::ai_summary {

// The page text (PageText::text, as sent), split for finding passages in it.
class SourceFinder {
 public:
  // `page_text` must outlive the finder.
  explicit SourceFinder(std::string_view page_text);
  SourceFinder(const SourceFinder&) = delete;
  SourceFinder& operator=(const SourceFinder&) = delete;
  ~SourceFinder();

  // The escaped text directive ("text=...") that highlights `passage`, a
  // part of the page text; empty when `passage` has no word. Lines and
  // table cells of the page text are blocks of the page, and a start or end
  // text lies within one block, as Chromium requires.
  // - The start text is the first words of the passage's first block: 4,
  //   or more when something earlier in the page may match them. When even
  //   the whole block may match earlier, the start moves to the passage's
  //   next block, and so on.
  // - The end text is found the same way from the end of the passage's last
  //   block, among the words after the start text.
  // - Blocks that read like sentences (8 words or more, or 4 or more with
  //   the end of a sentence) are tried first: Chromium may not find the
  //   words of a page's controls, such as Wikipedia's "[sửa | sửa mã nguồn]"
  //   links, which the page text has. The others are tried after them.
  // - A passage, or what is left of it, of one block and at most 8 words is
  //   the directive itself.
  // - A passage not in the page text is found by the first 4 words of its
  //   first line and the last 4 of its last line.
  std::string TextDirective(std::string_view passage) const;

 private:
  struct Word {
    // Byte offsets in the page text.
    size_t begin;
    size_t end;
    // The block: lines and table cells are counted together.
    size_t block;
    // The word as Chromium compares it: no case, no accents.
    std::u16string key;
  };

  // The words [first, first + count), with one space between them.
  std::string Text(size_t first, size_t count) const;
  // Whether `count` words from `term` may match the page from word `at`.
  bool MayMatchAt(size_t at, size_t term, size_t count) const;
  // The fewest words from `first` on, at most `available`, that nothing
  // before them may match; 0 when even `available` words do not do.
  size_t StartCount(size_t first, size_t available) const;
  // The fewest words ending before `end`, at most `available`, that nothing
  // from word `from` on may match before them; 0 when none do.
  size_t EndCount(size_t from, size_t end, size_t available) const;

  const std::string_view text_;
  std::vector<Word> words_;
};

// `url` with `directive` as its fragment directive (":~:" + `directive`), the
// address that shows the passage; an invalid GURL when `directive` is empty
// or `url` is not http or https.
GURL SourceLink(const GURL& url, std::string_view directive);

}  // namespace vietbrowser::ai_summary

#endif  // VIETBROWSER_BROWSER_AI_SUMMARY_SOURCE_LINK_H_

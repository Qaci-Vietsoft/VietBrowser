// Tests for the text directives of a summary's sources (add-ai-page-summary,
// design D7). The pages are written as PageText::text is: one block of the
// page per line, table cells separated by tabs.

#include "vietbrowser/browser/ai_summary/source_link.h"

#include <string>

#include "components/shared_highlighting/core/common/text_fragment.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace vietbrowser::ai_summary {
namespace {

std::string Directive(const std::string& start, const std::string& end = "") {
  return shared_highlighting::TextFragment(start, end, "", "")
      .ToEscapedString();
}

std::string For(const std::string& passage, const std::string& page) {
  return SourceFinder(page).TextDirective(passage);
}

TEST(SourceLinkTest, ShortPassageIsTheDirective) {
  EXPECT_EQ(Directive("Hà Nội có mưa lớn vào chiều nay."),
            For("Hà Nội có mưa lớn vào chiều nay.",
                "Tin số 1\nHà Nội có mưa lớn vào chiều nay.\n"
                "Người dân nên mang theo áo mưa."));
}

TEST(SourceLinkTest, LongPassageByItsFirstAndLastWords) {
  EXPECT_EQ(Directive("Người dân nên mang", "trước khi ra đường."),
            For("Người dân nên mang theo áo mưa và kiểm tra dự báo trước khi "
                "ra đường.",
                "Tin số 1\nNgười dân nên mang theo áo mưa và kiểm tra dự báo "
                "trước khi ra đường."));
}

// The case found on a real page: the passage begins with a short block that
// is also the page's title, then table cells. The start is in the first
// block that reads like a sentence.
TEST(SourceLinkTest, FirstBlockAlsoTheTitle) {
  const std::string page =
      "Tập đoàn FPT\nMục lục\nLịch sử\nTập đoàn FPT\n"
      "Loại hình\tCông ty cổ phần\n"
      "Tập đoàn FPT (tiếng Anh: FPT Corporation) là công ty thuộc top 20 "
      "doanh nghiệp tư nhân lớn nhất tại Việt Nam.";
  EXPECT_EQ(Directive("Tập đoàn FPT (tiếng", "nhất tại Việt Nam."),
            For("Tập đoàn FPT\nLoại hình\tCông ty cổ phần\n"
                "Tập đoàn FPT (tiếng Anh: FPT Corporation) là công ty thuộc "
                "top 20 doanh nghiệp tư nhân lớn nhất tại Việt Nam.",
                page));
}

// The other case found on the real page: a section heading that the table
// of contents shows first.
TEST(SourceLinkTest, HeadingAlsoInTheTableOfContents) {
  const std::string page =
      "Mục lục\nLịch sử\nCơ cấu tổ chức\nĐừng nhầm với FTP.\nLịch sử\n"
      "Ngày 13 tháng 9 năm 1988, FPT được thành lập.";
  EXPECT_EQ(
      Directive("Ngày 13 tháng 9", "FPT được thành lập."),
      For("Lịch sử\nNgày 13 tháng 9 năm 1988, FPT được thành lập.", page));
}

// Chromium compares without case and accents: "lịch sự của fpt" matches the
// first 4 words of "Lịch sử của FPT bắt đầu...", so the start has 5.
TEST(SourceLinkTest, CaseAndAccentsDoNotSetWordsApart) {
  EXPECT_EQ(Directive("Lịch sử của FPT bắt", "1988 tại Hà Nội."),
            For("Lịch sử của FPT bắt đầu từ năm 1988 tại Hà Nội.",
                "Về lịch sự của fpt hôm nay.\n"
                "Lịch sử của FPT bắt đầu từ năm 1988 tại Hà Nội."));
}

// A match may begin after a bracket: "(Lịch sử của FPT)" matches the first
// 4 words.
TEST(SourceLinkTest, MatchAfterPunctuation) {
  EXPECT_EQ(Directive("Lịch sử của FPT rất", "và có nhiều mốc."),
            For("Lịch sử của FPT rất dài và có nhiều mốc.",
                "Xem (Lịch sử của FPT) bên dưới.\n"
                "Lịch sử của FPT rất dài và có nhiều mốc."));
}

TEST(SourceLinkTest, StartLongerWhenEarlierLinesBeginTheSame) {
  EXPECT_EQ(Directive("Năm 2006, FPT trở thành công", "ty đại chúng."),
            For("Năm 2006, FPT trở thành công ty đại chúng.",
                "Năm 2006, FPT trở thành nhà tài trợ.\n"
                "Năm 2006, FPT trở thành công ty đại chúng."));
}

// The end is searched after the start: the last 4 words are also at the end
// of the passage's first line, so the end has 5.
TEST(SourceLinkTest, EndLongerWhenItsWordsComeEarlierInThePassage) {
  EXPECT_EQ(
      Directive("Năm 1998, FPT trở", "rộng Internet tại Việt Nam."),
      For("Năm 1998, FPT trở thành nhà cung cấp Internet tại Việt Nam.\n"
          "Sau đó FPT mở rộng Internet tại Việt Nam.",
          "Tin\nNăm 1998, FPT trở thành nhà cung cấp Internet tại Việt Nam.\n"
          "Sau đó FPT mở rộng Internet tại Việt Nam.\nHết."));
}

// Table cells are blocks: no start or end text spans two of them.
TEST(SourceLinkTest, TableCellsAreBlocks) {
  EXPECT_EQ(Directive("Loại hình", "Công ty cổ phần"),
            For("Loại hình\tCông ty cổ phần",
                "Bảng\nLoại hình\tCông ty cổ phần\nKết thúc."));
}

// The other case: after the table of contents' heading come Wikipedia's
// edit links, which Chromium does not find.
TEST(SourceLinkTest, EditLinksLeftOut) {
  EXPECT_EQ(Directive("Ngày 13 tháng 9", "Công nghệ Thực phẩm."),
            For("Lịch sử\n[sửa | sửa mã nguồn]\nNgày 13 tháng 9 năm 1988, "
                "FPT được thành lập với tên gọi Công ty Công nghệ Thực phẩm.",
                "Mục lục\nLịch sử\nLịch sử\n[sửa | sửa mã nguồn]\n"
                "Ngày 13 tháng 9 năm 1988, FPT được thành lập với tên gọi "
                "Công ty Công nghệ Thực phẩm."));
}

// Blocks that do not read like sentences are used when there is no other.
TEST(SourceLinkTest, ShortBlocksWhenNoSentence) {
  EXPECT_EQ(Directive("Cơ cấu tổ chức", "ty TNHH FPT IS"),
            For("Cơ cấu tổ chức\nCông ty TNHH Phần mềm FPT\n"
                "Công ty TNHH FPT IS",
                "Mục lục\nCơ cấu tổ chức\nCông ty TNHH Phần mềm FPT\n"
                "Công ty TNHH FPT IS"));
}

// A no-break space separates words, as other spaces do: Wikipedia writes
// one in dates, and the page text has it between two spaces.
TEST(SourceLinkTest, NoBreakSpaceBetweenWords) {
  EXPECT_EQ(Directive("13 tháng 9 năm 1988; 38 năm trước"),
            For("Thành lập\t13 \u00a0 tháng 9 năm 1988; 38 năm trước",
                "Tập đoàn FPT\nThành lập\t13 \u00a0 tháng 9 năm 1988; 38 năm "
                "trước\nKết thúc."));
  EXPECT_EQ(Directive("Ngày 13 tháng 9", "Công nghệ Thực phẩm."),
            For("Ngày 13\u00a0tháng 9 năm 1988, FPT được thành lập với tên "
                "gọi Công ty Công nghệ Thực phẩm.",
                "Lịch sử\nNgày 13\u00a0tháng 9 năm 1988, FPT được thành lập "
                "với tên gọi Công ty Công nghệ Thực phẩm."));
  EXPECT_EQ(
      Directive("Đầu dòng một của", "là cuối dòng hai."),
      For("Đầu\u00a0dòng một của đoạn\nvà đây là cuối\u00a0dòng hai.", "Tin"));
}

// A passage may begin within a word of the page: that part is left out.
TEST(SourceLinkTest, PartOfAWordLeftOut) {
  EXPECT_EQ(Directive("FPT có hệ thống", "tại 30 quốc gia."),
            For("[22]\nCơ cấu tổ chức\n"
                "FPT có hệ thống văn phòng tại 30 quốc gia.",
                "FPT Automotive làm phần mềm cho ô tô.[22]\nCơ cấu tổ chức\n"
                "FPT có hệ thống văn phòng tại 30 quốc gia."));
}

TEST(SourceLinkTest, PassageNotInThePage) {
  EXPECT_EQ(Directive("Câu này không có", "để thử nghiệm thôi."),
            For("Câu này không có trong trang, viết dài để thử nghiệm thôi.",
                "Tin số 1\nHà Nội có mưa lớn vào chiều nay."));
  EXPECT_EQ(Directive("Đầu dòng một của", "là cuối dòng hai."),
            For("Đầu dòng một của đoạn\nvà đây là cuối dòng hai.", "Tin"));
  EXPECT_EQ("", For("  \n ", "Tin"));
  EXPECT_EQ("", For("", "Tin"));
}

TEST(SourceLinkTest, SourceLink) {
  const std::string directive = Directive("Hà Nội có mưa");
  EXPECT_EQ(GURL("https://tin-tuc.test/bai?so=1#:~:" + directive),
            SourceLink(GURL("https://tin-tuc.test/bai?so=1#dau"), directive));
  EXPECT_FALSE(SourceLink(GURL("https://tin-tuc.test/"), "").is_valid());
  EXPECT_FALSE(SourceLink(GURL("file:///bai.html"), directive).is_valid());
}

}  // namespace
}  // namespace vietbrowser::ai_summary

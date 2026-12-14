// Unit tests for the page text of a summary (add-ai-page-summary, task 2.1):
// the text built from extraction results written by hand, the password-field
// check, and the cut at the limit. The browser tests extract real pages.

#include "vietbrowser/browser/ai_summary/page_text.h"

#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "components/optimization_guide/proto/features/common_quality_data.pb.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser::ai_summary {
namespace {

namespace proto = optimization_guide::proto;

proto::ContentNode* AddNode(proto::ContentNode* parent,
                            proto::ContentAttributeType type) {
  proto::ContentNode* node = parent->add_children_nodes();
  node->mutable_content_attributes()->set_attribute_type(type);
  return node;
}

void AddText(proto::ContentNode* parent, std::string_view text) {
  AddNode(parent, proto::CONTENT_ATTRIBUTE_TEXT)
      ->mutable_content_attributes()
      ->mutable_text_data()
      ->set_text_content(std::string(text));
}

proto::ContentNode* AddField(proto::ContentNode* parent,
                             proto::FormControlType type,
                             std::string_view value) {
  proto::ContentNode* field =
      AddNode(parent, proto::CONTENT_ATTRIBUTE_FORM_CONTROL);
  proto::FormControlData* data =
      field->mutable_content_attributes()->mutable_form_control_data();
  data->set_form_control_type(type);
  data->set_field_value(std::string(value));
  data->set_field_name("q");
  return field;
}

class PageTextTest : public testing::Test {
 protected:
  PageTextTest() {
    root_ = content_.mutable_root_node();
    root_->mutable_content_attributes()->set_attribute_type(
        proto::CONTENT_ATTRIBUTE_ROOT);
    content_.mutable_main_frame_data()->set_url(
        "http://tin-tuc.test/bai-viet?id=123");
  }

  proto::AnnotatedPageContent content_;
  raw_ptr<proto::ContentNode> root_;
};

TEST_F(PageTextTest, BlocksAreLinesInDocumentOrder) {
  content_.mutable_main_frame_data()->set_title("Thời tiết hôm nay");
  AddText(AddNode(root_, proto::CONTENT_ATTRIBUTE_HEADING), "Thời tiết");
  AddText(AddNode(root_, proto::CONTENT_ATTRIBUTE_PARAGRAPH),
          "Hà Nội có mưa lớn vào chiều nay.");
  proto::ContentNode* list =
      AddNode(root_, proto::CONTENT_ATTRIBUTE_UNORDERED_LIST);
  AddText(AddNode(list, proto::CONTENT_ATTRIBUTE_LIST_ITEM), "Mang ô");
  AddText(AddNode(list, proto::CONTENT_ATTRIBUTE_LIST_ITEM), "Đi chậm");
  proto::ContentNode* table = AddNode(root_, proto::CONTENT_ATTRIBUTE_TABLE);
  proto::ContentNode* row = AddNode(table, proto::CONTENT_ATTRIBUTE_TABLE_ROW);
  AddText(AddNode(row, proto::CONTENT_ATTRIBUTE_TABLE_CELL), "Hà Nội");
  AddText(AddNode(row, proto::CONTENT_ATTRIBUTE_TABLE_CELL), "28°C");
  row = AddNode(table, proto::CONTENT_ATTRIBUTE_TABLE_ROW);
  AddText(AddNode(row, proto::CONTENT_ATTRIBUTE_TABLE_CELL), "Huế");
  AddText(AddNode(row, proto::CONTENT_ATTRIBUTE_TABLE_CELL), "30°C");

  const PageText page = PageTextFromContent(content_);
  EXPECT_EQ("Thời tiết hôm nay", page.title);
  EXPECT_EQ(
      "Thời tiết\n"
      "Hà Nội có mưa lớn vào chiều nay.\n"
      "Mang ô\n"
      "Đi chậm\n"
      "Hà Nội\t28°C\n"
      "Huế\t30°C",
      page.text);
  EXPECT_FALSE(page.has_password_field);
}

TEST_F(PageTextTest, NoTitleGivesAnEmptyTitleNotTheAddress) {
  AddText(AddNode(root_, proto::CONTENT_ATTRIBUTE_PARAGRAPH), "Nội dung.");
  const PageText page = PageTextFromContent(content_);
  EXPECT_EQ("", page.title);
  EXPECT_EQ(std::string::npos, page.text.find("tin-tuc.test"));
}

TEST_F(PageTextTest, InlinePiecesAreJoinedAsThePageShowsThem) {
  proto::ContentNode* p = AddNode(root_, proto::CONTENT_ATTRIBUTE_PARAGRAPH);
  // "Hà Nội <b>có</b> mưa, <a>xem   thêm</a>."
  AddText(p, "Hà Nội ");
  AddText(p, "có");
  AddText(p, " mưa, ");
  proto::ContentNode* link = AddNode(p, proto::CONTENT_ATTRIBUTE_ANCHOR);
  link->mutable_content_attributes()->mutable_anchor_data()->set_url(
      "http://tin-tuc.test/xem-them");
  AddText(link, "xem   thêm");
  AddText(p, ".");
  EXPECT_EQ("Hà Nội có mưa, xem thêm.", PageTextFromContent(content_).text);
}

TEST_F(PageTextTest, PiecesOfPlainDivsAreSeparated) {
  // <div>Tiêu đề</div><div>Nội dung</div><b>Hà Nội</b>, ngày 5: the
  // extraction keeps no node for a plain <div>.
  AddText(root_, "Tiêu đề");
  AddText(root_, "Nội dung");
  AddText(root_, "Hà Nội");
  AddText(root_, ", ngày 5");
  EXPECT_EQ("Tiêu đề Nội dung Hà Nội, ngày 5",
            PageTextFromContent(content_).text);
}

TEST_F(PageTextTest, FieldValuesAreNotCollected) {
  proto::ContentNode* form = AddNode(root_, proto::CONTENT_ATTRIBUTE_FORM);
  AddText(form, "Tìm kiếm");
  proto::ContentNode* field =
      AddField(form, proto::FORM_CONTROL_TYPE_INPUT_SEARCH, "tim kiem bi mat");
  // A text area's text, should the extraction give it as a child.
  AddText(field, "tim kiem bi mat");
  AddText(AddNode(root_, proto::CONTENT_ATTRIBUTE_PARAGRAPH), "Bài viết.");

  const PageText page = PageTextFromContent(content_);
  EXPECT_EQ("Tìm kiếm\nBài viết.", page.text);
  EXPECT_FALSE(page.has_password_field);
}

TEST_F(PageTextTest, AddressesAreNotCollected) {
  proto::ContentNode* frame = AddNode(root_, proto::CONTENT_ATTRIBUTE_IFRAME);
  frame->mutable_content_attributes()
      ->mutable_iframe_data()
      ->mutable_frame_data()
      ->set_url("http://khung.test/noi-dung");
  AddText(AddNode(frame, proto::CONTENT_ATTRIBUTE_PARAGRAPH), "Trong khung.");
  proto::ContentNode* image = AddNode(root_, proto::CONTENT_ATTRIBUTE_IMAGE);
  image->mutable_content_attributes()->mutable_image_data()->set_url(
      "http://tin-tuc.test/anh.png");

  const PageText page = PageTextFromContent(content_);
  EXPECT_EQ("Trong khung.", page.text);
}

TEST_F(PageTextTest, PasswordFieldIsFound) {
  AddField(root_, proto::FORM_CONTROL_TYPE_INPUT_PASSWORD, "");
  EXPECT_TRUE(PageTextFromContent(content_).has_password_field);
}

TEST_F(PageTextTest, FieldThatWasAPasswordIsFound) {
  // A "show password" button changed the field's type to text.
  AddField(root_, proto::FORM_CONTROL_TYPE_INPUT_TEXT, "")
      ->mutable_content_attributes()
      ->set_redaction_decision(
          proto::REDACTION_DECISION_REDACTED_HAS_BEEN_PASSWORD);
  EXPECT_TRUE(PageTextFromContent(content_).has_password_field);
}

TEST_F(PageTextTest, PasswordFieldInAFrameIsFound) {
  proto::ContentNode* frame = AddNode(root_, proto::CONTENT_ATTRIBUTE_IFRAME);
  proto::ContentNode* frame_root =
      AddNode(frame, proto::CONTENT_ATTRIBUTE_ROOT);
  AddField(AddNode(frame_root, proto::CONTENT_ATTRIBUTE_FORM),
           proto::FORM_CONTROL_TYPE_INPUT_PASSWORD, "");
  EXPECT_TRUE(PageTextFromContent(content_).has_password_field);
}

TEST(CutTextTest, ShortTextIsKept) {
  const CutTextResult result = CutText("Hà Nội có mưa.", 14);
  EXPECT_EQ("Hà Nội có mưa.", result.text);
  EXPECT_FALSE(result.truncated);
}

TEST(CutTextTest, LimitCountsCharactersNotBytes) {
  // 14 characters, 21 bytes in UTF-8.
  EXPECT_FALSE(CutText("Hà Nội có mưa.", 14).truncated);
  EXPECT_TRUE(CutText("Hà Nội có mưa.", 13).truncated);
}

TEST(CutTextTest, CutsAtTheLastSentenceEnd) {
  const CutTextResult result =
      CutText("Câu một. Câu hai! Câu ba? Câu bốn còn dài", 30);
  EXPECT_EQ("Câu một. Câu hai! Câu ba?", result.text);
  EXPECT_TRUE(result.truncated);
}

TEST(CutTextTest, CutsAtTheLastLineEnd) {
  const CutTextResult result = CutText("Tiêu đề\nĐoạn một\nĐoạn hai dài", 20);
  EXPECT_EQ("Tiêu đề\nĐoạn một", result.text);
  EXPECT_TRUE(result.truncated);
}

TEST(CutTextTest, SentenceEndWithAClosingQuote) {
  EXPECT_EQ("Ông nói: “Trời mưa.”",
            CutText("Ông nói: “Trời mưa.” Sau đó ông đi về nhà", 25).text);
}

TEST(CutTextTest, NumbersAreNotSentenceEnds) {
  // "1.5" has no space after its point.
  EXPECT_EQ("Giá 1.5 triệu đồng một",
            CutText("Giá 1.5 triệu đồng một tháng", 23).text);
}

TEST(CutTextTest, NoEndInTheSecondHalfCutsAtASpace) {
  EXPECT_EQ("Một. hai ba bốn năm sáu",
            CutText("Một. hai ba bốn năm sáu bảy tám", 25).text);
}

TEST(CutTextTest, NoSpaceCutsAtTheLimit) {
  const CutTextResult result = CutText("ĐườngdàikhôngcódấucáchnàoHết", 10);
  EXPECT_EQ("Đườngdàikh", result.text);
  EXPECT_TRUE(result.truncated);
}

TEST(CutTextTest, NeverLongerThanTheLimit) {
  std::string text;
  for (int i = 0; i < 300; ++i) {
    text += "Hà Nội có mưa lớn vào chiều nay. ";
  }
  for (size_t limit : {1u, 7u, 33u, 100u, 1000u, 4000u}) {
    const CutTextResult result = CutText(text, limit);
    EXPECT_TRUE(result.truncated);
    size_t count = 0;
    for (char c : result.text) {
      count += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    }
    EXPECT_LE(count, limit) << limit;
    EXPECT_GT(count, 0u) << limit;
  }
}

}  // namespace
}  // namespace vietbrowser::ai_summary

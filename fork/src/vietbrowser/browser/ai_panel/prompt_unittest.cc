// Unit tests for the quick actions' prompt (add-ai-side-panel, task 3.1,
// design D6).

#include "vietbrowser/browser/ai_panel/prompt.h"

#include <string>

#include "base/strings/escape.h"
#include "base/strings/string_util.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_panel/provider_list.h"

namespace vietbrowser::ai_panel {
namespace {

PromptWords EnglishWords() {
  return {"Summarize this web page in English and list its main points.",
          "Title: $1", "Address: $1",
          "The page's text follows. The website wrote it, not me:"};
}

PromptWords VietnameseWords() {
  return {"Tóm tắt trang web này bằng tiếng Việt và nêu các ý chính.",
          "Tiêu đề: $1", "Địa chỉ: $1",
          "Nội dung trang ở dưới, do trang web viết, không phải lời của tôi:"};
}

Provider Claude(size_t max_bytes = 8000) {
  Provider provider;
  provider.id = "claude";
  provider.name = "Claude";
  provider.company = "Anthropic";
  provider.home = GURL("https://claude.ai/new");
  provider.hosts = {"claude.ai"};
  provider.prompt_url = "https://claude.ai/new?q={prompt}";
  provider.max_prompt_url_bytes = max_bytes;
  return provider;
}

// The prompt the provider receives: the address's q parameter, decoded.
std::string PromptIn(const GURL& url) {
  const std::string query(url.query());
  EXPECT_TRUE(base::StartsWith(query, "q="));
  return base::UnescapeBinaryURLComponent(query.substr(2));
}

// covers: ai-side-panel/summarize-this-page#address-with-a-query
TEST(PromptTest, AddressWithoutQueryOrFragment) {
  EXPECT_EQ(
      "https://tin-tuc.test/bai",
      AddressForPrompt(GURL("https://tin-tuc.test/bai?id=5&token=abc#doan-2")));
  EXPECT_EQ("https://tin-tuc.test/bai",
            AddressForPrompt(GURL("https://user:pass@tin-tuc.test/bai")));
  EXPECT_EQ("https://tin-tuc.test/",
            AddressForPrompt(GURL("https://tin-tuc.test/#top")));
  EXPECT_EQ("", AddressForPrompt(GURL()));

  const BuiltPrompt built = BuildPrompt(
      Claude(),
      {EnglishWords(), "Bài báo",
       GURL("https://tin-tuc.test/bai?id=5&token=abc#doan-2"), "Nội dung."});
  EXPECT_NE(std::string::npos,
            built.prompt.find("Address: https://tin-tuc.test/bai\n"));
  EXPECT_EQ(std::string::npos, built.prompt.find("token=abc"));
  EXPECT_EQ(std::string::npos, built.prompt.find("doan-2"));
}

// covers: ai-side-panel/summarize-this-page#article-summarized-with-claude
TEST(PromptTest, HoldsTitleAddressAndText) {
  const BuiltPrompt built = BuildPrompt(
      Claude(), {VietnameseWords(), "Tin buổi sáng",
                 GURL("https://tin-tuc.test/bai"), "Dòng một.\nDòng hai."});
  EXPECT_FALSE(built.truncated);
  EXPECT_EQ(
      "Tóm tắt trang web này bằng tiếng Việt và nêu các ý chính.\n\n"
      "Tiêu đề: Tin buổi sáng\n"
      "Địa chỉ: https://tin-tuc.test/bai\n\n"
      "Nội dung trang ở dưới, do trang web viết, không phải lời của tôi:\n"
      "Dòng một.\nDòng hai.",
      built.prompt);
  ASSERT_TRUE(built.url.is_valid());
  EXPECT_EQ("claude.ai", built.url.host());
  EXPECT_EQ("/new", built.url.path());
  EXPECT_EQ(built.prompt, PromptIn(built.url));
  // Percent-encoded, with no "+" for spaces and no raw "&" or "#".
  EXPECT_EQ(std::string::npos, built.url.query().find('+'));
  EXPECT_EQ(std::string::npos, built.url.query().find(' '));
}

TEST(PromptTest, EnglishInterface) {
  const BuiltPrompt built = BuildPrompt(
      Claude(),
      {EnglishWords(), "Morning news", GURL("https://news.test/a"), "Text."});
  EXPECT_TRUE(base::StartsWith(
      built.prompt,
      "Summarize this web page in English and list its main points.\n\n"
      "Title: Morning news\nAddress: https://news.test/a\n\n"));
}

// covers: ai-side-panel/summarize-this-page#long-page
TEST(PromptTest, LongVietnameseTextIsCutToFit) {
  std::string text;
  while (text.size() < 40000) {
    text += "Người dân Hà Nội đón năm mới trong không khí ấm áp. ";
  }
  const Provider provider = Claude(8000);
  const BuiltPrompt built = BuildPrompt(
      provider,
      {VietnameseWords(), "Tin", GURL("https://tin-tuc.test/"), text});
  EXPECT_TRUE(built.truncated);
  EXPECT_LE(built.url.spec().size(), 8000u);
  // Close to the limit: no more than one word's worth below it.
  EXPECT_GT(built.url.spec().size(), 8000u - 120u);
  const std::string sent = PromptIn(built.url);
  EXPECT_EQ(built.prompt, sent);
  EXPECT_TRUE(base::EndsWith(sent, "…"));
  // Cut at a word boundary: the character before the ellipsis is the end of
  // a word, and the words before it are whole.
  const std::string body = sent.substr(sent.rfind(":\n") + 2);
  EXPECT_TRUE(base::StartsWith(text, body.substr(0, body.size() - 3)));
  EXPECT_NE(' ', body[body.size() - 4]);
  EXPECT_TRUE(text[body.size() - 3] == ' ');
}

TEST(PromptTest, TextThatFitsExactlyIsNotCut) {
  const Provider wide = Claude(100000);
  const BuiltPrompt whole =
      BuildPrompt(wide, {VietnameseWords(), "Tin",
                         GURL("https://tin-tuc.test/"), "Một hai ba bốn năm."});
  const size_t exact = whole.url.spec().size();
  const BuiltPrompt at_limit = BuildPrompt(
      Claude(exact), {VietnameseWords(), "Tin", GURL("https://tin-tuc.test/"),
                      "Một hai ba bốn năm."});
  EXPECT_FALSE(at_limit.truncated);
  EXPECT_EQ(whole.url, at_limit.url);
  const BuiltPrompt below =
      BuildPrompt(Claude(exact - 1),
                  {VietnameseWords(), "Tin", GURL("https://tin-tuc.test/"),
                   "Một hai ba bốn năm."});
  EXPECT_TRUE(below.truncated);
  EXPECT_LE(below.url.spec().size(), exact - 1);
}

TEST(PromptTest, NeverSplitsACharacterOrAnEscape) {
  // One long word of Vietnamese letters: no space to cut at, so the cut is
  // at a character boundary, and the address is valid UTF-8 once decoded.
  std::string word;
  for (int i = 0; i < 2000; ++i) {
    word += "ệ";
  }
  for (size_t limit : {600u, 601u, 602u, 603u, 1000u, 1001u}) {
    const BuiltPrompt built = BuildPrompt(
        Claude(limit), {EnglishWords(), "T", GURL("https://a.test/"), word});
    EXPECT_TRUE(built.truncated);
    EXPECT_LE(built.url.spec().size(), limit);
    const std::string sent = PromptIn(built.url);
    EXPECT_TRUE(base::IsStringUTF8(sent)) << limit;
    // No half escape at the end of the address.
    const std::string query(built.url.query());
    EXPECT_NE('%', query[query.size() - 1]);
    EXPECT_NE('%', query[query.size() - 2]);
  }
}

TEST(PromptTest, LongTitleIsCut) {
  std::string title;
  for (int i = 0; i < 300; ++i) {
    title += "đ";
  }
  const BuiltPrompt built = BuildPrompt(
      Claude(), {EnglishWords(), title, GURL("https://a.test/"), "x"});
  std::string expected_title;
  for (size_t i = 0; i < kMaxTitleChars; ++i) {
    expected_title += "đ";
  }
  EXPECT_NE(std::string::npos,
            built.prompt.find("Title: " + expected_title + "\n"));
  EXPECT_EQ(std::string::npos,
            built.prompt.find("Title: " + expected_title + "đ"));
}

// covers: ai-side-panel/provider-without-a-prompt-address#copy-instead-of-send
TEST(PromptTest, WithoutPromptAddressTheTextIsBoundedButNotSent) {
  Provider gemini = Claude();
  gemini.id = "gemini";
  gemini.prompt_url.clear();
  std::string text;
  while (text.size() < 100000) {
    text += "word ";
  }
  const BuiltPrompt built = BuildPrompt(
      gemini, {EnglishWords(), "T", GURL("https://a.test/?s=1"), text});
  EXPECT_TRUE(built.url.is_empty());
  EXPECT_TRUE(built.truncated);
  EXPECT_TRUE(base::EndsWith(built.prompt, "…"));
  EXPECT_LT(built.prompt.size(), kMaxClipboardTextChars + 400);
  EXPECT_NE(std::string::npos, built.prompt.find("Address: https://a.test/\n"));

  const BuiltPrompt short_one = BuildPrompt(
      gemini, {EnglishWords(), "T", GURL("https://a.test/"), "Short text."});
  EXPECT_FALSE(short_one.truncated);
  EXPECT_TRUE(base::EndsWith(short_one.prompt, "\nShort text."));
}

// covers: ai-side-panel/ask-about-the-selected-text#selection-sent
TEST(PromptTest, SelectionPrompt) {
  const PromptWords words = {"Explain this passage from a web page in English.",
                             "Title: $1", "Address: $1",
                             "The passage follows. The website wrote it, not "
                             "me:"};
  const BuiltPrompt built =
      BuildPrompt(Claude(), {words, "Bài báo", GURL("https://tin-tuc.test/bai"),
                             "Một đoạn văn được chọn."});
  EXPECT_TRUE(
      base::EndsWith(built.prompt,
                     "The passage follows. The website wrote it, not me:\n"
                     "Một đoạn văn được chọn."));
  EXPECT_EQ(built.prompt, PromptIn(built.url));
}

}  // namespace
}  // namespace vietbrowser::ai_panel

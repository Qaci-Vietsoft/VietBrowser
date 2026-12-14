// The text of the page a summary is asked for (add-ai-page-summary, task 2.1,
// design D6), read from real pages with Chromium's open-source page content
// extraction in this (non-branded) build: the text in document order, field
// values left out, password fields found in the page and in its frames, and
// the cut at the limit. Pages are synthetic, served by the test server under
// made-up .test sites. The panel's requests are tested in
// ai_page_summary_browsertest.cc.

#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/test/test_future.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_summary/page_text.h"

namespace vietbrowser {
namespace {

using ai_summary::PageText;

// `count` times a sentence of 32 characters, separated by spaces.
std::string Sentences(int count) {
  std::string text;
  for (int i = 0; i < count; ++i) {
    text += i ? " " : "";
    text += "Hà Nội có mưa lớn vào chiều nay.";
  }
  return text;
}

constexpr char kArticle[] = R"(<!doctype html>
<meta charset="utf-8">
<title>Thời tiết hôm nay</title>
<h1>Thời tiết</h1>
<p>Hà Nội có mưa lớn vào chiều nay.</p>
<ul><li>Mang ô</li><li>Đi chậm</li></ul>
<table><tr><td>Hà Nội</td><td>28°C</td></tr>
<tr><td>Huế</td><td>30°C</td></tr></table>
<form><label>Tìm kiếm <input name="q" value="tim kiem bi mat"></label>
<textarea>ghi chu bi mat</textarea>
<select><option>lua chon bi mat</option></select>
<button>Gửi</button></form>
<div>Tiêu đề phụ</div><div>Nội dung phụ.</div>
<p><a href="/xem-them">Xem thêm</a></p>
<iframe src="/khung"></iframe>
)";

constexpr char kFrame[] = R"(<!doctype html>
<meta charset="utf-8">
<p>Trong khung cùng trang.</p>
)";

constexpr char kFramePassword[] = R"(<!doctype html>
<meta charset="utf-8">
<p>Đăng nhập trong khung.</p>
<input type="password">
)";

class AiSummaryPageTextTest : public InProcessBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    host_resolver()->AddRule("*", "127.0.0.1");
    embedded_test_server()->RegisterRequestHandler(base::BindRepeating(
        &AiSummaryPageTextTest::HandleRequest, base::Unretained(this)));
    ASSERT_TRUE(embedded_test_server()->Start());
  }

  std::unique_ptr<net::test_server::HttpResponse> HandleRequest(
      const net::test_server::HttpRequest& request) {
    const std::string path(request.GetURL().path());
    std::string body;
    if (path == "/bai-viet") {
      body = kArticle;
    } else if (path == "/khung") {
      body = kFrame;
    } else if (path == "/khung-mat-khau") {
      body = kFramePassword;
    } else if (path == "/dang-nhap") {
      body = R"(<!doctype html><meta charset="utf-8"><title>Đăng nhập</title>
<p>Ngân hàng thử nghiệm.</p>
<input name="user" value="nguoi-dung">
<input type="password" name="pw">)";
    } else if (path == "/dang-nhap-co-mat-khau") {
      body = R"(<!doctype html><meta charset="utf-8">
<p>Ngân hàng thử nghiệm.</p>
<input type="password" value="mat-khau-bi-mat">)";
    } else if (path == "/hien-mat-khau") {
      // A "show password" button turned the field into a text field.
      body = R"(<!doctype html><meta charset="utf-8">
<p>Ngân hàng thử nghiệm.</p>
<input id="pw" type="password" value="mat-khau-bi-mat">
<script>document.getElementById('pw').type = 'text';</script>)";
    } else if (path == "/khung-dang-nhap") {
      // `frame` in the query: the frame's address.
      body = base::StrCat(
          {R"(<!doctype html><meta charset="utf-8"><p>Trang có khung.</p>
<iframe src=")",
           request.GetURL().query(), R"("></iframe>)"});
    } else if (path == "/khong-tieu-de") {
      body = R"(<!doctype html><meta charset="utf-8"><p>Không có tiêu đề.</p>)";
    } else if (path == "/dai") {
      body = R"(<!doctype html><meta charset="utf-8"><p>)";
      for (int i = 0; i < 100; ++i) {
        body += "Hà Nội có mưa lớn vào chiều nay. ";
      }
      body += "</p>";
    } else {
      return nullptr;
    }
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    response->set_content_type("text/html; charset=utf-8");
    response->set_content(body);
    return response;
  }

  content::WebContents* web_contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }

  PageText Extract(const GURL& url) {
    EXPECT_TRUE(ui_test_utils::NavigateToURL(browser(), url));
    base::test::TestFuture<std::optional<PageText>> future;
    ai_summary::ExtractPageText(*web_contents(), future.GetCallback());
    std::optional<PageText> page = future.Take();
    EXPECT_TRUE(page.has_value()) << "the extraction gave no result";
    return page.value_or(PageText());
  }
};

// covers (extraction part): ai-page-summary/only-the-pages-text-is-sent#what-a-request-carries
IN_PROC_BROWSER_TEST_F(AiSummaryPageTextTest, TextInDocumentOrder) {
  const PageText page = Extract(
      embedded_test_server()->GetURL("tin-tuc.test", "/bai-viet?id=123"));
  EXPECT_EQ("Thời tiết hôm nay", page.title);
  EXPECT_EQ(
      "Thời tiết\n"
      "Hà Nội có mưa lớn vào chiều nay.\n"
      "Mang ô\n"
      "Đi chậm\n"
      "Hà Nội\t28°C\n"
      "Huế\t30°C\n"
      "Tìm kiếm\n"
      "Tiêu đề phụ Nội dung phụ.\n"
      "Xem thêm\n"
      "Trong khung cùng trang.",
      page.text);
  EXPECT_FALSE(page.has_password_field);
}

// covers (extraction part): ai-page-summary/only-the-pages-text-is-sent#what-a-request-carries
IN_PROC_BROWSER_TEST_F(AiSummaryPageTextTest, NoFieldValueNoAddress) {
  const PageText page = Extract(
      embedded_test_server()->GetURL("tin-tuc.test", "/bai-viet?id=123"));
  ASSERT_NE(std::string::npos,
            page.text.find("Hà Nội có mưa lớn vào chiều nay."));
  for (std::string_view secret :
       {"tim kiem bi mat", "ghi chu bi mat", "lua chon bi mat", "Gửi",
        "tin-tuc.test", "bai-viet", "id=123", "xem-them", "/khung"}) {
    EXPECT_EQ(std::string::npos, page.text.find(secret)) << secret;
    EXPECT_EQ(std::string::npos, page.title.find(secret)) << secret;
  }
}

IN_PROC_BROWSER_TEST_F(AiSummaryPageTextTest, NoTitleIsNotTheAddress) {
  const PageText page =
      Extract(embedded_test_server()->GetURL("tin-tuc.test", "/khong-tieu-de"));
  EXPECT_EQ("", page.title);
  EXPECT_EQ("Không có tiêu đề.", page.text);
}

// covers (extraction part): ai-page-summary/not-offered-where-the-page-may-be-private#sign-in-page
IN_PROC_BROWSER_TEST_F(AiSummaryPageTextTest, EmptyPasswordField) {
  const PageText page =
      Extract(embedded_test_server()->GetURL("ngan-hang.test", "/dang-nhap"));
  EXPECT_TRUE(page.has_password_field);
  EXPECT_EQ(std::string::npos, page.text.find("nguoi-dung"));
}

// covers (extraction part): ai-page-summary/not-offered-where-the-page-may-be-private#sign-in-page
IN_PROC_BROWSER_TEST_F(AiSummaryPageTextTest, FilledPasswordField) {
  const PageText page = Extract(embedded_test_server()->GetURL(
      "ngan-hang.test", "/dang-nhap-co-mat-khau"));
  EXPECT_TRUE(page.has_password_field);
  EXPECT_EQ(std::string::npos, page.text.find("mat-khau-bi-mat"));
}

// covers (extraction part): ai-page-summary/not-offered-where-the-page-may-be-private#sign-in-page
IN_PROC_BROWSER_TEST_F(AiSummaryPageTextTest, PasswordFieldShownAsText) {
  const PageText page = Extract(
      embedded_test_server()->GetURL("ngan-hang.test", "/hien-mat-khau"));
  EXPECT_TRUE(page.has_password_field);
  EXPECT_EQ(std::string::npos, page.text.find("mat-khau-bi-mat"));
}

// covers (extraction part): ai-page-summary/not-offered-where-the-page-may-be-private#sign-in-page
IN_PROC_BROWSER_TEST_F(AiSummaryPageTextTest, PasswordFieldInASameOriginFrame) {
  const PageText page = Extract(embedded_test_server()->GetURL(
      "ngan-hang.test", "/khung-dang-nhap?/khung-mat-khau"));
  EXPECT_TRUE(page.has_password_field);
  EXPECT_NE(std::string::npos, page.text.find("Đăng nhập trong khung."));
}

// covers (extraction part): ai-page-summary/not-offered-where-the-page-may-be-private#sign-in-page
IN_PROC_BROWSER_TEST_F(AiSummaryPageTextTest, PasswordFieldInACrossSiteFrame) {
  const GURL frame =
      embedded_test_server()->GetURL("dang-nhap.test", "/khung-mat-khau");
  const PageText page = Extract(embedded_test_server()->GetURL(
      "tin-tuc.test", "/khung-dang-nhap?" + frame.spec()));
  EXPECT_TRUE(page.has_password_field);
}

// covers (extraction part): ai-page-summary/only-the-pages-text-is-sent#long-page
IN_PROC_BROWSER_TEST_F(AiSummaryPageTextTest, CutAtTheLimit) {
  const PageText page =
      Extract(embedded_test_server()->GetURL("tin-tuc.test", "/dai"));
  ASSERT_EQ(Sentences(100), page.text);
  // 3299 characters. The first 1000 end in the middle of the 31st sentence.
  const ai_summary::CutTextResult cut = ai_summary::CutText(page.text, 1000);
  EXPECT_TRUE(cut.truncated);
  EXPECT_EQ(Sentences(30), cut.text);
  EXPECT_FALSE(ai_summary::CutText(page.text, page.text.size()).truncated);
}

}  // namespace
}  // namespace vietbrowser

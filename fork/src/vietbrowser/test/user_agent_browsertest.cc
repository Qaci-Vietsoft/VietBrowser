// Browser tests of what VietBrowser sends to websites to identify itself:
// the User-Agent string and the User-Agent Client Hints brand list.

#include <string>

#include "base/strings/strcat.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"
#include "build/build_config.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/version_info/version_info.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/re2/src/re2/re2.h"

namespace vietbrowser {
namespace {

class UserAgentTest : public InProcessBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    embedded_test_server()->RegisterRequestMonitor(base::BindRepeating(
        &UserAgentTest::OnRequest, base::Unretained(this)));
    embedded_test_server()->ServeFilesFromSourceDirectory("chrome/test/data");
    ASSERT_TRUE(embedded_test_server()->Start());
  }

  void OnRequest(const net::test_server::HttpRequest& request) {
    if (request.relative_url != "/simple.html") {
      return;
    }
    base::AutoLock lock(lock_);
    auto it = request.headers.find("Sec-CH-UA");
    sec_ch_ua_ = it == request.headers.end() ? "(not sent)" : it->second;
  }

  std::string sec_ch_ua() {
    base::AutoLock lock(lock_);
    return sec_ch_ua_;
  }

  content::WebContents* contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }

  const std::string major_ = version_info::GetMajorVersionNumber();

 private:
  base::Lock lock_;
  std::string sec_ch_ua_ GUARDED_BY(lock_);
};

// covers: browser-identity/identification-sent-to-websites#page-reads-the-user-agent
IN_PROC_BROWSER_TEST_F(UserAgentTest, UserAgentIsChromesReducedFormat) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/simple.html")));
  std::string ua = content::EvalJs(contents(), "navigator.userAgent").ExtractString();
#if BUILDFLAG(IS_LINUX)
  const std::string platform = R"(X11; Linux x86_64)";
#elif BUILDFLAG(IS_WIN)
  const std::string platform = R"(Windows NT 10\.0; Win64; x64)";
#elif BUILDFLAG(IS_MAC)
  const std::string platform = R"(Macintosh; Intel Mac OS X 10_15_7)";
#endif
  const std::string reduced = base::StrCat(
      {R"(Mozilla/5\.0 \()", platform,
       R"(\) AppleWebKit/537\.36 \(KHTML, like Gecko\) Chrome/)", major_,
       R"(\.0\.0\.0 Safari/537\.36)"});
  EXPECT_TRUE(RE2::FullMatch(ua, reduced)) << ua;
  EXPECT_EQ(ua.find("VietBrowser"), std::string::npos) << "no product token";
}

// covers: browser-identity/identification-sent-to-websites#page-reads-the-client-hints-brands
IN_PROC_BROWSER_TEST_F(UserAgentTest, BrandsListVietBrowserAndChromium) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/simple.html")));

  // navigator.userAgentData.brands: VietBrowser, Chromium and one GREASE
  // entry, each with the major version.
  std::string brands =
      content::EvalJs(contents(),
                      "navigator.userAgentData.brands.map("
                      "b => b.brand + '/' + b.version).sort().join(', ')")
          .ExtractString();
  EXPECT_THAT(brands, testing::HasSubstr("VietBrowser/" + major_)) << brands;
  EXPECT_THAT(brands, testing::HasSubstr("Chromium/" + major_)) << brands;
  EXPECT_EQ(content::EvalJs(contents(), "navigator.userAgentData.brands.length"), 3)
      << brands;
  EXPECT_EQ(brands.find("Google Chrome"), std::string::npos) << brands;

  // The Sec-CH-UA request header carries the same list.
  std::string header = sec_ch_ua();
  EXPECT_THAT(header, testing::HasSubstr("\"VietBrowser\";v=\"" + major_ + "\""))
      << header;
  EXPECT_THAT(header, testing::HasSubstr("\"Chromium\";v=\"" + major_ + "\""))
      << header;
  EXPECT_EQ(header.find("Google Chrome"), std::string::npos) << header;
}

}  // namespace
}  // namespace vietbrowser

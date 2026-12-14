// Where "Summarize page" is offered (add-ai-page-summary, task 2.2, design
// D10): the rule for profiles and pages, on real tabs. The menus that follow
// the rule are tested in ai_page_summary_browsertest.cc. Pages are synthetic,
// under made-up .test sites.

#include <string>
#include <tuple>

#include "base/command_line.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/security_interstitials/content/security_interstitial_tab_helper.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_summary/availability.h"
#include "vietbrowser/browser/ai_summary/config.h"

namespace vietbrowser {
namespace {

using ai_summary::Availability;
using ai_summary::AvailabilityForPage;

class AiSummaryAvailabilityTest : public InProcessBrowserTest {
 protected:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    InProcessBrowserTest::SetUpCommandLine(command_line);
    // Nothing answers there: the rule never asks the gateway.
    command_line->AppendSwitchASCII(ai_summary::switches::kAiGatewayUrl,
                                    "http://127.0.0.1:9");
  }

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    host_resolver()->AddRule("*", "127.0.0.1");
    host_resolver()->AddSimulatedFailure("khong-ton-tai.test");
    ASSERT_TRUE(embedded_test_server()->Start());
  }

  Availability AvailabilityAt(BrowserWindowInterface* window, const GURL& url) {
    std::ignore = ui_test_utils::NavigateToURL(window, url);
    content::WebContents* contents =
        window->GetTabStripModel()->GetActiveWebContents();
    // False for an error or warning page: the wait is all that is needed.
    std::ignore = content::WaitForLoadStop(contents);
    return AvailabilityForPage(*contents);
  }

  Availability AvailabilityAt(const GURL& url) {
    return AvailabilityAt(browser(), url);
  }
};

IN_PROC_BROWSER_TEST_F(AiSummaryAvailabilityTest, WebPage) {
  EXPECT_EQ(Availability::kAvailable,
            AvailabilityAt(embedded_test_server()->GetURL("tin-tuc.test",
                                                          "/title1.html")));
}

// covers (rule part): ai-page-summary/not-offered-where-the-page-may-be-private#incognito-window
IN_PROC_BROWSER_TEST_F(AiSummaryAvailabilityTest, IncognitoWindow) {
  BrowserWindowInterface* incognito = CreateIncognitoBrowser();
  EXPECT_EQ(Availability::kNotRegularProfile,
            AvailabilityAt(incognito, embedded_test_server()->GetURL(
                                          "tin-tuc.test", "/title1.html")));
}

IN_PROC_BROWSER_TEST_F(AiSummaryAvailabilityTest, BrowserAndLocalPages) {
  for (const char* url :
       {"chrome://version", "about:blank", "data:text/html,<p>Xin chào</p>"}) {
    EXPECT_EQ(Availability::kNotWebPage, AvailabilityAt(GURL(url))) << url;
  }
}

IN_PROC_BROWSER_TEST_F(AiSummaryAvailabilityTest, NetworkErrorPage) {
  EXPECT_EQ(Availability::kErrorOrWarningPage,
            AvailabilityAt(GURL("http://khong-ton-tai.test/")));
}

// A certificate warning here; the phishing warning is tested in
// ai_page_summary_browsertest.cc.
// covers (rule part): ai-page-summary/not-offered-where-the-page-may-be-private#warning-page
IN_PROC_BROWSER_TEST_F(AiSummaryAvailabilityTest, CertificateWarningPage) {
  net::EmbeddedTestServer https(net::EmbeddedTestServer::TYPE_HTTPS);
  https.SetSSLConfig(net::EmbeddedTestServer::CERT_MISMATCHED_NAME);
  https.ServeFilesFromSourceDirectory("chrome/test/data");
  ASSERT_TRUE(https.Start());
  const Availability availability =
      AvailabilityAt(https.GetURL("tin-tuc.test", "/title1.html"));
  content::WebContents* contents =
      browser()->tab_strip_model()->GetActiveWebContents();
  const auto* interstitials =
      security_interstitials::SecurityInterstitialTabHelper::FromWebContents(
          contents);
  ASSERT_TRUE(interstitials && interstitials->IsDisplayingInterstitial())
      << "no certificate warning was shown";
  EXPECT_EQ(Availability::kErrorOrWarningPage, availability);
}

class AiSummaryWithoutGatewayTest : public InProcessBrowserTest {};

// covers (rule part): ai-page-summary/shown-as-unavailable-without-a-gateway#build-without-a-gateway-address
IN_PROC_BROWSER_TEST_F(AiSummaryWithoutGatewayTest, NoGateway) {
  ASSERT_TRUE(embedded_test_server()->Start());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/title1.html")));
  EXPECT_EQ(Availability::kNoGateway,
            AvailabilityForPage(
                *browser()->tab_strip_model()->GetActiveWebContents()));
}

}  // namespace
}  // namespace vietbrowser

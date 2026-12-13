// Browser tests of the Vietnamese lookalike list (add-scam-and-login-protection,
// task 3.2, design D3; spec phishing-protection, "Lookalikes of Vietnamese
// sites warned about"). The browser uses its real, generated top domains
// (patches 0026 and 0027). Every name resolves to a local HTTPS test server,
// which a mock certificate verifier accepts, so no request leaves the machine.
//
// Chromium checks for lookalikes only once a Safety Tips configuration is
// loaded (LookalikeUrlService::CheckUrlForLookalikes: "When there's no proto
// ... don't block"). Chrome downloads it from Google as a component; whether
// VietBrowser keeps Google's component updates is owner decision 0.4(d), and
// how VietBrowser gets a configuration is open decision (s11). As
// Chromium's own lookalike tests do, VietnameseLookalikeTest loads an empty
// configuration, as if the component had arrived with no allowlist;
// WithoutSafetyTipsConfiguration shows what happens without one.

#include <string>

#include "base/files/file_path.h"
#include "base/path_service.h"
#include "chrome/browser/lookalikes/lookalike_url_blocking_page.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/lookalikes/core/safety_tip_test_utils.h"
#include "components/security_interstitials/content/security_interstitial_page.h"
#include "components/security_interstitials/content/security_interstitial_tab_helper.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/content_mock_cert_verifier.h"
#include "content/public/test/test_navigation_observer.h"
#include "net/base/net_errors.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace vietbrowser {
namespace {

class LookalikeTestBase : public InProcessBrowserTest {
 public:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    InProcessBrowserTest::SetUpCommandLine(command_line);
    mock_cert_verifier_.SetUpCommandLine(command_line);
  }
  void SetUpInProcessBrowserTestFixture() override {
    InProcessBrowserTest::SetUpInProcessBrowserTestFixture();
    mock_cert_verifier_.SetUpInProcessBrowserTestFixture();
  }
  void TearDownInProcessBrowserTestFixture() override {
    mock_cert_verifier_.TearDownInProcessBrowserTestFixture();
    InProcessBrowserTest::TearDownInProcessBrowserTestFixture();
  }
  void SetUpOnMainThread() override {
    // Every name, the made-up ones included, goes to the local server.
    host_resolver()->AddRule("*", "127.0.0.1");
    mock_cert_verifier_.mock_cert_verifier()->set_default_result(net::OK);
    base::FilePath test_data;
    ASSERT_TRUE(base::PathService::Get(chrome::DIR_TEST_DATA, &test_data));
    https_server_.ServeFilesFromDirectory(test_data);
    ASSERT_TRUE(https_server_.Start());
  }

 protected:
  content::WebContents* contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }

  // Opens `host`'s test page as a link from a page would. (A typed address
  // would give the site an engagement score, and Chromium does not warn
  // about sites the user engages with.)
  void OpenAsLink(const std::string& host) {
    content::TestNavigationObserver observer(contents(), 1);
    NavigateParams params(browser(), https_server_.GetURL(host, "/simple.html"),
                          ui::PAGE_TRANSITION_LINK);
    params.initiator_origin = url::Origin::Create(GURL("about:blank"));
    params.disposition = WindowOpenDisposition::CURRENT_TAB;
    params.is_renderer_initiated = true;
    ui_test_utils::NavigateToURL(&params);
    observer.Wait();
  }

  security_interstitials::SecurityInterstitialPage* Interstitial() {
    auto* helper =
        security_interstitials::SecurityInterstitialTabHelper::FromWebContents(
            contents());
    return helper ? helper->GetBlockingPageForCurrentlyCommittedNavigationForTesting()
                  : nullptr;
  }

  bool ShowsLookalikeWarning() {
    security_interstitials::SecurityInterstitialPage* page = Interstitial();
    return page &&
           page->GetTypeForTesting() == LookalikeUrlBlockingPage::kTypeForTesting;
  }

  net::EmbeddedTestServer https_server_{net::EmbeddedTestServer::TYPE_HTTPS};

 private:
  content::ContentMockCertVerifier mock_cert_verifier_;
};

class VietnameseLookalikeTest : public LookalikeTestBase {
 public:
  void SetUpOnMainThread() override {
    LookalikeTestBase::SetUpOnMainThread();
    lookalikes::InitializeSafetyTipConfig();
  }
};

// With no Safety Tips configuration loaded, Chromium shows no lookalike
// warning at all. Recorded so that the dependency on owner decisions 0.4(d)
// and (s11) stays visible: this test changes when a decision gives
// VietBrowser a configuration of its own.
using WithoutSafetyTipsConfiguration = LookalikeTestBase;
IN_PROC_BROWSER_TEST_F(WithoutSafetyTipsConfiguration, NoWarning) {
  OpenAsLink("vietcornbank.com.vn");
  EXPECT_FALSE(Interstitial());
}

// covers: phishing-protection/lookalikes-of-vietnamese-sites-warned-about#imitation-of-a-banks-address
IN_PROC_BROWSER_TEST_F(VietnameseLookalikeTest, ImitationOfABanksAddress) {
  OpenAsLink("vietcornbank.com.vn");
  ASSERT_TRUE(ShowsLookalikeWarning());
  // The warning names the real site.
  const std::string text =
      content::EvalJs(contents(), "document.body.innerText").ExtractString();
  EXPECT_NE(text.find("vietcombank.com.vn"), std::string::npos) << text;
}

// covers: phishing-protection/lookalikes-of-vietnamese-sites-warned-about#genuine-site
IN_PROC_BROWSER_TEST_F(VietnameseLookalikeTest, GenuineSite) {
  for (const char* host : {"vietcombank.com.vn", "www.vietcombank.com.vn",
                           "momo.vn", "www.agribank.com.vn"}) {
    SCOPED_TRACE(host);
    OpenAsLink(host);
    EXPECT_FALSE(Interstitial());
    EXPECT_EQ(contents()->GetLastCommittedURL(),
              https_server_.GetURL(host, "/simple.html"));
  }
}

}  // namespace
}  // namespace vietbrowser

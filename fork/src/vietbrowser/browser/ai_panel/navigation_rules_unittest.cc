// Unit tests for where the panel's page may go (add-ai-side-panel, task 2.2,
// design D3).

#include "vietbrowser/browser/ai_panel/navigation_rules.h"

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_panel/provider_list.h"

namespace vietbrowser::ai_panel {
namespace {

Provider Perplexity() {
  Provider provider;
  provider.id = "perplexity";
  provider.home = GURL("https://www.perplexity.ai/");
  provider.hosts = {"www.perplexity.ai", "perplexity.ai"};
  provider.sign_in_hosts = {"accounts.google.com", "appleid.apple.com"};
  return provider;
}

TEST(NavigationRulesTest, ProviderAndSignInPagesStay) {
  const Provider provider = Perplexity();
  EXPECT_EQ(PanelNavigation::kStay,
            DecideNavigation(provider, GURL("https://www.perplexity.ai/s/1")));
  EXPECT_EQ(PanelNavigation::kStay,
            DecideNavigation(provider, GURL("https://perplexity.ai/")));
  EXPECT_EQ(
      PanelNavigation::kStay,
      DecideNavigation(provider, GURL("https://accounts.google.com/o/oauth2")));
  EXPECT_EQ(PanelNavigation::kStay,
            DecideNavigation(provider, GURL("about:blank")));
}

// covers: ai-side-panel/other-sites-open-in-a-tab#link-in-an-answer
TEST(NavigationRulesTest, OtherWebPagesOpenInATab) {
  const Provider provider = Perplexity();
  EXPECT_EQ(PanelNavigation::kOpenInTab,
            DecideNavigation(provider, GURL("https://tin-tuc.test/bai")));
  // Plain http on the provider's own host is another address.
  EXPECT_EQ(PanelNavigation::kOpenInTab,
            DecideNavigation(provider, GURL("http://www.perplexity.ai/")));
  EXPECT_EQ(PanelNavigation::kOpenInTab,
            DecideNavigation(provider, GURL("https://mail.google.com/")));
  EXPECT_EQ(
      PanelNavigation::kOpenInTab,
      DecideNavigation(provider, GURL("https://www.perplexity.ai.evil.test/")));
  // A file the provider's page made.
  EXPECT_EQ(
      PanelNavigation::kOpenInTab,
      DecideNavigation(provider,
                       GURL("blob:https://www.perplexity.ai/2b1c-44a0-9f3b")));
}

TEST(NavigationRulesTest, OtherSchemesAreRefused) {
  const Provider provider = Perplexity();
  for (const char* url :
       {"javascript:alert(1)", "data:text/html,<p>x", "file:///etc/hosts",
        "chrome://settings", "blob:https://evil.test/2b1c"}) {
    EXPECT_EQ(PanelNavigation::kRefuse, DecideNavigation(provider, GURL(url)))
        << url;
  }
}

// covers: ai-side-panel/sign-in-through-another-company#sign-in-with-google
TEST(NavigationRulesTest, SignInPopUpsKeepTheirOpener) {
  const Provider provider = Perplexity();
  EXPECT_EQ(
      NewWindow::kPopup,
      DecideNewWindow(provider, GURL("https://accounts.google.com/o/oauth2"),
                      WindowOpenDisposition::NEW_POPUP));
  // An empty pop-up the page fills in itself.
  EXPECT_EQ(
      NewWindow::kPopup,
      DecideNewWindow(provider, GURL(), WindowOpenDisposition::NEW_POPUP));
  EXPECT_EQ(NewWindow::kPopup,
            DecideNewWindow(provider, GURL("about:blank"),
                            WindowOpenDisposition::NEW_POPUP));
  // Any other new window is a tab.
  EXPECT_EQ(NewWindow::kTab,
            DecideNewWindow(provider, GURL("https://tin-tuc.test/"),
                            WindowOpenDisposition::NEW_POPUP));
  EXPECT_EQ(
      NewWindow::kTab,
      DecideNewWindow(provider, GURL("https://accounts.google.com/o/oauth2"),
                      WindowOpenDisposition::NEW_FOREGROUND_TAB));
}

}  // namespace
}  // namespace vietbrowser::ai_panel

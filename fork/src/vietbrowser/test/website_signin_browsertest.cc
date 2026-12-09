// Signing in to Google on a website leaves the browser signed out (task 3.3).
//
// A local HTTPS test server stands in for Google's accounts site and API host
// (--gaia-url, --google-apis-url, --lso-url), so nothing reaches the network.
// Its sign-in page answers like Google's: it sets a session cookie and sends
// the X-Chrome-ID-Consistency-Response header, which in Chromium makes the
// browser exchange the sign-in for a browser token and offer browser sign-in
// and sync. The positive control allows browser sign-in and sees that
// exchange start.

#include <atomic>
#include <memory>
#include <string>

#include "base/functional/bind.h"
#include "base/run_loop.h"
#include "base/task/single_thread_task_runner.h"
#include "base/test/run_until.h"
#include "base/test/scoped_run_loop_timeout.h"
#include "base/time/time.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/signin/identity_manager_factory.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "components/signin/public/base/signin_pref_names.h"
#include "components/signin/public/identity_manager/identity_manager.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "google_apis/gaia/gaia_switches.h"
#include "net/http/http_status_code.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"

namespace vietbrowser {
namespace {

constexpr char kSignInPath[] = "/ServiceLogin";
constexpr char kTokenExchangePath[] = "/oauth2/v4/token";
constexpr char kListAccountsPath[] = "/ListAccounts";
constexpr base::TimeDelta kQuietPeriod = base::Seconds(5);

class WebsiteSignInTest : public InProcessBrowserTest {
 protected:
  WebsiteSignInTest() : https_server_(net::EmbeddedTestServer::TYPE_HTTPS) {
    https_server_.RegisterRequestHandler(base::BindRepeating(
        &WebsiteSignInTest::HandleRequest, base::Unretained(this)));
    CHECK(https_server_.InitializeAndListen());
  }

  void SetUpCommandLine(base::CommandLine* command_line) override {
    InProcessBrowserTest::SetUpCommandLine(command_line);
    const std::string base_url = https_server_.base_url().spec();
    command_line->AppendSwitchASCII(switches::kGaiaUrl, base_url);
    command_line->AppendSwitchASCII(switches::kGoogleApisUrl, base_url);
    command_line->AppendSwitchASCII(switches::kLsoUrl, base_url);
  }

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    https_server_.StartAcceptingConnections();
  }

  // Signs in on the stand-in for Google's accounts site, as a user would.
  void SignInOnTheWebsite() {
    ASSERT_TRUE(ui_test_utils::NavigateToURL(
        browser(), https_server_.GetURL(kSignInPath)));
    ASSERT_TRUE(sign_in_page_served_);
  }

  int CountAfterQuietPeriod(const std::atomic<int>& counter) {
    base::RunLoop run_loop;
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, run_loop.QuitClosure(), kQuietPeriod);
    run_loop.Run();
    return counter;
  }

  signin::IdentityManager* identity_manager() {
    return IdentityManagerFactory::GetForProfile(browser()->GetProfile());
  }

  net::EmbeddedTestServer https_server_;
  std::atomic<bool> sign_in_page_served_{false};
  std::atomic<int> token_exchanges_{0};
  std::atomic<int> list_accounts_{0};

 private:
  std::unique_ptr<net::test_server::HttpResponse> HandleRequest(
      const net::test_server::HttpRequest& request) {
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    if (request.relative_url.starts_with(kSignInPath)) {
      sign_in_page_served_ = true;
      response->set_content_type("text/html");
      response->set_content("<!doctype html><title>Signed in</title>Signed in");
      response->AddCustomHeader("Set-Cookie",
                                "SID=synthetic-session; Secure; Path=/");
      response->AddCustomHeader(
          "X-Chrome-ID-Consistency-Response",
          "action=SIGNIN,authuser=0,id=1234567890,"
          "email=synthetic.user@example.test,"
          "authorization_code=synthetic_code");
      return response;
    }
    if (request.relative_url.starts_with(kTokenExchangePath)) {
      ++token_exchanges_;
    } else if (request.relative_url.starts_with(kListAccountsPath)) {
      ++list_accounts_;
    }
    response->set_code(net::HTTP_SERVICE_UNAVAILABLE);
    return response;
  }
};

// covers: background-connections/no-google-private-apis#signing-in-to-google-on-a-website
IN_PROC_BROWSER_TEST_F(WebsiteSignInTest, BrowserStaysSignedOut) {
  ASSERT_FALSE(
      browser()->GetProfile()->GetPrefs()->GetBoolean(prefs::kSigninAllowed));
  SignInOnTheWebsite();

  // The website signs the user in as in any browser: its cookie is kept.
  EXPECT_NE(
      content::GetCookies(browser()->GetProfile(), https_server_.base_url())
          .find("SID=synthetic-session"),
      std::string::npos);

  // The browser does not take the sign-in for itself: no token exchange, so
  // no browser account, no sign-in or sync offer, no link to the profile.
  EXPECT_EQ(CountAfterQuietPeriod(token_exchanges_), 0);
  EXPECT_EQ(list_accounts_, 0);
  EXPECT_FALSE(identity_manager()->HasPrimaryAccount(signin::ConsentLevel::kSignin));
  EXPECT_TRUE(identity_manager()->GetAccountsWithRefreshTokens().empty());
}

// Positive control: with browser sign-in allowed at start-up (as in
// Chromium), the same website sign-in makes the browser start the exchange.
IN_PROC_BROWSER_TEST_F(WebsiteSignInTest, PRE_BrowserTakesTheSignInWhenAllowed) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(
      prefs::kSigninAllowedOnNextStartup, true);
}

IN_PROC_BROWSER_TEST_F(WebsiteSignInTest, BrowserTakesTheSignInWhenAllowed) {
  ASSERT_TRUE(
      browser()->GetProfile()->GetPrefs()->GetBoolean(prefs::kSigninAllowed));
  SignInOnTheWebsite();
  base::test::ScopedRunLoopTimeout timeout(FROM_HERE, base::Seconds(15));
  EXPECT_TRUE(base::test::RunUntil([&] { return token_exchanges_ > 0; }))
      << "no token exchange with browser sign-in allowed";
}

}  // namespace
}  // namespace vietbrowser

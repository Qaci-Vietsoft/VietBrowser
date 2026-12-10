// Background requests to Google that VietBrowser turns off (task 3.8):
// Autofill's form queries, the accounts check (ListAccounts), the AI Mode
// eligibility check, the new-tab page's suggestion prefetch and preconnecting
// to the search engine. Each was seen in the traffic test (task 3.5).
//
// Requests to the Google hosts are counted and failed by a URL loader
// interceptor, so none reaches the network. Each test has a positive control
// that turns the Chromium behaviour back on and sees the request, so a test
// that sees no request is not passing only because nothing would ever send
// one.

#include <atomic>
#include <memory>
#include <string>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/run_loop.h"
#include "base/task/single_thread_task_runner.h"
#include "base/test/run_until.h"
#include "base/test/scoped_run_loop_timeout.h"
#include "base/test/scoped_feature_list.h"
#include "base/time/time.h"
#include "chrome/browser/autocomplete/aim_eligibility_service_factory.h"
#include "chrome/browser/navigation_predictor/search_engine_preconnector.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/signin/identity_manager_factory.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/omnibox/browser/aim_eligibility_service.h"
#include "components/omnibox/browser/aim_eligibility_service_features.h"
#include "components/prefs/pref_service.h"
#include "components/signin/public/base/signin_pref_names.h"
#include "components/signin/public/identity_manager/accounts_in_cookie_jar_info.h"
#include "components/signin/public/identity_manager/identity_manager.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/url_loader_interceptor.h"
#include "google_apis/api_key_cache.h"
#include "google_apis/default_api_keys.h"
#include "google_apis/google_api_keys.h"
#include "net/base/net_errors.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "vietbrowser/browser/services/google_services.h"
#include "vietbrowser/common/new_tab_page.h"

namespace vietbrowser {
namespace {

// A test Google API key, standing in for a build that has one.
namespace test_api_key {
#undef GOOGLE_API_KEY
#define GOOGLE_API_KEY "vietbrowser-test-api-key"
#include "google_apis/default_api_keys-inc.cc"
#undef GOOGLE_API_KEY
}  // namespace test_api_key

// How long a test waits for a request that must not come. Every request
// below starts within a second of its trigger in the positive controls.
constexpr base::TimeDelta kQuietPeriod = base::Seconds(5);

// Counts requests to `host` whose path starts with `path`, and fails them.
// Requests to every Google host are failed, so nothing reaches the network.
class RequestCounter {
 public:
  RequestCounter(std::string host, std::string path)
      : host_(std::move(host)), path_(std::move(path)) {
    interceptor_ = std::make_unique<content::URLLoaderInterceptor>(
        base::BindRepeating(&RequestCounter::Intercept, base::Unretained(this)));
  }

  int count() const { return count_; }

  // True once a request is seen, false after `timeout` without one.
  bool WaitForRequest(base::TimeDelta timeout = base::Seconds(15)) {
    base::test::ScopedRunLoopTimeout scoped_timeout(FROM_HERE, timeout);
    return base::test::RunUntil([&] { return count_ > 0; });
  }

  // Lets the browser run for the quiet period, then returns the count.
  int CountAfterQuietPeriod() {
    base::RunLoop run_loop;
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, run_loop.QuitClosure(), kQuietPeriod);
    run_loop.Run();
    return count_;
  }

 private:
  bool Intercept(content::URLLoaderInterceptor::RequestParams* params) {
    const GURL& url = params->url_request.url;
    if (!url.DomainIs("google.com") && !url.DomainIs("googleapis.com")) {
      return false;
    }
    if (url.host() == host_ && url.path().starts_with(path_)) {
      ++count_;
    }
    params->client->OnComplete(
        network::URLLoaderCompletionStatus(net::ERR_CONNECTION_REFUSED));
    return true;
  }

  const std::string host_;
  const std::string path_;
  std::atomic<int> count_{0};
  std::unique_ptr<content::URLLoaderInterceptor> interceptor_;
};

// The interceptor is created before the browser starts, so requests sent at
// start-up are counted too.
class BackgroundRequestTest : public InProcessBrowserTest {
 protected:
  BackgroundRequestTest(std::string host, std::string path)
      : host_(std::move(host)), path_(std::move(path)) {}

  void SetUpInProcessBrowserTestFixture() override {
    InProcessBrowserTest::SetUpInProcessBrowserTestFixture();
    counter_ = std::make_unique<RequestCounter>(host_, path_);
  }

  void TearDownOnMainThread() override {
    counter_.reset();
    InProcessBrowserTest::TearDownOnMainThread();
  }

  RequestCounter& counter() { return *counter_; }

 private:
  const std::string host_;
  const std::string path_;
  std::unique_ptr<RequestCounter> counter_;
};

// --- Autofill form queries (content-autofill.googleapis.com) ---------------

class AutofillQueryTest : public BackgroundRequestTest {
 protected:
  AutofillQueryTest()
      : BackgroundRequestTest("content-autofill.googleapis.com", "/") {}

  void LoadFormPage() {
    ASSERT_TRUE(embedded_test_server()->Start());
    ASSERT_TRUE(ui_test_utils::NavigateToURL(
        browser(),
        embedded_test_server()->GetURL("/password/password_form.html")));
  }
};

// A build with a key keeps Chromium's behaviour. The key is set before the
// browser starts, as in a real build.
class AutofillQueryWithApiKeyTest : public AutofillQueryTest {
 private:
  google_apis::ApiKeyCache api_key_cache_{
      test_api_key::GetDefaultApiKeysFromDefinedValues()};
  base::ScopedClosureRunner scoped_api_key_{
      google_apis::SetScopedApiKeyCacheForTesting(&api_key_cache_)};
};

// covers: background-connections/no-google-private-apis#build-without-google-api-keys
IN_PROC_BROWSER_TEST_F(AutofillQueryTest, FormPageSendsNoQuery) {
  ASSERT_FALSE(google_apis::HasAPIKeyConfigured());
  LoadFormPage();
  EXPECT_EQ(counter().CountAfterQuietPeriod(), 0);
}

// Positive control for FormPageSendsNoQuery.
IN_PROC_BROWSER_TEST_F(AutofillQueryWithApiKeyTest, FormPageSendsQuery) {
  ASSERT_TRUE(google_apis::HasAPIKeyConfigured());
  LoadFormPage();
  EXPECT_TRUE(counter().WaitForRequest())
      << "no Autofill query with a key configured";
}

// --- Accounts check (accounts.google.com/ListAccounts) ---------------------

class ListAccountsTest : public BackgroundRequestTest {
 protected:
  ListAccountsTest()
      : BackgroundRequestTest("accounts.google.com", "/ListAccounts") {}

  signin::IdentityManager* identity_manager() {
    return IdentityManagerFactory::GetForProfile(browser()->GetProfile());
  }
};

// covers: background-connections/no-google-private-apis#signing-in-to-google-on-a-website
IN_PROC_BROWSER_TEST_F(ListAccountsTest, NoRequestWithoutBrowserSignIn) {
  ASSERT_FALSE(browser()->GetProfile()->GetPrefs()->GetBoolean(
      prefs::kSigninAllowed));
  // The new-tab page, and here a direct read, ask for the accounts that are
  // signed in on the web.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL(chrome::kChromeUINewTabURL)));
  EXPECT_FALSE(identity_manager()->GetAccountsInCookieJar().AreAccountsFresh());
  EXPECT_EQ(counter().CountAfterQuietPeriod(), 0);
  EXPECT_TRUE(identity_manager()
                  ->GetAccountsInCookieJar()
                  .GetPotentiallyInvalidSignedInAccounts()
                  .empty());
}

// Positive control: with browser sign-in allowed, Chromium asks.
IN_PROC_BROWSER_TEST_F(ListAccountsTest, RequestWithBrowserSignInAllowed) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(prefs::kSigninAllowed, true);
  identity_manager()->GetAccountsInCookieJar();
  EXPECT_TRUE(counter().WaitForRequest())
      << "no ListAccounts request with sign-in allowed";
}

// --- AI Mode eligibility (www.google.com/async/folae) ----------------------

class AiModeEligibilityTest : public BackgroundRequestTest {
 protected:
  AiModeEligibilityTest()
      : BackgroundRequestTest("www.google.com", "/async/folae") {}

  AimEligibilityService* service() {
    return AimEligibilityServiceFactory::GetForProfile(browser()->GetProfile());
  }
};

class AiModeOnTest : public AiModeEligibilityTest {
 private:
  base::test::ScopedFeatureList features_{omnibox::kAimEnabled};
};

// covers: background-connections/listed-background-connections#first-run-and-idle
IN_PROC_BROWSER_TEST_F(AiModeEligibilityTest, NoEligibilityRequest) {
  EXPECT_FALSE(base::FeatureList::IsEnabled(omnibox::kAimEnabled));
  ASSERT_TRUE(service());
  service()->FetchEligibility(AimEligibilityService::RequestSource::kStartup);
  EXPECT_EQ(counter().CountAfterQuietPeriod(), 0);
}

// Positive control: with AI Mode on, Chromium asks.
IN_PROC_BROWSER_TEST_F(AiModeOnTest, EligibilityRequest) {
  ASSERT_TRUE(service());
  service()->FetchEligibility(AimEligibilityService::RequestSource::kStartup);
  EXPECT_TRUE(counter().WaitForRequest())
      << "no AI Mode eligibility request with AI Mode on";
}

// --- New-tab suggestion prefetch (www.google.com/complete/search) ----------

// The prefetch runs on Chromium's new-tab page, which VietBrowser's own page
// replaces (change add-new-tab-page). Both tests run on Chromium's page, so
// that the positive control sees the prefetch and the test checks the switch
// where the prefetch would run. NewTabPageTest checks that VietBrowser's page
// makes no request.
class SuggestionPrefetchTest : public BackgroundRequestTest {
 protected:
  SuggestionPrefetchTest()
      : BackgroundRequestTest("www.google.com", "/complete/search") {
    new_tab_page_.InitAndDisableFeature(kVietBrowserNewTabPage);
  }

 private:
  base::test::ScopedFeatureList new_tab_page_;
};

class SuggestionPrefetchOnTest : public SuggestionPrefetchTest {
 private:
  base::test::ScopedFeatureList features_{kVietBrowserZeroSuggestPrefetch};
};

// covers: background-connections/listed-background-connections#first-run-and-idle
IN_PROC_BROWSER_TEST_F(SuggestionPrefetchTest, NewTabPageFetchesNothing) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL(chrome::kChromeUINewTabURL)));
  EXPECT_EQ(counter().CountAfterQuietPeriod(), 0);
}

// Positive control: with the prefetch on, opening a new-tab page fetches.
IN_PROC_BROWSER_TEST_F(SuggestionPrefetchOnTest, NewTabPageFetches) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL(chrome::kChromeUINewTabURL)));
  EXPECT_TRUE(counter().WaitForRequest())
      << "no suggestion prefetch with the prefetch on";
}

// --- Preconnecting to the search engine ------------------------------------
// A preconnect opens a socket without a request, which the interceptor cannot
// see; the traffic test checks the connections. This checks the default.

class SearchPreconnectTest : public InProcessBrowserTest {};

class SearchPreconnectOnTest : public SearchPreconnectTest {
 private:
  base::test::ScopedFeatureList features_{features::kPreconnectToSearch};
};

// covers: background-connections/listed-background-connections#first-run-and-idle
IN_PROC_BROWSER_TEST_F(SearchPreconnectTest, SearchPreconnectIsOff) {
  EXPECT_FALSE(base::FeatureList::IsEnabled(features::kPreconnectToSearch));
}

// Control: the switch still works.
IN_PROC_BROWSER_TEST_F(SearchPreconnectOnTest, SearchPreconnectCanBeOn) {
  EXPECT_TRUE(base::FeatureList::IsEnabled(features::kPreconnectToSearch));
}

}  // namespace
}  // namespace vietbrowser

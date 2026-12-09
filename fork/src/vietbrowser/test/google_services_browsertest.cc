// Browser tests for the Google services boundary (task 3.1, design D4).
//
// VietBrowser builds have no Google API keys or OAuth client IDs. Each test
// checks that one Google service is off and that its entry point is hidden or
// unavailable, never shown as working.
//
// covers: background-connections/no-google-private-apis#build-without-google-api-keys

#include <algorithm>
#include <string>
#include <vector>

#include "base/command_line.h"
#include "base/synchronization/lock.h"
#include "base/test/run_until.h"
#include "base/test/scoped_feature_list.h"
#include "base/threading/thread_restrictions.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/infobars/infobar_features.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/renderer_context_menu/render_view_context_menu.h"
#include "chrome/browser/safe_browsing/safe_browsing_service.h"
#include "chrome/browser/search/search.h"
#include "chrome/browser/signin/signin_promo_util.h"
#include "chrome/browser/sync/sync_service_factory.h"
#include "chrome/browser/translate/chrome_translate_client.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/startup/google_api_keys_infobar_delegate.h"
#include "chrome/browser/ui/startup/infobar_utils.h"
#include "chrome/browser/ui/startup/startup_types.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/chrome_switches.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/installer/util/google_update_settings.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/infobars/content/content_infobar_manager.h"
#include "components/infobars/core/infobar.h"
#include "components/infobars/core/infobar_delegate.h"
#include "components/metrics_services_manager/metrics_services_manager.h"
#include "components/prefs/pref_service.h"
#include "components/safe_browsing/core/common/safe_browsing_prefs.h"
#include "components/signin/public/base/signin_pref_names.h"
#include "components/spellcheck/browser/pref_names.h"
#include "components/sync/service/sync_service.h"
#include "components/translate/core/browser/language_state.h"
#include "components/translate/core/browser/translate_manager.h"
#include "components/translate/core/browser/translate_pref_names.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/url_loader_interceptor.h"
#include "google_apis/google_api_keys.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "ui/menus/simple_menu_model.h"
#include "vietbrowser/browser/services/google_services.h"

namespace vietbrowser {
namespace {

using GoogleServicesTest = InProcessBrowserTest;

IN_PROC_BROWSER_TEST_F(GoogleServicesTest, BuildHasNoGoogleKeys) {
  EXPECT_FALSE(google_apis::HasAPIKeyConfigured());
  EXPECT_FALSE(google_apis::HasOAuthClientConfigured());
}

IN_PROC_BROWSER_TEST_F(GoogleServicesTest, BrowserSignInIsOff) {
  Profile* profile = browser()->GetProfile();
  // Chromium refuses browser sign-in without an OAuth client (test suites
  // ignore that, so it is not checked here), and VietBrowser's default turns
  // it off at startup regardless.
  EXPECT_FALSE(profile->GetPrefs()->GetBoolean(prefs::kSigninAllowedOnNextStartup));
  EXPECT_FALSE(profile->GetPrefs()->GetBoolean(prefs::kSigninAllowed));
  // The profile menu and the sign-in promos offer no sign-in.
  EXPECT_FALSE(signin::CanOfferSignInForPromos(*profile));
}

IN_PROC_BROWSER_TEST_F(GoogleServicesTest, SyncIsOff) {
  syncer::SyncService* sync = SyncServiceFactory::GetForProfile(browser()->GetProfile());
  if (sync) {
    EXPECT_FALSE(sync->IsSyncFeatureEnabled());
    EXPECT_FALSE(sync->CanSyncFeatureStart());
  }
}

std::unique_ptr<net::test_server::HttpResponse> FrenchPage(
    const net::test_server::HttpRequest& request) {
  auto response = std::make_unique<net::test_server::BasicHttpResponse>();
  response->set_content_type("text/html; charset=utf-8");
  response->set_content(
      "<!doctype html><html lang=\"fr\"><head><meta charset=\"utf-8\">"
      "<title>Bonjour</title></head><body><p>Ceci est une page écrite en "
      "français. Elle parle du temps qu'il fait à Paris, des musées de la "
      "ville et des promenades le long de la Seine.</p></body></html>");
  return response;
}

// Also covers the first part of
// background-connections/unavailable-services-shown-as-unavailable#translation-without-a-provider
// (the settings part is UnavailableServicesTest.LanguagesPage).
IN_PROC_BROWSER_TEST_F(GoogleServicesTest, TranslationIsNotOffered) {
  EXPECT_FALSE(browser()->GetProfile()->GetPrefs()->GetBoolean(
      translate::prefs::kOfferTranslateEnabled));

  embedded_test_server()->RegisterRequestHandler(base::BindRepeating(&FrenchPage));
  ASSERT_TRUE(embedded_test_server()->Start());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), embedded_test_server()->GetURL("/fr")));
  content::WebContents* web_contents = browser()->tab_strip_model()->GetActiveWebContents();
  ChromeTranslateClient* client = ChromeTranslateClient::FromWebContents(web_contents);
  // The page's language is known, so translation is not held back by that.
  ASSERT_TRUE(base::test::RunUntil([&] {
    return client->GetLanguageState().source_language() == "fr";
  }));
  // Neither offered nor available from the menu.
  EXPECT_FALSE(client->GetTranslateManager()->CanManuallyTranslate());
}

IN_PROC_BROWSER_TEST_F(GoogleServicesTest, SafeBrowsingIsOff) {
  EXPECT_FALSE(safe_browsing::IsSafeBrowsingEnabled(*browser()->GetProfile()->GetPrefs()));
  // With no profile using it, the service does not download Google's lists.
  EXPECT_TRUE(base::test::RunUntil([] {
    return !g_browser_process->safe_browsing_service()->enabled_by_prefs();
  }));
}

IN_PROC_BROWSER_TEST_F(GoogleServicesTest, EnhancedSpellCheckIsNotOffered) {
  EXPECT_FALSE(browser()->GetProfile()->GetPrefs()->GetBoolean(
      spellcheck::prefs::kSpellCheckUseSpellingService));
  // The context menu's "Use enhanced spell check" item, which would turn on
  // the Google spelling service, is not added.
  ui::SimpleMenuModel menu(nullptr);
  RenderViewContextMenu::AddSpellCheckServiceItem(&menu, /*is_checked=*/false);
  EXPECT_EQ(0u, menu.GetItemCount());
}

// covers: background-connections/no-usage-statistics-or-crash-reports-without-consent#fresh-install
// (with the traffic test's renderer-crash scenario, which sees no reporting
// host). Builds that are not Chrome-branded cannot turn usage statistics on
// at all (ChromeMetricsServiceAccessor), so there is no positive control.
IN_PROC_BROWSER_TEST_F(GoogleServicesTest, UsageStatisticsAndCrashReportsAreOff) {
  EXPECT_FALSE(g_browser_process->GetMetricsServicesManager()->IsMetricsReportingEnabled());
  base::ScopedAllowBlockingForTesting allow_blocking;
  EXPECT_FALSE(GoogleUpdateSettings::GetCollectStatsConsent());
}

// The startup bar "Google API keys are missing" is not shown. Browser tests
// normally hide startup bars (--test-type), so this calls the startup code
// with a command line without it, on Chromium's classic info bar path.
class MissingKeysInfoBarTest : public InProcessBrowserTest {
 public:
  MissingKeysInfoBarTest() {
    features_.InitAndDisableFeature(infobars::kCentralizedInfoBarFramework);
  }

 private:
  base::test::ScopedFeatureList features_;
};

IN_PROC_BROWSER_TEST_F(MissingKeysInfoBarTest, NotShownAtStartup) {
  content::WebContents* web_contents = browser()->tab_strip_model()->GetActiveWebContents();
  auto* manager = infobars::ContentInfoBarManager::FromWebContents(web_contents);
  auto missing_keys_bars = [manager] {
    return std::ranges::count_if(manager->infobars(), [](const auto& bar) {
      return bar->delegate()->GetIdentifier() ==
             infobars::InfoBarDelegate::GOOGLE_API_KEYS_INFOBAR_DELEGATE;
    });
  };

  base::CommandLine startup(base::CommandLine::NO_PROGRAM);
  startup.AppendSwitch(switches::kNoFirstRun);
  AddInfoBarsIfNecessary(browser(), browser()->GetProfile(), startup,
                         chrome::startup::IsFirstRun::kNo, /*is_web_app=*/false,
                         /*is_post_crash_launch=*/false, /*was_restarted=*/false);
  EXPECT_EQ(0, missing_keys_bars());

  // The count above does see the bar when it is there.
  GoogleApiKeysInfoBarDelegate::Create(manager);
  EXPECT_EQ(1, missing_keys_bars());
}

// The new-tab page with Google as the default search engine. Requests to
// www.google.com/async/ (the Google bar, the doodle) are answered locally
// with 404 and recorded; nothing leaves the machine.
class NewTabPageGoogleContentTest : public InProcessBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    interceptor_ = std::make_unique<content::URLLoaderInterceptor>(base::BindRepeating(
        &NewTabPageGoogleContentTest::Intercept, base::Unretained(this)));
  }

  void TearDownOnMainThread() override {
    interceptor_.reset();
    InProcessBrowserTest::TearDownOnMainThread();
  }

  bool Intercept(content::URLLoaderInterceptor::RequestParams* params) {
    const GURL& url = params->url_request.url;
    if (url.host() != "www.google.com" || !url.path().starts_with("/async/")) {
      return false;
    }
    {
      base::AutoLock lock(lock_);
      requests_.push_back(std::string(url.path()));
    }
    content::URLLoaderInterceptor::WriteResponse("HTTP/1.1 404 Not Found\n\n", "",
                                                 params->client.get());
    return true;
  }

  std::vector<std::string> GoogleRequests() {
    base::AutoLock lock(lock_);
    return requests_;
  }

  content::WebContents* OpenNewTabPage() {
    EXPECT_TRUE(search::DefaultSearchProviderIsGoogle(browser()->GetProfile()));
    EXPECT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(chrome::kChromeUINewTabPageURL)));
    content::WebContents* web_contents = browser()->tab_strip_model()->GetActiveWebContents();
    // Wait until the page has rendered its lazy parts (where the Google bar
    // would be) and the logo has its answer to "is there a doodle?" (asked
    // before any doodle download would start).
    EXPECT_EQ(true, content::EvalJs(web_contents, R"(
        new Promise(resolve => {
          const check = () => {
            const app = document.querySelector('ntp-app');
            const logo = app && app.shadowRoot &&
                app.shadowRoot.querySelector('ntp-logo');
            if (app && app.lazyRender_ && logo && logo.loaded_) {
              resolve(true);
            } else {
              setTimeout(check, 50);
            }
          };
          check();
        }))"));
    return web_contents;
  }

  base::test::ScopedFeatureList features_;

 private:
  std::unique_ptr<content::URLLoaderInterceptor> interceptor_;
  base::Lock lock_;
  std::vector<std::string> requests_ GUARDED_BY(lock_);
};

IN_PROC_BROWSER_TEST_F(NewTabPageGoogleContentTest, FetchesNothingFromGoogle) {
  content::WebContents* web_contents = OpenNewTabPage();
  EXPECT_EQ(false, content::EvalJs(web_contents,
                                   "!!document.querySelector('ntp-app').shadowRoot"
                                   ".querySelector('#oneGoogleBar')"));
  EXPECT_THAT(GoogleRequests(), testing::IsEmpty());
}

// The check above can fail: with the doodle turned back on, its download is
// seen.
class NewTabPageDoodleOnTest : public NewTabPageGoogleContentTest {
 public:
  NewTabPageDoodleOnTest() { features_.InitAndEnableFeature(kVietBrowserNtpDoodle); }
};

IN_PROC_BROWSER_TEST_F(NewTabPageDoodleOnTest, DoodleDownloadIsSeen) {
  OpenNewTabPage();
  EXPECT_TRUE(base::test::RunUntil([&] {
    std::vector<std::string> requests = GoogleRequests();
    return std::ranges::find(requests, "/async/ddljson") != requests.end();
  }));
}

}  // namespace
}  // namespace vietbrowser

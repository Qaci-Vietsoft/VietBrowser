// Browser tests for the "unavailable" states in settings (tasks 3.2 and 3.7,
// design D4).
//
// VietBrowser builds have no phishing-protection provider, translation
// service or browser sign-in. Where settings would offer these features, they
// show a short "unavailable in this version" row instead of a control that
// appears to turn them on. Each page is also checked with the services made
// available for the test (ScopedGoogleServicesAvailableForTesting): Chromium's
// usual controls come back, so the checks can fail.

#include <atomic>
#include <memory>
#include <string>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/run_loop.h"
#include "base/task/single_thread_task_runner.h"
#include "base/test/run_until.h"
#include "base/time/time.h"
#include "build/branding_buildflags.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/passwords/manage_passwords_ui_controller.h"
#include "chrome/browser/ui/safety_hub/safe_browsing_result.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/grit/branded_strings.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/autofill/core/common/save_password_progress_logger.h"
#include "components/password_manager/core/browser/leak_detection/leak_detection_check.h"
#include "components/password_manager/core/common/password_manager_ui.h"
#include "components/prefs/pref_service.h"
#include "components/safe_browsing/core/common/safe_browsing_prefs.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/test_navigation_observer.h"
#include "content/public/test/url_loader_interceptor.h"
#include "google_apis/api_key_cache.h"
#include "google_apis/default_api_keys.h"
#include "google_apis/google_api_keys.h"
#include "net/base/net_errors.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "ui/base/l10n/l10n_util.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/services/google_services.h"

namespace vietbrowser {
namespace {

// A test Google API key, standing in for a build that has one.
namespace test_api_key {
#undef GOOGLE_API_KEY
#define GOOGLE_API_KEY "vietbrowser-test-api-key"
#include "google_apis/default_api_keys-inc.cc"
#undef GOOGLE_API_KEY
}  // namespace test_api_key

using testing::HasSubstr;
using testing::Not;

// Finds an element by CSS selector anywhere in the page, inside shadow roots
// too, waiting up to 10 s for it to exist (and, with `visible`, to be shown).
constexpr char kHelpers[] = R"(
  function deepFind(root, selector) {
    const found = root.querySelector(selector);
    if (found) {
      return found;
    }
    for (const element of root.querySelectorAll('*')) {
      if (element.shadowRoot) {
        const inner = deepFind(element.shadowRoot, selector);
        if (inner) {
          return inner;
        }
      }
    }
    return null;
  }
  async function waitFor(selector, visible) {
    const deadline = performance.now() + 10000;
    while (performance.now() < deadline) {
      const element = deepFind(document, selector);
      if (element && (!visible || element.checkVisibility())) {
        return element;
      }
      await new Promise(resolve => setTimeout(resolve, 50));
    }
    return null;
  }
  function isVisible(selector) {
    const element = deepFind(document, selector);
    return !!element && element.checkVisibility();
  }
)";

class UnavailableServicesTest : public InProcessBrowserTest {
 protected:
  // Opens chrome://settings/<page> and waits until `ready_selector` is shown.
  content::WebContents* OpenSettings(const std::string& page,
                                     const std::string& ready_selector) {
    EXPECT_TRUE(ui_test_utils::NavigateToURL(
        browser(), GURL("chrome://settings/" + page)));
    content::WebContents* web_contents =
        browser()->tab_strip_model()->GetActiveWebContents();
    EXPECT_EQ(true, Js(web_contents, "(async () => !!(await waitFor('" +
                                         ready_selector + "', true)))()"))
        << ready_selector << " is not shown on chrome://settings/" << page;
    return web_contents;
  }

  static content::EvalJsResult Js(content::WebContents* web_contents,
                                  const std::string& script) {
    return content::EvalJs(web_contents, std::string(kHelpers) + script);
  }

  static std::string Text(content::WebContents* web_contents,
                          const std::string& selector) {
    return Js(web_contents,
              "(deepFind(document, '" + selector + "') || {}).innerText || ''")
        .ExtractString();
  }

  // The headers of the Safety check page's tips (the items of its
  // user-education module, which it renders in its own shadow root).
  static std::string TipHeaders(content::WebContents* web_contents) {
    EXPECT_EQ(true, Js(web_contents,
                       "(async () => !!(await waitFor('#userEducationModule', "
                       "true)))()"));
    return Js(web_contents,
              "(deepFind(document, '#userEducationModule').sites || [])"
              ".map(item => item.origin).join('\\n')")
        .ExtractString();
  }

  static bool Visible(content::WebContents* web_contents,
                      const std::string& selector) {
    return Js(web_contents, "isVisible('" + selector + "')").ExtractBool();
  }
};

// The same pages with the services made available for the test.
class ServicesAvailableTest : public UnavailableServicesTest {
 private:
  ScopedGoogleServicesAvailableForTesting available_;
};

// covers: background-connections/unavailable-services-shown-as-unavailable#phishing-protection-without-a-provider
IN_PROC_BROWSER_TEST_F(UnavailableServicesTest, SecurityPage) {
  ASSERT_FALSE(IsPhishingProtectionAvailable());
  content::WebContents* web_contents = OpenSettings(
      "security", "#vietbrowserPhishingProtectionUnavailable");
  const std::string text =
      Text(web_contents, "#vietbrowserPhishingProtectionUnavailable");
  EXPECT_THAT(text, HasSubstr(l10n_util::GetStringUTF8(
                        IDS_VIETBROWSER_PHISHING_PROTECTION_UNAVAILABLE)));
  EXPECT_THAT(text, HasSubstr(l10n_util::GetStringUTF8(
                        IDS_VIETBROWSER_PHISHING_PROTECTION_UNAVAILABLE_REASON)));
  // No choice that appears to turn the protection on.
  EXPECT_FALSE(Visible(web_contents, "#safeBrowsingRadioGroup"));
  EXPECT_FALSE(Visible(web_contents, "#safeBrowsingEnhanced"));
  EXPECT_FALSE(Visible(web_contents, "#safeBrowsingStandard"));
  EXPECT_FALSE(safe_browsing::IsSafeBrowsingEnabled(
      *browser()->GetProfile()->GetPrefs()));
}

IN_PROC_BROWSER_TEST_F(ServicesAvailableTest, SecurityPage) {
  content::WebContents* web_contents =
      OpenSettings("security", "#safeBrowsingStandard");
  EXPECT_TRUE(Visible(web_contents, "#safeBrowsingRadioGroup"));
  EXPECT_FALSE(
      Visible(web_contents, "#vietbrowserPhishingProtectionUnavailable"));
}

// covers: background-connections/unavailable-services-shown-as-unavailable#phishing-protection-without-a-provider
IN_PROC_BROWSER_TEST_F(UnavailableServicesTest, SafetyCheckPage) {
  content::WebContents* web_contents =
      OpenSettings("safetyCheck", "#safeBrowsing");
  EXPECT_EQ(l10n_util::GetStringUTF8(
                IDS_VIETBROWSER_SAFETY_HUB_PHISHING_PROTECTION_HEADER),
            Js(web_contents, "deepFind(document, '#safeBrowsing').data.header"));
  // No tip that says the browser warns about unsafe sites; the other tips
  // stay.
  const std::string tips = TipHeaders(web_contents);
  EXPECT_THAT(tips, HasSubstr(l10n_util::GetStringUTF8(
                        IDS_SETTINGS_SAFETY_HUB_USER_EDU_INCOGNITO_HEADER)));
  EXPECT_THAT(tips, Not(HasSubstr(l10n_util::GetStringUTF8(
                        IDS_SETTINGS_SAFETY_HUB_USER_EDU_SAFE_BROWSING_HEADER))));
  // No menu reminder to turn the protection on.
  EXPECT_FALSE(SafetyHubSafeBrowsingResult(SafeBrowsingState::kDisabledByUser)
                   .IsTriggerForMenuNotification());
}

IN_PROC_BROWSER_TEST_F(ServicesAvailableTest, SafetyCheckPage) {
  content::WebContents* web_contents =
      OpenSettings("safetyCheck", "#safeBrowsing");
  EXPECT_EQ(l10n_util::GetStringUTF8(IDS_SETTINGS_SAFETY_HUB_SB_OFF_HEADER),
            Js(web_contents, "deepFind(document, '#safeBrowsing').data.header"));
  EXPECT_THAT(TipHeaders(web_contents),
              HasSubstr(l10n_util::GetStringUTF8(
                  IDS_SETTINGS_SAFETY_HUB_USER_EDU_SAFE_BROWSING_HEADER)));
  EXPECT_TRUE(SafetyHubSafeBrowsingResult(SafeBrowsingState::kDisabledByUser)
                  .IsTriggerForMenuNotification());
}

// covers: background-connections/unavailable-services-shown-as-unavailable#translation-without-a-provider
// (the settings part; GoogleServicesTest.TranslationIsNotOffered checks that
// a page in another language is not offered for translation)
IN_PROC_BROWSER_TEST_F(UnavailableServicesTest, LanguagesPage) {
  ASSERT_FALSE(IsTranslationAvailable());
  content::WebContents* web_contents =
      OpenSettings("languages", "#vietbrowserTranslationUnavailable");
  const std::string text =
      Text(web_contents, "#vietbrowserTranslationUnavailable");
  EXPECT_THAT(text, HasSubstr(l10n_util::GetStringUTF8(
                        IDS_VIETBROWSER_TRANSLATION_UNAVAILABLE)));
  EXPECT_THAT(text, HasSubstr(l10n_util::GetStringUTF8(
                        IDS_VIETBROWSER_TRANSLATION_UNAVAILABLE_REASON)));
  EXPECT_FALSE(Visible(web_contents, "#offerTranslateOtherLanguages"));
  // No language is labelled as the one pages are translated into.
  EXPECT_FALSE(Visible(web_contents, ".list-item.target .target-info"));
}

IN_PROC_BROWSER_TEST_F(ServicesAvailableTest, LanguagesPage) {
  content::WebContents* web_contents =
      OpenSettings("languages", "#offerTranslateOtherLanguages");
  EXPECT_FALSE(Visible(web_contents, "#vietbrowserTranslationUnavailable"));
  EXPECT_TRUE(Visible(web_contents, ".list-item.target .target-info"));
}

// The task 3.2 sync state; the spec names sync among the unavailable services.
// covers: background-connections/unavailable-services-shown-as-unavailable
IN_PROC_BROWSER_TEST_F(UnavailableServicesTest, PeoplePage) {
  ASSERT_FALSE(IsSyncAvailable());
  content::WebContents* web_contents =
      OpenSettings("people", "#vietbrowserSyncUnavailable");
  const std::string text = Text(web_contents, "#vietbrowserSyncUnavailable");
  EXPECT_THAT(text, HasSubstr(l10n_util::GetStringUTF8(
                        IDS_VIETBROWSER_SYNC_UNAVAILABLE)));
  EXPECT_THAT(text, HasSubstr(l10n_util::GetStringUTF8(
                        IDS_VIETBROWSER_SYNC_UNAVAILABLE_REASON)));
}

IN_PROC_BROWSER_TEST_F(ServicesAvailableTest, PeoplePage) {
  content::WebContents* web_contents =
      OpenSettings("people", "#importDataDialogTrigger");
  EXPECT_EQ(false, Js(web_contents,
                      "!!deepFind(document, '#vietbrowserSyncUnavailable')"));
}

// Password breach warnings (task 3.7). Without an API key, Chromium's leak
// check would still send each submitted password's check to Google, with a
// placeholder key that cannot work; patch 0012 makes it send nothing.
constexpr char kLeakCheckHost[] = "passwordsleakcheck-pa.googleapis.com";

class PasswordLeakCheckTest : public UnavailableServicesTest {
 protected:
  void SetUpOnMainThread() override {
    UnavailableServicesTest::SetUpOnMainThread();
    ASSERT_TRUE(embedded_test_server()->Start());
    // Every leak-check request is counted and failed here, so none can reach
    // the network; all other requests go on as usual.
    interceptor_ = std::make_unique<content::URLLoaderInterceptor>(
        base::BindRepeating(
            [](std::atomic<int>* count,
               content::URLLoaderInterceptor::RequestParams* params) {
              if (params->url_request.url.host() != kLeakCheckHost) {
                return false;
              }
              ++*count;
              params->client->OnComplete(network::URLLoaderCompletionStatus(
                  net::ERR_CONNECTION_REFUSED));
              return true;
            },
            &leak_check_requests_));
  }

  void TearDownOnMainThread() override {
    interceptor_.reset();
    UnavailableServicesTest::TearDownOnMainThread();
  }

  // Submits synthetic credentials on a local login page and returns once the
  // browser offers to save them. Chromium starts the leak check just before
  // it shows that offer.
  void SubmitSyntheticCredentials() {
    const GURL form_url =
        embedded_test_server()->GetURL("/password/password_form.html");
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), form_url));
    content::WebContents* web_contents =
        browser()->tab_strip_model()->GetActiveWebContents();
    // The leak check is allowed for this page: the setting is on and no
    // policy blocks the site. So only the service decides whether it runs.
    ASSERT_TRUE(password_manager::LeakDetectionCheck::CanStartLeakCheck(
        *browser()->GetProfile()->GetPrefs(), form_url, nullptr));
    content::TestNavigationObserver submitted(web_contents, 1);
    ASSERT_TRUE(content::ExecJs(
        web_contents,
        "document.getElementById('username_field').value = "
        "    'synthetic.user@example.test';"
        "document.getElementById('password_field').value = "
        "    'Synthetic-Password-4821';"
        "document.getElementById('input_submit_button').click();"));
    submitted.Wait();
    ManagePasswordsUIController* passwords =
        ManagePasswordsUIController::FromWebContents(web_contents);
    ASSERT_TRUE(base::test::RunUntil([&] {
      return passwords->GetState() ==
             password_manager::ui::PENDING_PASSWORD_STATE;
    })) << "the browser did not offer to save the submitted password";
  }

  std::atomic<int> leak_check_requests_{0};

 private:
  std::unique_ptr<content::URLLoaderInterceptor> interceptor_;
};

// The same, in a browser that has a Google API key: Chromium's behavior.
class PasswordLeakCheckWithApiKeyTest : public PasswordLeakCheckTest {
 private:
  google_apis::ApiKeyCache api_key_cache_{
      test_api_key::GetDefaultApiKeysFromDefinedValues()};
  base::ScopedClosureRunner scoped_api_key_{
      google_apis::SetScopedApiKeyCacheForTesting(&api_key_cache_)};
};

// covers: background-connections/unavailable-services-shown-as-unavailable#password-breach-warnings-without-a-provider
IN_PROC_BROWSER_TEST_F(PasswordLeakCheckTest, SecurityPage) {
  ASSERT_FALSE(IsPasswordLeakDetectionAvailable());
  content::WebContents* web_contents = OpenSettings(
      "security", "#vietbrowserPasswordLeakDetectionUnavailable");
  const std::string text =
      Text(web_contents, "#vietbrowserPasswordLeakDetectionUnavailable");
  EXPECT_THAT(text, HasSubstr(l10n_util::GetStringUTF8(
                        IDS_VIETBROWSER_PASSWORD_LEAK_DETECTION_UNAVAILABLE)));
  EXPECT_THAT(text,
              HasSubstr(l10n_util::GetStringUTF8(
                  IDS_VIETBROWSER_PASSWORD_LEAK_DETECTION_UNAVAILABLE_REASON)));
  // No switch that appears to turn the warnings on.
  EXPECT_FALSE(Visible(web_contents, "#passwordsLeakToggle"));
}

IN_PROC_BROWSER_TEST_F(PasswordLeakCheckWithApiKeyTest, SecurityPage) {
  ASSERT_TRUE(IsPasswordLeakDetectionAvailable());
  content::WebContents* web_contents =
      OpenSettings("security", "#passwordsLeakToggle");
  EXPECT_FALSE(
      Visible(web_contents, "#vietbrowserPasswordLeakDetectionUnavailable"));
}

// covers: background-connections/unavailable-services-shown-as-unavailable#password-breach-warnings-without-a-provider
IN_PROC_BROWSER_TEST_F(PasswordLeakCheckTest, SubmittedPasswordIsNotChecked) {
  ASSERT_FALSE(google_apis::HasAPIKeyConfigured());
  SubmitSyntheticCredentials();
  // The control below sees the request by the time of the save offer (about
  // 1 ms after it in a measured run); wait well past that.
  base::RunLoop run_loop;
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, run_loop.QuitClosure(), base::Seconds(5));
  run_loop.Run();
  EXPECT_EQ(0, leak_check_requests_.load());
}

IN_PROC_BROWSER_TEST_F(PasswordLeakCheckWithApiKeyTest,
                       SubmittedPasswordIsChecked) {
  ASSERT_TRUE(google_apis::HasAPIKeyConfigured());
  const base::TimeTicks start = base::TimeTicks::Now();
  SubmitSyntheticCredentials();
  const base::TimeTicks offered = base::TimeTicks::Now();
  ASSERT_TRUE(base::test::RunUntil([&] { return leak_check_requests_ > 0; }))
      << "no leak-check request with an API key configured";
  LOG(INFO) << "leak-check request seen "
            << (base::TimeTicks::Now() - offered).InMillisecondsF()
            << " ms after the save offer ("
            << (offered - start).InMillisecondsF()
            << " ms from navigation to the offer)";
  EXPECT_EQ(1, leak_check_requests_.load());
}

}  // namespace
}  // namespace vietbrowser

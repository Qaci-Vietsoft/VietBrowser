// Phishing protection and password breach warnings through VietBrowser's
// security server (add-scam-and-login-protection, tasks 4.1, 4.3 and 6.1,
// design D2 and D4).
//
// An embedded test server stands in for the security server, configured with
// the development-build switches --vietbrowser-safe-browsing-url and
// --vietbrowser-breach-check-url. These tests verify the browser side only,
// against a test server; the real server is tasks 5.x. Requests to Google's
// hosts are counted and failed, so none reaches the network.

#include <algorithm>
#include <atomic>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/i18n/time_formatting.h"
#include "base/run_loop.h"
#include "base/scoped_observation.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/lock.h"
#include "base/task/single_thread_task_runner.h"
#include "base/test/run_until.h"
#include "base/test/scoped_feature_list.h"
#include "base/test/scoped_run_loop_timeout.h"
#include "base/test/test_future.h"
#include "base/time/time.h"
#include "base/timer/elapsed_timer.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/extensions/api/passwords_private/passwords_private_delegate.h"
#include "chrome/browser/extensions/api/passwords_private/passwords_private_delegate_factory.h"
#include "chrome/browser/password_manager/factories/bulk_leak_check_service_factory.h"
#include "chrome/browser/password_manager/factories/profile_password_store_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/safe_browsing/client_side_detection_service_factory.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/extensions/api/passwords_private.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/password_manager/core/browser/leak_detection/bulk_leak_check.h"
#include "components/password_manager/core/browser/leak_detection/bulk_leak_check_service_interface.h"
#include "components/password_manager/core/browser/password_form.h"
#include "components/password_manager/core/browser/password_store/password_form_converters.h"
#include "components/password_manager/core/browser/password_store/password_store_interface.h"
#include "components/password_manager/core/browser/password_string.h"
#include "components/password_manager/core/browser/ui/saved_passwords_presenter.h"
#include "components/password_manager/core/common/password_manager_pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/safe_browsing/content/browser/client_side_detection_service.h"
#include "components/safe_browsing/core/common/safe_browsing_prefs.h"
#include "components/safe_browsing/core/common/safebrowsing_switches.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/test_navigation_observer.h"
#include "content/public/test/url_loader_interceptor.h"
#include "net/base/net_errors.h"
#include "net/http/http_status_code.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "ui/views/widget/any_widget_observer.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"
#include "vietbrowser/browser/safe_browsing/list_freshness.h"
#include "vietbrowser/browser/services/google_services.h"
#include "vietbrowser/common/security_services.h"
#include "vietbrowser/components/breach_check/breach_check.h"

namespace vietbrowser {
namespace {

using testing::HasSubstr;
using testing::Not;

// The synthetic password the test breach data contains, and one it does not.
constexpr char kBreachedPassword[] = "vietbrowser-test-breached-1";
constexpr char kBreachedPassword2[] = "vietbrowser-test-breached-2";
constexpr char kCleanPassword[] = "vietbrowser-test-clean-7Gq2";
constexpr char kUsername[] = "nguyen.van.test";
constexpr std::pair<const char*, const char*> kSavedLogins[] = {
    {"https://bank-a.test/", kBreachedPassword},
    {"https://shop-b.test/", kBreachedPassword2},
    {"https://mail-c.test/", "vietbrowser-test-clean-c-81Qz"},
    {"https://news-d.test/", "vietbrowser-test-clean-d-92Wx"},
    {"https://game-e.test/", "vietbrowser-test-clean-e-03Rv"},
};
// How long the "unavailable" breach server takes to answer.
constexpr base::TimeDelta kUnavailableDelay = base::Seconds(4);

// How long a test waits for a request that must not come. The first list
// update starts 10 to 20 s after start-up with --sb-fast-initial-lists-update.
constexpr base::TimeDelta kQuietPeriod = base::Seconds(30);

// Finds an element by CSS selector anywhere in the page, inside shadow roots
// too, waiting up to 10 s for it to be shown.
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
  async function waitFor(selector) {
    const deadline = performance.now() + 10000;
    while (performance.now() < deadline) {
      const element = deepFind(document, selector);
      if (element && element.checkVisibility()) {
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

// What the test security server received.
class ServerLog {
 public:
  void Record(const net::test_server::HttpRequest& request) {
    base::AutoLock lock(lock_);
    paths_.push_back(request.relative_url);
    std::string all = request.relative_url + "\n" + request.all_headers + "\n" +
                      request.content;
    everything_ += all;
  }
  int Count(std::string_view path_prefix) {
    base::AutoLock lock(lock_);
    int count = 0;
    for (const std::string& path : paths_) {
      if (base::StartsWith(path, path_prefix)) {
        ++count;
      }
    }
    return count;
  }
  std::vector<std::string> Paths(std::string_view path_prefix) {
    base::AutoLock lock(lock_);
    std::vector<std::string> result;
    for (const std::string& path : paths_) {
      if (base::StartsWith(path, path_prefix)) {
        result.push_back(path);
      }
    }
    return result;
  }
  std::string Everything() {
    base::AutoLock lock(lock_);
    return everything_;
  }

 private:
  base::Lock lock_;
  std::vector<std::string> paths_;
  std::string everything_;
};

// Answers the security server's endpoints with minimal valid answers: an
// empty v4 list update, and for the breach check a padded range answer that
// lists kBreachedPassword's and kBreachedPassword2's hashes when their prefix
// is asked. While `breach_unavailable` is set, the breach check gets a slow
// "503 Service Unavailable" instead; while `lists_unavailable` is set, so do
// the v4 endpoints, at once.
std::unique_ptr<net::test_server::HttpResponse> HandleSecurityRequest(
    const std::atomic<bool>* breach_unavailable,
    const std::atomic<bool>* lists_unavailable,
    const net::test_server::HttpRequest& request) {
  const std::string path(request.GetURL().path());
  if (base::StartsWith(path, "/v4/") && lists_unavailable->load()) {
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    response->set_code(net::HTTP_SERVICE_UNAVAILABLE);
    return response;
  }
  if (base::StartsWith(path, "/v4/")) {
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    response->set_content_type("application/x-protobuf");
    response->set_content("");  // An empty FetchThreatListUpdatesResponse.
    return response;
  }
  if (base::StartsWith(path, "/breach/range/") && breach_unavailable->load()) {
    auto response = std::make_unique<net::test_server::DelayedHttpResponse>(
        kUnavailableDelay);
    response->set_code(net::HTTP_SERVICE_UNAVAILABLE);
    return response;
  }
  if (base::StartsWith(path, "/breach/range/")) {
    const std::string prefix =
        path.substr(std::string("/breach/range/").size());
    std::string answer;
    for (const char* password : {kBreachedPassword, kBreachedPassword2}) {
      const std::string breached =
          PasswordSha1Hex(base::UTF8ToUTF16(std::string(password)));
      if (prefix == breached.substr(0, kBreachCheckPrefixLength)) {
        answer += breached.substr(kBreachCheckPrefixLength) + ":3\r\n";
      }
    }
    for (int i = 0; i < 800; ++i) {
      answer += base::StringPrintf("%035X:0\r\n", i);
    }
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    response->set_content_type("text/plain");
    response->set_content(answer);
    return response;
  }
  return nullptr;
}

// Counts requests to Google's hosts and fails them.
class GoogleRequestCounter {
 public:
  GoogleRequestCounter()
      : interceptor_(base::BindRepeating(&GoogleRequestCounter::Intercept,
                                         base::Unretained(this))) {}

  std::vector<std::string> urls() {
    base::AutoLock lock(lock_);
    return urls_;
  }

 private:
  bool Intercept(content::URLLoaderInterceptor::RequestParams* params) {
    const GURL& url = params->url_request.url;
    if (!url.DomainIs("google.com") && !url.DomainIs("googleapis.com") &&
        !url.DomainIs("gstatic.com") && !url.DomainIs("fastly-edge.com")) {
      return false;
    }
    {
      base::AutoLock lock(lock_);
      urls_.push_back(url.spec());
    }
    params->client->OnComplete(
        network::URLLoaderCompletionStatus(net::ERR_CONNECTION_REFUSED));
    return true;
  }

  base::Lock lock_;
  std::vector<std::string> urls_;
  content::URLLoaderInterceptor interceptor_;
};

// What the check of saved passwords reports for each password, before the
// settings store it: tells a failure of the check from one of the settings.
class BulkCheckResults
    : public password_manager::BulkLeakCheckServiceInterface::Observer {
 public:
  explicit BulkCheckResults(
      password_manager::BulkLeakCheckServiceInterface* service) {
    observation_.Observe(service);
  }

  void OnStateChanged(
      password_manager::BulkLeakCheckServiceInterface::State state) override {}
  void OnCredentialDone(const password_manager::LeakCheckCredential& credential,
                        password_manager::IsLeaked is_leaked) override {
    ++checked_;
    if (is_leaked) {
      breached_.push_back(base::UTF16ToUTF8(credential.password()));
    }
  }

  size_t checked() const { return checked_; }
  const std::vector<std::string>& breached() const { return breached_; }

 private:
  size_t checked_ = 0;
  std::vector<std::string> breached_;
  base::ScopedObservation<
      password_manager::BulkLeakCheckServiceInterface,
      password_manager::BulkLeakCheckServiceInterface::Observer>
      observation_{this};
};

class SecurityServerTest : public InProcessBrowserTest {
 public:
  // Requests the test security server received, by endpoint.
  int ListUpdates() { return server_log_.Count("/v4/threatListUpdates:fetch"); }
  int BreachRequests() { return server_log_.Count("/breach/range/"); }

 protected:
  SecurityServerTest() = default;

  void SetUpInProcessBrowserTestFixture() override {
    InProcessBrowserTest::SetUpInProcessBrowserTestFixture();
    google_requests_ = std::make_unique<GoogleRequestCounter>();
  }

  void SetUpCommandLine(base::CommandLine* command_line) override {
    InProcessBrowserTest::SetUpCommandLine(command_line);
    ASSERT_TRUE(security_server_.InitializeAndListen());
    if (configure_safe_browsing_) {
      command_line->AppendSwitchASCII(switches::kSafeBrowsingUrl,
                                      security_server_.GetURL("/v4").spec());
    }
    if (configure_breach_check_) {
      command_line->AppendSwitchASCII(
          switches::kBreachCheckUrl, security_server_.GetURL("/breach").spec());
    }
    command_line->AppendSwitch(
        safe_browsing::switches::kSbFastInitialListsUpdate);
  }

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    security_server_.RegisterRequestMonitor(base::BindRepeating(
        &ServerLog::Record, base::Unretained(&server_log_)));
    security_server_.RegisterRequestHandler(base::BindRepeating(
        &HandleSecurityRequest, base::Unretained(&breach_unavailable_),
        base::Unretained(&lists_unavailable_)));
    security_server_.StartAcceptingConnections();
  }

  void TearDownOnMainThread() override {
    settings_.reset();
    google_requests_.reset();
    InProcessBrowserTest::TearDownOnMainThread();
  }

  PrefService* prefs() { return browser()->GetProfile()->GetPrefs(); }

  content::WebContents* web_contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }

  // True once `count()` is above 0, false after `timeout`.
  bool WaitFor(base::RepeatingCallback<int()> count,
               base::TimeDelta timeout = base::Seconds(60)) {
    base::test::ScopedRunLoopTimeout scoped_timeout(FROM_HERE, timeout);
    return base::test::RunUntil([&] { return count.Run() > 0; });
  }

  void RunFor(base::TimeDelta period) {
    base::RunLoop run_loop;
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, run_loop.QuitClosure(), period);
    run_loop.Run();
  }

  content::EvalJsResult Js(const std::string& script) {
    return content::EvalJs(web_contents(), std::string(kHelpers) + script);
  }

  void OpenSecuritySettings(const std::string& ready_selector) {
    ASSERT_TRUE(ui_test_utils::NavigateToURL(
        browser(), GURL("chrome://settings/security")));
    ASSERT_EQ(true,
              Js("(async () => !!(await waitFor('" + ready_selector + "')))()"))
        << ready_selector << " is not shown";
  }

  bool Visible(const std::string& selector) {
    return Js("isVisible('" + selector + "')").ExtractBool();
  }

  // Fills in and submits the login form of a page on the embedded test
  // server, and waits for the page that follows.
  void SubmitLogin(const std::string& username, const std::string& password) {
    ASSERT_TRUE(embedded_test_server()->Start());
    ASSERT_TRUE(ui_test_utils::NavigateToURL(
        browser(),
        embedded_test_server()->GetURL("/password/password_form.html")));
    content::TestNavigationObserver observer(web_contents());
    ASSERT_TRUE(content::ExecJs(
        web_contents(),
        "document.getElementById('username_field').value = '" + username +
            "';"
            "document.getElementById('password_field').value = '" +
            password +
            "';"
            "document.getElementById('input_submit_button').click();"));
    observer.Wait();
  }

  // Five saved passwords on five sites; the first two are in the test breach
  // data.
  void SaveFivePasswords() {
    scoped_refptr<password_manager::PasswordStoreInterface> store =
        ProfilePasswordStoreFactory::GetForProfile(
            browser()->GetProfile(), ServiceAccessType::IMPLICIT_ACCESS);
    for (const auto& [site, password] : kSavedLogins) {
      password_manager::PasswordForm form;
      form.url = GURL(site);
      form.signon_realm = site;
      form.username_value = base::UTF8ToUTF16(std::string(kUsername));
      form.password_value = password_manager::PasswordString(
          base::UTF8ToUTF16(std::string(password)));
      store->AddLogin(password_manager::FromPasswordForm(form));
    }
  }

  // The password settings, kept open for the rest of the test the way an open
  // settings page keeps them: the profile holds them only weakly, and settings
  // opened again start without the saved passwords loaded.
  scoped_refptr<extensions::PasswordsPrivateDelegate> PasswordSettings() {
    if (!settings_) {
      settings_ =
          extensions::PasswordsPrivateDelegateFactory::GetForBrowserContext(
              browser()->GetProfile(), /*create=*/true);
    }
    return settings_;
  }

  // Runs the check of saved passwords the way the password settings page
  // does (chrome.passwordsPrivate.startPasswordCheck), and returns the state
  // the settings show when it ends.
  extensions::api::passwords_private::PasswordCheckState RunSettingsCheck() {
    scoped_refptr<extensions::PasswordsPrivateDelegate> settings =
        PasswordSettings();
    base::test::ScopedRunLoopTimeout timeout(FROM_HERE, base::Seconds(60));
    EXPECT_TRUE(base::test::RunUntil([&] {
      return settings->GetSavedPasswordsPresenter()
                 ->GetSavedCredentials()
                 .size() == std::size(kSavedLogins);
    })) << "the settings do not see the saved passwords";
    base::test::TestFuture<password_manager::BulkLeakCheckService::State>
        started;
    settings->StartPasswordCheck(started.GetCallback());
    EXPECT_TRUE(started.Wait());
    EXPECT_TRUE(base::test::RunUntil([&] {
      return settings->GetPasswordCheckStatus().state !=
             extensions::api::passwords_private::PasswordCheckState::kRunning;
    }));
    return settings->GetPasswordCheckStatus().state;
  }

  // The sites the settings report as having a password found in the breach
  // data. The page's list of insecure passwords has no sites
  // (affiliated_domains is filled only on request): each is named by the site
  // of its "change password" button.
  std::vector<std::string> SitesWithBreachedPasswords() {
    std::vector<std::string> sites;
    for (const auto& entry : PasswordSettings()->GetInsecureCredentials()) {
      if (entry.compromised_info &&
          std::ranges::find(
              entry.compromised_info->compromise_types,
              extensions::api::passwords_private::CompromiseType::kLeaked) !=
              entry.compromised_info->compromise_types.end()) {
        sites.push_back(
            entry.change_password_url
                ? GURL(*entry.change_password_url).GetWithEmptyPath().spec()
                : "(no site)");
      }
    }
    return sites;
  }

  bool configure_safe_browsing_ = true;
  bool configure_breach_check_ = true;
  std::atomic<bool> breach_unavailable_{false};
  std::atomic<bool> lists_unavailable_{false};
  scoped_refptr<extensions::PasswordsPrivateDelegate> settings_;
  net::EmbeddedTestServer security_server_;
  ServerLog server_log_;
  std::unique_ptr<GoogleRequestCounter> google_requests_;
};

// --- Phishing protection (task 4.1) ----------------------------------------

// covers: phishing-protection/protection-on-by-default-when-a-provider-is-configured#fresh-profile
IN_PROC_BROWSER_TEST_F(SecurityServerTest, ProtectionOnInAFreshProfile) {
  ASSERT_TRUE(IsPhishingProtectionAvailable());
  EXPECT_TRUE(safe_browsing::IsSafeBrowsingEnabled(*prefs()));
  EXPECT_FALSE(safe_browsing::IsEnhancedProtectionEnabled(*prefs()));
  OpenSecuritySettings("#safeBrowsingStandard");
  EXPECT_EQ(true, Js("deepFind(document, '#safeBrowsingStandard').checked"));
  EXPECT_FALSE(Visible("#vietbrowserPhishingProtectionUnavailable"));
  // Enhanced protection sends visited addresses to Google: never offered.
  EXPECT_FALSE(Visible("#safeBrowsingEnhanced"));
  // "No protection" is there to turn it off.
  EXPECT_TRUE(Visible("#safeBrowsingDisabled"));
}

// The lists come from the configured server, and nothing goes to Google.
// Also the positive control for ProtectionTurnedOff.
// covers: phishing-protection/checks-reveal-no-visited-address#browsing-pages-on-no-list
IN_PROC_BROWSER_TEST_F(SecurityServerTest, ListsFromTheConfiguredServer) {
  ASSERT_TRUE(WaitFor(base::BindRepeating(&SecurityServerTest::ListUpdates,
                                          base::Unretained(this))))
      << "no list update reached the configured server";
  ASSERT_TRUE(embedded_test_server()->Start());
  for (int i = 0; i < 5; ++i) {
    ASSERT_TRUE(ui_test_utils::NavigateToURL(
        browser(), embedded_test_server()->GetURL("/title1.html?page=" +
                                                  base::NumberToString(i))));
  }
  RunFor(base::Seconds(5));
  // Pages on no list cause no lookup; the requests carry no address.
  EXPECT_EQ(server_log_.Count("/v4/fullHashes:find"), 0);
  EXPECT_THAT(server_log_.Everything(), Not(HasSubstr("title1.html")));
  EXPECT_THAT(
      server_log_.Everything(),
      Not(HasSubstr("127.0.0.1:" +
                    base::NumberToString(embedded_test_server()->port()))));
  EXPECT_THAT(google_requests_->urls(), testing::IsEmpty());
  // No Google API key, nor Chromium's placeholder for one, goes to
  // VietBrowser's server (patch 0018).
  EXPECT_THAT(server_log_.Everything(), Not(HasSubstr("&key=")));
}

// covers: phishing-protection/protection-on-by-default-when-a-provider-is-configured#turned-off
IN_PROC_BROWSER_TEST_F(SecurityServerTest, ProtectionTurnedOff) {
  // Before the first update, which comes 10 to 20 s after start-up.
  prefs()->SetBoolean(prefs::kSafeBrowsingEnabled, false);
  RunFor(kQuietPeriod);
  EXPECT_EQ(ListUpdates(), 0);
  EXPECT_EQ(server_log_.Count("/v4/"), 0);
}

// Safe Browsing's pings to Google stay off (design D2): client-side phishing
// detection is not running.
IN_PROC_BROWSER_TEST_F(SecurityServerTest, NoClientSidePhishingDetection) {
  safe_browsing::ClientSideDetectionService* service =
      safe_browsing::ClientSideDetectionServiceFactory::GetForProfile(
          browser()->GetProfile());
  ASSERT_TRUE(service);
  EXPECT_FALSE(service->IsEnabled());
  EXPECT_FALSE(
      prefs()->GetBoolean(prefs::kSafeBrowsingExtendedReportingOptInAllowed));
}

// --- Lists kept current (task 4.3) -------------------------------------------

PrefService* local_state() {
  return g_browser_process->local_state();
}

base::Time LastListUpdate() {
  return local_state()->GetTime(kPhishingListsLastUpdatedPref);
}

// The browser's record of its list updates, which the security settings use.
// covers: phishing-protection/lists-kept-current#regular-update
IN_PROC_BROWSER_TEST_F(SecurityServerTest, ListUpdateRecorded) {
  const base::Time start = base::Time::Now();
  EXPECT_TRUE(LastListUpdate().is_null());
  ASSERT_TRUE(WaitFor(base::BindRepeating(&SecurityServerTest::ListUpdates,
                                          base::Unretained(this))))
      << "no list update reached the configured server";
  base::test::ScopedRunLoopTimeout timeout(FROM_HERE, base::Seconds(30));
  ASSERT_TRUE(base::test::RunUntil([] { return !LastListUpdate().is_null(); }))
      << "the update was not recorded";
  EXPECT_GE(LastListUpdate(), start);
  EXPECT_LE(LastListUpdate(), base::Time::Now());
}

IN_PROC_BROWSER_TEST_F(SecurityServerTest, CurrentListsNotOutOfDate) {
  local_state()->SetTime(kPhishingListsLastUpdatedPref,
                         base::Time::Now() - base::Hours(23));
  OpenSecuritySettings("#safeBrowsingStandard");
  EXPECT_FALSE(Visible("#vietbrowserPhishingListsOutOfDate"));
}

class SecurityServerUnreachableTest : public SecurityServerTest {
 protected:
  SecurityServerUnreachableTest() { lists_unavailable_ = true; }
};

// The lists are 25 hours old and the server does not answer. The other half
// of the scenario, that the lists on the device are still used, needs lists:
// security_test.py checks it against the test list server.
// covers: phishing-protection/lists-kept-current#server-unreachable-for-a-day
IN_PROC_BROWSER_TEST_F(SecurityServerUnreachableTest, OutOfDateAfterADay) {
  const base::Time last_update = base::Time::Now() - base::Hours(25);
  local_state()->SetTime(kPhishingListsLastUpdatedPref, last_update);
  ASSERT_TRUE(WaitFor(base::BindRepeating(&SecurityServerTest::ListUpdates,
                                          base::Unretained(this))))
      << "no update was attempted";
  RunFor(base::Seconds(2));
  EXPECT_EQ(LastListUpdate(), last_update) << "a failed update was recorded";

  OpenSecuritySettings("#vietbrowserPhishingListsOutOfDate");
  const std::string text =
      Js("deepFind(document, '#vietbrowserPhishingListsOutOfDate').innerText")
          .ExtractString();
  EXPECT_THAT(text, HasSubstr("Phishing protection is out of date"));
  EXPECT_THAT(text, HasSubstr(base::UTF16ToUTF8(
                        base::TimeFormatShortDateAndTime(last_update))));

  // With protection turned off there is nothing to be out of date.
  prefs()->SetBoolean(prefs::kSafeBrowsingEnabled, false);
  EXPECT_EQ(true, Js(R"((async () => {
    const deadline = performance.now() + 10000;
    while (performance.now() < deadline) {
      if (!isVisible('#vietbrowserPhishingListsOutOfDate')) {
        return true;
      }
      await new Promise(resolve => setTimeout(resolve, 50));
    }
    return false;
  })())"));
}

class SecurityServerWithGooglePingsTest : public SecurityServerTest {
 private:
  base::test::ScopedFeatureList features_{kVietBrowserGoogleSafeBrowsingPings};
};

// Positive control for NoClientSidePhishingDetection.
IN_PROC_BROWSER_TEST_F(SecurityServerWithGooglePingsTest,
                       ClientSidePhishingDetection) {
  safe_browsing::ClientSideDetectionService* service =
      safe_browsing::ClientSideDetectionServiceFactory::GetForProfile(
          browser()->GetProfile());
  ASSERT_TRUE(service);
  EXPECT_TRUE(service->IsEnabled());
}

// --- Password breach check (task 6.1) --------------------------------------

// covers: password-breach-check/warning-for-a-breached-password#submitted-password-found-in-the-breach-data
// covers: password-breach-check/only-a-hash-prefix-leaves-the-device#traffic-during-a-check
IN_PROC_BROWSER_TEST_F(SecurityServerTest, BreachedPasswordWarned) {
  ASSERT_TRUE(IsPasswordLeakDetectionAvailable());
  views::NamedWidgetShownWaiter dialog(views::test::AnyWidgetTestPasskey{},
                                       "CredentialLeakDialogView");
  SubmitLogin(kUsername, kBreachedPassword);
  ASSERT_TRUE(WaitFor(base::BindRepeating(&SecurityServerTest::BreachRequests,
                                          base::Unretained(this))));
  EXPECT_TRUE(dialog.WaitIfNeededAndGet());

  // One request, with only the first 5 characters of the hash.
  const std::string hash =
      PasswordSha1Hex(base::UTF8ToUTF16(std::string(kBreachedPassword)));
  EXPECT_THAT(server_log_.Paths("/breach/"),
              testing::ElementsAre("/breach/range/" + hash.substr(0, 5)));
  const std::string everything = server_log_.Everything();
  EXPECT_THAT(everything, HasSubstr("Add-Padding: true"));
  EXPECT_THAT(everything, Not(HasSubstr(hash.substr(5))));
  EXPECT_THAT(everything, Not(HasSubstr(kBreachedPassword)));
  EXPECT_THAT(everything, Not(HasSubstr(kUsername)));
  EXPECT_THAT(everything, Not(HasSubstr("password_form")));
  EXPECT_THAT(google_requests_->urls(), testing::IsEmpty());
}

// covers: password-breach-check/warning-for-a-breached-password#password-not-in-the-breach-data
IN_PROC_BROWSER_TEST_F(SecurityServerTest, CleanPasswordNotWarned) {
  bool dialog_shown = false;
  views::AnyWidgetObserver observer(views::test::AnyWidgetTestPasskey{});
  observer.set_shown_callback(base::BindRepeating(
      [](bool* shown, views::Widget* widget) {
        if (widget->GetName() == "CredentialLeakDialogView") {
          *shown = true;
        }
      },
      &dialog_shown));
  SubmitLogin(kUsername, kCleanPassword);
  ASSERT_TRUE(WaitFor(base::BindRepeating(&SecurityServerTest::BreachRequests,
                                          base::Unretained(this))));
  RunFor(base::Seconds(3));
  EXPECT_FALSE(dialog_shown);
}

// covers: password-breach-check/on-by-default-when-a-provider-is-configured#fresh-profile
IN_PROC_BROWSER_TEST_F(SecurityServerTest, BreachWarningsOnInAFreshProfile) {
  EXPECT_TRUE(prefs()->GetBoolean(
      password_manager::prefs::kPasswordLeakDetectionEnabled));
  OpenSecuritySettings("#passwordsLeakToggle");
  EXPECT_FALSE(Visible("#vietbrowserPasswordLeakDetectionUnavailable"));
  EXPECT_EQ(true, Js("deepFind(document, '#passwordsLeakToggle').checked"));
}

// covers: password-breach-check/on-by-default-when-a-provider-is-configured#turned-off
IN_PROC_BROWSER_TEST_F(SecurityServerTest, BreachWarningsTurnedOff) {
  prefs()->SetBoolean(password_manager::prefs::kPasswordLeakDetectionEnabled,
                      false);
  SubmitLogin(kUsername, kBreachedPassword);
  RunFor(base::Seconds(5));
  EXPECT_EQ(BreachRequests(), 0);
}

// The settings' check of saved passwords uses the same check (task 6.2).
// covers: password-breach-check/check-of-all-saved-passwords#saved-passwords-checked
IN_PROC_BROWSER_TEST_F(SecurityServerTest, SavedPasswordsChecked) {
  SaveFivePasswords();
  BulkCheckResults check(
      BulkLeakCheckServiceFactory::GetForProfile(browser()->GetProfile()));
  EXPECT_EQ(RunSettingsCheck(),
            extensions::api::passwords_private::PasswordCheckState::kIdle);
  EXPECT_EQ(check.checked(), std::size(kSavedLogins));
  EXPECT_THAT(check.breached(), testing::UnorderedElementsAre(
                                    kBreachedPassword, kBreachedPassword2));
  // The settings store each result in the password store, after the check
  // itself has ended; wait for the two results (fails on timeout).
  {
    base::test::ScopedRunLoopTimeout timeout(FROM_HERE, base::Seconds(30));
    EXPECT_TRUE(base::test::RunUntil(
        [&] { return SitesWithBreachedPasswords().size() >= 2; }));
  }
  EXPECT_THAT(SitesWithBreachedPasswords(),
              testing::UnorderedElementsAre("https://bank-a.test/",
                                            "https://shop-b.test/"));
  // One request per password's hash prefix, each with only the 5 characters.
  std::vector<std::string> expected;
  const std::string everything = server_log_.Everything();
  for (const auto& [site, password] : kSavedLogins) {
    const std::string hash =
        PasswordSha1Hex(base::UTF8ToUTF16(std::string(password)));
    expected.push_back("/breach/range/" + hash.substr(0, 5));
    EXPECT_THAT(everything, Not(HasSubstr(hash.substr(5))));
    EXPECT_THAT(everything, Not(HasSubstr(password)));
    EXPECT_THAT(everything, Not(HasSubstr(GURL(site).host())));
  }
  EXPECT_THAT(server_log_.Paths("/breach/"),
              testing::UnorderedElementsAreArray(expected));
  EXPECT_THAT(everything, Not(HasSubstr(kUsername)));
  EXPECT_THAT(google_requests_->urls(), testing::IsEmpty());
}

// The breach service answers slowly with an error: the page is not held up,
// no warning appears, and the check is tried at most twice (task 6.3).
// covers: password-breach-check/service-unreachable#offline-submission
IN_PROC_BROWSER_TEST_F(SecurityServerTest, OfflineSubmission) {
  breach_unavailable_ = true;
  bool dialog_shown = false;
  views::AnyWidgetObserver observer(views::test::AnyWidgetTestPasskey{});
  observer.set_shown_callback(base::BindRepeating(
      [](bool* shown, views::Widget* widget) {
        if (widget->GetName() == "CredentialLeakDialogView") {
          *shown = true;
        }
      },
      &dialog_shown));
  base::ElapsedTimer timer;
  SubmitLogin(kUsername, kBreachedPassword);
  // The form page loaded and submitted before the first (slow) answer could
  // have arrived.
  EXPECT_LT(timer.Elapsed(), kUnavailableDelay);
  ASSERT_TRUE(WaitFor(base::BindRepeating(&SecurityServerTest::BreachRequests,
                                          base::Unretained(this))));
  RunFor(3 * kUnavailableDelay);  // time for the answers and any retries
  EXPECT_GE(BreachRequests(), 1);
  EXPECT_LE(BreachRequests(), 2);
  EXPECT_FALSE(dialog_shown);
}

// The breach server is stopped: the settings say the check could not be
// completed, and no password is reported as safe (task 6.3).
// covers: password-breach-check/service-unreachable#offline-check-from-the-settings
IN_PROC_BROWSER_TEST_F(SecurityServerTest, OfflineCheckFromTheSettings) {
  SaveFivePasswords();
  ASSERT_TRUE(security_server_.ShutdownAndWaitUntilComplete());
  EXPECT_EQ(RunSettingsCheck(),
            extensions::api::passwords_private::PasswordCheckState::kOffline);
  RunFor(base::Seconds(2));  // results would be stored by now (see above)
  EXPECT_THAT(SitesWithBreachedPasswords(), testing::IsEmpty());
  // The page shows its offline error (checkupErrorOffline) for this state,
  // instead of "no compromised passwords", and the breach check records no
  // completed check. (The page's "checked ... ago" can still show the local
  // weak-password check, which needs no server.)
  EXPECT_EQ(prefs()->GetDouble(
                password_manager::prefs::kLastTimePasswordCheckCompleted),
            0.0);
}

// --- Neither service configured ---------------------------------------------

class SecurityServerNotConfiguredTest : public SecurityServerTest {
 protected:
  SecurityServerNotConfiguredTest() {
    configure_safe_browsing_ = false;
    configure_breach_check_ = false;
  }
};

IN_PROC_BROWSER_TEST_F(SecurityServerNotConfiguredTest, NothingSent) {
  EXPECT_FALSE(IsPhishingProtectionAvailable());
  EXPECT_FALSE(IsPasswordLeakDetectionAvailable());
  EXPECT_FALSE(safe_browsing::IsSafeBrowsingEnabled(*prefs()));
  SubmitLogin(kUsername, kBreachedPassword);
  RunFor(kQuietPeriod);
  EXPECT_EQ(server_log_.Count("/"), 0);
  EXPECT_THAT(google_requests_->urls(), testing::IsEmpty());
}

}  // namespace
}  // namespace vietbrowser

// Browser tests of HTTPS by default (add-scam-and-login-protection, task
// 2.4; spec security-feature-parity, "HTTPS by default"). The reviewed
// security feature list turns on HttpsFirstBalancedModeAutoEnable (design D6):
// these tests set no feature, preference or switch for it, so they test the
// browser as it ships. Made-up public names resolve to local test servers
// through host-resolver rules, and a mock certificate verifier accepts the
// HTTPS server for them.

#include <atomic>
#include <memory>
#include <string>
#include <string_view>

#include "base/base_switches.h"
#include "base/command_line.h"
#include "base/environment.h"
#include "base/feature_list.h"
#include "base/files/file_path.h"
#include "base/memory/scoped_refptr.h"
#include "base/path_service.h"
#include "base/strings/string_split.h"
#include "base/test/bind.h"
#include "base/test/run_until.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/interstitials/security_interstitial_page_test_utils.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ssl/ask_before_http_dialog_controller.h"
#include "chrome/browser/ssl/https_upgrades_interceptor.h"
#include "chrome/browser/ssl/https_upgrades_util.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/chrome_features.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/content_mock_cert_verifier.h"
#include "content/public/test/test_navigation_observer.h"
#include "content/public/test/url_loader_interceptor.h"
#include "net/base/net_errors.h"
#include "net/cert/cert_status_flags.h"
#include "net/cert/cert_verify_result.h"
#include "net/cert/x509_certificate.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/base/page_transition_types.h"
#include "ui/events/base_event_utils.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/gfx/geometry/point.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/interaction/element_tracker_views.h"
#include "ui/views/test/button_test_api.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_delegate.h"
#include "ui/views/window/dialog_delegate.h"
#include "url/gurl.h"

namespace vietbrowser {
namespace {

using chrome_browser_interstitials::IsShowingHttpsFirstModeInterstitial;

// A site that serves both HTTP and HTTPS, and one whose HTTPS fails (its
// certificate does not match), as for a site that serves only HTTP.
constexpr char kSiteWithHttps[] = "both.example.com";
constexpr char kHttpOnlySite[] = "http-only.example.com";

// Opens `url` as a link would: the browser leaves addresses that the user
// typed with "http://" alone in balanced mode.
[[nodiscard]] bool OpenAsLink(content::WebContents* contents,
                              const GURL& url,
                              const GURL& expected_commit_url) {
  content::TestNavigationObserver observer(contents, 1);
  content::NavigationController::LoadURLParams params(url);
  params.transition_type = ui::PAGE_TRANSITION_LINK;
  contents->GetController().LoadURLWithParams(params);
  observer.Wait();
  return observer.last_navigation_succeeded() &&
         contents->GetLastCommittedURL() == expected_commit_url;
}

// Whether a --enable-features or --disable-features switch of this process
// names `feature`. Entries can carry a "*" prefix, and a "<trial" or ":params"
// suffix.
bool NamedInFeatureSwitches(std::string_view feature) {
  const base::CommandLine& command_line =
      *base::CommandLine::ForCurrentProcess();
  for (const char* feature_switch :
       {switches::kEnableFeatures, switches::kDisableFeatures}) {
    const std::string value = command_line.GetSwitchValueASCII(feature_switch);
    for (std::string_view entry : base::SplitStringPiece(
             value, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      if (entry.starts_with('*')) {
        entry.remove_prefix(1);
      }
      entry = entry.substr(0, entry.find_first_of("<:"));
      if (entry == feature) {
        return true;
      }
    }
  }
  return false;
}

// Sets the interface language before the browser starts. On Linux Chromium
// takes it from the environment (see ui_languages_browsertest.cc).
class HttpsByDefaultTest : public InProcessBrowserTest {
 public:
  explicit HttpsByDefaultTest(const char* language = "en_US") {
    environment_->SetVar("LANGUAGE", language);
  }
  ~HttpsByDefaultTest() override { environment_->UnSetVar("LANGUAGE"); }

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
    host_resolver()->AddRule("*", "127.0.0.1");
    mock_cert_verifier_.mock_cert_verifier()->set_default_result(net::OK);
    scoped_refptr<net::X509Certificate> cert = https_server_.GetCertificate();
    net::CertVerifyResult result;
    result.verified_cert = cert;
    result.cert_status = net::CERT_STATUS_COMMON_NAME_INVALID;
    mock_cert_verifier_.mock_cert_verifier()->AddResultForCertAndHost(
        cert, kHttpOnlySite, result, net::ERR_CERT_COMMON_NAME_INVALID);

    base::FilePath test_data;
    ASSERT_TRUE(base::PathService::Get(chrome::DIR_TEST_DATA, &test_data));
    http_server_.ServeFilesFromDirectory(test_data);
    https_server_.ServeFilesFromDirectory(test_data);
    ASSERT_TRUE(http_server_.Start());
    ASSERT_TRUE(https_server_.Start());
    // The servers listen on test ports, not 80 and 443.
    HttpsUpgradesInterceptor::SetHttpsPortForTesting(https_server_.port());
    HttpsUpgradesInterceptor::SetHttpPortForTesting(http_server_.port());
  }

  void TearDownOnMainThread() override {
    HttpsUpgradesInterceptor::SetHttpsPortForTesting(0);
    HttpsUpgradesInterceptor::SetHttpPortForTesting(0);
  }

 protected:
  content::WebContents* contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }

  // Balanced mode is on because of the list, not because of this test: no
  // feature switch names it. (FeatureList's IsFeatureOverriddenFromCommandLine
  // cannot tell: it is true for every override without a field trial, the
  // list's own included.)
  void ExpectBalancedModeFromTheList() {
    EXPECT_TRUE(base::FeatureList::IsEnabled(
        features::kHttpsFirstBalancedModeAutoEnable));
    EXPECT_FALSE(NamedInFeatureSwitches(
        features::kHttpsFirstBalancedModeAutoEnable.name));
    EXPECT_TRUE(IsBalancedModeEnabled(browser()->GetProfile()->GetPrefs()));
  }

  net::EmbeddedTestServer http_server_{net::EmbeddedTestServer::TYPE_HTTP};
  net::EmbeddedTestServer https_server_{net::EmbeddedTestServer::TYPE_HTTPS};

 private:
  std::unique_ptr<base::Environment> environment_ = base::Environment::Create();
  content::ContentMockCertVerifier mock_cert_verifier_;
};

// covers: security-feature-parity/https-by-default#site-available-over-https
IN_PROC_BROWSER_TEST_F(HttpsByDefaultTest, SiteAvailableOverHttps) {
  ExpectBalancedModeFromTheList();
  const GURL http_url = http_server_.GetURL(kSiteWithHttps, "/simple.html");
  const GURL https_url = https_server_.GetURL(kSiteWithHttps, "/simple.html");
  EXPECT_TRUE(OpenAsLink(contents(), http_url, https_url));
  EXPECT_EQ(contents()->GetLastCommittedURL(), https_url);
  EXPECT_FALSE(IsShowingHttpsFirstModeInterstitial(contents()));
}

// The warning's title and its "continue" button, in the interface language.
struct WarningText {
  const char* language;  // LANGUAGE, as the environment gives it
  const char* locale;    // the browser's interface language
  const char16_t* title;
  const char16_t* continue_button;
};

class HttpsByDefaultWarningTest
    : public HttpsByDefaultTest,
      public testing::WithParamInterface<WarningText> {
 public:
  HttpsByDefaultWarningTest() : HttpsByDefaultTest(GetParam().language) {}
};

// covers: security-feature-parity/https-by-default#site-only-on-http
// In a new profile, a public address that serves only HTTP gets a warning
// before the page loads, in Vietnamese or English as the interface is; the
// user can continue. With Chromium's dialog form of the warning
// (HttpsFirstDialogUi, on in the list), the warning is a dialog over a blank
// page.
IN_PROC_BROWSER_TEST_P(HttpsByDefaultWarningTest, SiteOnlyOnHttp) {
  ASSERT_EQ(g_browser_process->GetApplicationLocale(), GetParam().locale);
  ExpectBalancedModeFromTheList();
  const GURL http_url = http_server_.GetURL(kHttpOnlySite, "/simple.html");

  EXPECT_FALSE(OpenAsLink(contents(), http_url, http_url));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return IsShowingHttpsFirstModeInterstitial(contents()); }));
  // The page has not loaded: what committed is the blank error page.
  EXPECT_EQ(contents()->GetController().GetLastCommittedEntry()->GetPageType(),
            content::PAGE_TYPE_ERROR);

  // The dialog is a widget of its own, in its own element context.
  views::LabelButton* continue_button = nullptr;
  ASSERT_TRUE(base::test::RunUntil([&] {
    views::ElementTrackerViews::ViewList buttons =
        views::ElementTrackerViews::GetInstance()
            ->GetAllMatchingViewsInAnyContext(
                AskBeforeHttpDialogController::kContinueButtonId,
                /*require_visible=*/true);
    if (buttons.size() != 1) {
      return false;
    }
    continue_button = views::AsViewClass<views::LabelButton>(buttons[0]);
    return continue_button != nullptr;
  }));
  EXPECT_EQ(continue_button->GetText(), GetParam().continue_button);
  EXPECT_EQ(continue_button->GetWidget()->widget_delegate()->GetWindowTitle(),
            GetParam().title);

  // The user presses "continue" and the HTTP page loads. A dialog ignores
  // clicks for a moment after it appears (views' input protection), which a
  // test click would fall into.
  continue_button->GetWidget()
      ->widget_delegate()
      ->AsDialogDelegate()
      ->ResetViewShownTimeStampForTesting();
  content::TestNavigationObserver observer(contents(), 1);
  views::test::ButtonTestApi(continue_button)
      .NotifyClick(ui::MouseEvent(ui::EventType::kMousePressed, gfx::Point(),
                                  gfx::Point(), ui::EventTimeForNow(),
                                  ui::EF_LEFT_MOUSE_BUTTON,
                                  ui::EF_LEFT_MOUSE_BUTTON));
  observer.Wait();
  EXPECT_TRUE(observer.last_navigation_succeeded());
  EXPECT_EQ(contents()->GetLastCommittedURL(), http_url);
  EXPECT_EQ(contents()->GetController().GetLastCommittedEntry()->GetPageType(),
            content::PAGE_TYPE_NORMAL);
  EXPECT_FALSE(IsShowingHttpsFirstModeInterstitial(contents()));
}

INSTANTIATE_TEST_SUITE_P(
    All,
    HttpsByDefaultWarningTest,
    testing::Values(
        WarningText{"vi", "vi",
                    u"Trang web này không hỗ trợ kết "
                    u"nối bảo mật",
                    u"Tiếp tục chuyển tới trang web"},
        WarningText{"en_US", "en-US",
                    u"This site doesn’t support a secure connection",
                    u"Continue to site"}),
    [](const testing::TestParamInfo<WarningText>& info) {
      return std::string(info.param.locale == std::string("vi") ? "Vietnamese"
                                                                 : "English");
    });

// covers: security-feature-parity/https-by-default#local-network-address
// Addresses on the local network load without the warning: a private IP
// address and a single-label name, as Chromium's balanced mode exempts them.
IN_PROC_BROWSER_TEST_F(HttpsByDefaultTest, LocalNetworkAddress) {
  ExpectBalancedModeFromTheList();

  const GURL router_url = http_server_.GetURL("router", "/simple.html");
  EXPECT_TRUE(OpenAsLink(contents(), router_url, router_url));
  EXPECT_FALSE(IsShowingHttpsFirstModeInterstitial(contents()));

  // A test server cannot listen on a private address, so an interceptor
  // answers for it: the page over HTTP, and a refusal for anything else, so
  // that no request reaches the network. Balanced mode tries no upgrade for
  // such an address, so it sees no HTTPS request.
  HttpsUpgradesInterceptor::SetHttpsPortForTesting(0);
  HttpsUpgradesInterceptor::SetHttpPortForTesting(0);
  const GURL private_ip_url("http://192.168.0.1/simple.html");
  std::atomic<int> https_requests = 0;
  content::URLLoaderInterceptor interceptor(base::BindLambdaForTesting(
      [&](content::URLLoaderInterceptor::RequestParams* params) {
        const GURL& url = params->url_request.url;
        if (url.host() != private_ip_url.host()) {
          return false;
        }
        if (url.SchemeIs(url::kHttpsScheme)) {
          ++https_requests;
        }
        if (url == private_ip_url) {
          content::URLLoaderInterceptor::WriteResponse(
              "chrome/test/data/simple.html", params->client.get());
        } else {
          params->client->OnComplete(
              network::URLLoaderCompletionStatus(net::ERR_CONNECTION_REFUSED));
        }
        return true;
      }));
  EXPECT_TRUE(OpenAsLink(contents(), private_ip_url, private_ip_url));
  EXPECT_FALSE(IsShowingHttpsFirstModeInterstitial(contents()));
  EXPECT_EQ(https_requests, 0);
}

}  // namespace
}  // namespace vietbrowser

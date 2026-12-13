// Copyright 2026 VietSoft. All rights reserved.
//
// Behaviour checks for the "met by Chromium" rows of the requirements
// carry-over (docs/product/requirements-carry-over.md), task 6.2 of
// establish-chromium-fork. Each test names its row and the paused scenario it
// runs: "carry-over: <capability> / <requirement> # <scenario>". The rows
// whose Chromium tests are cited instead are listed in that document.
//
// The pages come from two local test servers, one HTTP and one HTTPS, under
// made-up host names that all resolve to 127.0.0.1. A mock certificate
// verifier accepts the HTTPS server's certificate for every name, so an
// HTTPS page counts as valid HTTPS. The HTTPS upgrade (on by default in
// VietBrowser) is pointed at the HTTPS server, as in
// https_by_default_browsertest.cc. Host names under .test are not upgraded,
// since they are not unique.

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "base/base_switches.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/i18n/time_formatting.h"
#include "base/json/json_reader.h"
#include "base/path_service.h"
#include "base/run_loop.h"
#include "base/strings/escape.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/test/bind.h"
#include "base/test/run_until.h"
#include "base/threading/thread_restrictions.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/autocomplete/autocomplete_classifier_factory.h"
#include "chrome/browser/autocomplete/chrome_autocomplete_scheme_classifier.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browsing_data/chrome_browsing_data_remover_constants.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/download/download_prefs.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ssl/chrome_security_state_util.h"
#include "chrome/browser/ssl/https_upgrades_interceptor.h"
#include "chrome/browser/ui/accelerator_table.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_command_controller.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/tabs/tab_data.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/exclusive_access/exclusive_access_bubble_views.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/contents_web_view.h"
#include "chrome/browser/ui/views/location_bar/content_setting_image_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/tabs/tab.h"
#include "chrome/browser/ui/views/tabs/tab/tab_close_button.h"
#include "chrome/browser/ui/views/tabs/tab_strip.h"
#include "chrome/browser/ui/views/toolbar/home_button.h"
#include "chrome/browser/ui/views/toolbar/reload_button.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/pref_names.h"
#include "chrome/common/url_constants.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/search_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_types.h"
#include "components/input/native_web_keyboard_event.h"
#include "components/javascript_dialogs/app_modal_dialog_controller.h"
#include "components/javascript_dialogs/app_modal_dialog_view.h"
#include "components/javascript_dialogs/tab_modal_dialog_manager.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/language/core/browser/pref_names.h"
#include "components/omnibox/browser/autocomplete_classifier.h"
#include "components/omnibox/browser/autocomplete_controller.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_match_type.h"
#include "components/omnibox/browser/autocomplete_result.h"
#include "components/permissions/permission_request_manager.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_service.h"
#include "components/security_state/core/security_state.h"
#include "content/public/browser/browsing_data_remover.h"
#include "content/public/browser/child_process_security_policy.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/browsing_data_remover_test_util.h"
#include "content/public/test/content_mock_cert_verifier.h"
#include "content/public/test/download_test_observer.h"
#include "content/public/test/test_navigation_observer.h"
#include "content/public/test/test_utils.h"
#include "net/base/net_errors.h"
#include "net/cookies/canonical_cookie.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/common/input/web_input_event.h"
#include "third_party/metrics_proto/omnibox_event.pb.h"
#include "ui/base/page_transition_types.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/dom/dom_code.h"
#include "ui/events/keycodes/dom/dom_key.h"
#include "ui/events/keycodes/dom/keycode_converter.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/range/range.h"
#include "ui/views/controls/label.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "vietbrowser/test/system_ui_languages.h"

#if BUILDFLAG(IS_OZONE)
#include "ui/ozone/public/ozone_platform.h"
#endif

namespace vietbrowser {
namespace {

using net::test_server::BasicHttpResponse;
using net::test_server::HttpRequest;
using net::test_server::HttpResponse;

// A title made of markup, as the page's <title> element holds it once the
// entities are decoded. If the tab strip treated it as markup, the image's
// error handler would run.
constexpr char16_t kMarkupTitle[] =
    u"<img src=x onerror=\"alert(1)\"><b>Đậm</b><script>alert(2)</script>";

// Under the headless platform a tab that is brought to the front stays
// hidden to its page, and the window is never the active one, so a dialog,
// a permission prompt or a list that waits for its page to be shown never
// appears. The tests that need this are skipped there, never passed, and run
// under X11 (Xvfb), as Chromium's own browser tests do on Linux.
#if BUILDFLAG(IS_OZONE)
#define SKIP_UNDER_HEADLESS()                                               \
  if (ui::OzonePlatform::GetPlatformNameForTest() == "headless") {          \
    GTEST_SKIP() << "needs a window system: run under X11 (the headless "   \
                    "platform does not show a tab brought to the front)";   \
  }
#else
// Windows and macOS have no headless platform: these tests run in the
// signed-in desktop session there.
#define SKIP_UNDER_HEADLESS() \
  do {                       \
  } while (false)
#endif  // BUILDFLAG(IS_OZONE)

// All visible text under `view`, from its labels, in order.
void CollectLabelText(views::View* view, std::u16string* out) {
  if (auto* label = views::AsViewClass<views::Label>(view)) {
    out->append(label->GetText());
    out->append(u" ");
  }
  for (views::View* child : view->children()) {
    CollectLabelText(child, out);
  }
}

class CarryOverTest : public InProcessBrowserTest {
 public:
  explicit CarryOverTest(const char* language = "en_US")
      : system_languages_(language) {}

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
    // A name that does not resolve, for the error page; every other name is
    // this machine.
    host_resolver()->AddSimulatedFailure("khong-ton-tai.test");
    host_resolver()->AddRule("*", "127.0.0.1");
    mock_cert_verifier_.mock_cert_verifier()->set_default_result(net::OK);
    base::FilePath test_data;
    ASSERT_TRUE(base::PathService::Get(chrome::DIR_TEST_DATA, &test_data));
    for (net::EmbeddedTestServer* server : {&http_server_, &https_server_}) {
      server->RegisterRequestHandler(base::BindRepeating(
          &CarryOverTest::ServePage, base::Unretained(this)));
      server->ServeFilesFromDirectory(test_data);
    }
    ASSERT_TRUE(http_server_.Start());
    ASSERT_TRUE(https_server_.Start());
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
  BrowserView* browser_view() {
    return BrowserView::GetBrowserViewForBrowser(browser());
  }
  OmniboxViewViews* omnibox() {
    return browser_view()->GetLocationBarView()->omnibox_view();
  }
  Profile* profile() { return browser()->GetProfile(); }

  GURL HttpUrl(const std::string& host, const std::string& path) {
    return http_server_.GetURL(host, path);
  }
  GURL HttpsUrl(const std::string& host, const std::string& path) {
    return https_server_.GetURL(host, path);
  }

  // The test pages under /vb/.
  std::unique_ptr<HttpResponse> ServePage(const HttpRequest& request) {
    const std::string path(request.GetURL().path());
    if (path == "/vb/hung") {
      return std::make_unique<net::test_server::HungResponse>();
    }
    std::string html;
    std::string content_type = "text/html; charset=utf-8";
    std::string disposition;
    if (path == "/vb/outer") {
      html = base::StringPrintf(
          "<title>Ngoài</title><p>Trang ngoài</p>"
          "<iframe id=\"f\" src=\"%s\"></iframe>",
          http_server_.GetURL("b.test", "/vb/inner").spec().c_str());
    } else if (path == "/vb/inner") {
      html = "<title>Trong</title><p>Khung trong</p>";
    } else if (path == "/vb/markup-title") {
      html =
          "<title>&lt;img src=x onerror=&quot;alert(1)&quot;&gt;&lt;b&gt;"
          "Đậm&lt;/b&gt;&lt;script&gt;alert(2)&lt;/script&gt;</title>"
          "<p>Tiêu đề có thẻ</p>";
    } else if (path == "/vb/beforeunload") {
      html =
          "<title>Rời trang</title><p id=\"p\">Biểu mẫu chưa lưu</p><script>"
          "addEventListener('beforeunload', e => {"
          "  e.preventDefault(); e.returnValue = ''; });"
          "</script>";
    } else if (path == "/vb/opener") {
      html =
          "<title>Mở cửa sổ</title>"
          "<a id=\"blank\" href=\"/title2.html\" target=\"_blank\">Mở</a>"
          "<script>"
          "window.messages = [];"
          "addEventListener('message', e => window.messages.push(e.data));"
          "</script>";
    } else if (path == "/vb/popup") {
      html =
          "<title>Đăng nhập</title><script>"
          "opener.postMessage('đã đăng nhập', '*');</script>";
    } else if (path == "/vb/mixed-image") {
      // An http:// image. Chromium loads such an image over HTTPS on the same
      // port, so with "?upgrade" the port is the HTTPS server's, where the
      // upgraded request is answered; without it, the HTTP server's.
      const bool upgrade = request.GetURL().query() == "upgrade";
      html = base::StringPrintf(
          "<title>Ảnh qua HTTP</title>"
          "<img id=\"i\" src=\"http://a.test:%d/vb/pixel.png\">",
          static_cast<int>(upgrade ? https_server_.port()
                                   : http_server_.port()));
    } else if (path == "/vb/pixel.png") {
      // A 1 x 1 PNG.
      static const unsigned char kPixel[] = {
          0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00,
          0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
          0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1f, 0x15, 0xc4, 0x89,
          0x00, 0x00, 0x00, 0x0d, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63,
          0xf8, 0xcf, 0xc0, 0xf0, 0x1f, 0x00, 0x05, 0x00, 0x01, 0xff, 0x89,
          0x99, 0x3d, 0x1d, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44,
          0xae, 0x42, 0x60, 0x82};
      html.assign(reinterpret_cast<const char*>(kPixel), sizeof(kPixel));
      content_type = "image/png";
    } else if (path == "/vb/download.txt") {
      html = "Tệp tải về của VietBrowser\n";
      content_type = "text/plain; charset=utf-8";
      disposition = "attachment; filename=tai-ve.txt";
    } else if (path == "/vb/geolocation") {
      html = "<title>Vị trí</title><p>Trang hỏi vị trí</p>";
    } else {
      return nullptr;
    }
    auto response = std::make_unique<BasicHttpResponse>();
    response->set_content(html);
    response->set_content_type(content_type);
    if (!disposition.empty()) {
      response->AddCustomHeader("Content-Disposition", disposition);
    }
    return response;
  }

  // Every frame of every tab in every window: none of them has an internal
  // page committed.
  bool AnyFrameShowsInternalPage(const std::string& host) {
    bool found = false;
    for (BrowserWindowInterface* b : GetAllBrowserWindowInterfaces()) {
      TabStripModel* tabs = b->GetTabStripModel();
      for (int i = 0; i < tabs->count(); ++i) {
        tabs->GetWebContentsAt(i)->ForEachRenderFrameHost(
            [&](content::RenderFrameHost* frame) {
              const GURL& url = frame->GetLastCommittedURL();
              if (url.SchemeIs(content::kChromeUIScheme) &&
                  url.host() == host) {
                found = true;
              }
            });
      }
    }
    return found;
  }

  history::HistoryService* history() {
    return HistoryServiceFactory::GetForProfile(
        profile(), ServiceAccessType::EXPLICIT_ACCESS);
  }

  // The URLs that history search finds for `text` (all of history if empty).
  std::vector<GURL> SearchHistory(const std::u16string& text) {
    std::vector<GURL> urls;
    base::RunLoop loop;
    base::CancelableTaskTracker tracker;
    history()->QueryHistory(
        text, history::QueryOptions(),
        base::BindLambdaForTesting([&](history::QueryResults results) {
          for (const history::URLResult& result : results) {
            urls.push_back(result.url());
          }
          loop.Quit();
        }),
        &tracker);
    loop.Run();
    return urls;
  }

  // The destinations the omnibox suggests for `text`.
  std::vector<GURL> Suggestions(const std::u16string& text) {
    AutocompleteController* controller = browser_view()
                                             ->GetLocationBarView()
                                             ->GetOmniboxController()
                                             ->autocomplete_controller();
    AutocompleteInput input(text, metrics::OmniboxEventProto::OTHER,
                            ChromeAutocompleteSchemeClassifier(profile()));
    controller->Start(input);
    ui_test_utils::WaitForAutocompleteDone(browser());
    std::vector<GURL> urls;
    for (const AutocompleteMatch& match : controller->result()) {
      urls.push_back(match.destination_url);
    }
    controller->Stop(AutocompleteStopReason::kClobbered);
    return urls;
  }

  void RemoveBrowsingData(uint64_t data_types, base::Time begin) {
    content::BrowsingDataRemover* remover =
        profile()->GetBrowsingDataRemover();
    content::BrowsingDataRemoverCompletionObserver observer(remover);
    remover->RemoveAndReply(
        begin, base::Time::Max(), data_types,
        content::BrowsingDataRemover::ORIGIN_TYPE_UNPROTECTED_WEB, &observer);
    observer.BlockUntilCompletion();
  }

  security_state::SecurityLevel SecurityLevel() {
    return chrome_security_state::GetSecurityLevel(contents());
  }

  ContentSettingImageView* ContentSettingView(
      ContentSettingImageModel::ImageType type) {
    for (ContentSettingImageView* view :
         browser_view()->GetLocationBarView()->GetContentSettingViewsForTest()) {
      if (view->GetType() == type) {
        return view;
      }
    }
    return nullptr;
  }

  // Sends a key press to the page's widget as a typed key arrives: the
  // browser sees it first and may keep it from the page. (The keys that
  // content::SimulateKeyPress sends skip that step, see
  // content/public/test/browser_test_utils.cc, so they cannot test it.)
  // `modifiers` are blink::WebInputEvent modifier flags.
  void TypeKey(content::WebContents* web,
               ui::KeyboardCode key,
               ui::DomCode code,
               ui::DomKey dom_key,
               int modifiers) {
    content::RenderWidgetHost* widget =
        web->GetPrimaryMainFrame()->GetRenderWidgetHost();
    for (blink::WebInputEvent::Type type :
         {blink::WebInputEvent::Type::kRawKeyDown,
          blink::WebInputEvent::Type::kChar,
          blink::WebInputEvent::Type::kKeyUp}) {
      input::NativeWebKeyboardEvent event(type, modifiers,
                                          base::TimeTicks::Now());
      event.windows_key_code = key;
      event.dom_code = static_cast<int>(code);
      event.dom_key = dom_key;
      event.native_key_code = ui::KeycodeConverter::DomCodeToNativeKeycode(code);
      event.skip_if_unhandled = false;
      if (dom_key.IsCharacter()) {
        event.text[0] = dom_key.ToCharacter();
        event.unmodified_text[0] = dom_key.ToCharacter();
      }
      widget->ForwardKeyboardEvent(event);
    }
  }

  // The window that opens while `open` runs.
  BrowserWindowInterface* OpenWindow(base::OnceClosure open) {
    const std::vector<BrowserWindowInterface*> before =
        GetAllBrowserWindowInterfaces();
    std::move(open).Run();
    BrowserWindowInterface* opened = nullptr;
    EXPECT_TRUE(base::test::RunUntil([&] {
      for (BrowserWindowInterface* window : GetAllBrowserWindowInterfaces()) {
        if (!std::ranges::contains(before, window)) {
          opened = window;
        }
      }
      return opened != nullptr;
    }));
    return opened;
  }

  net::EmbeddedTestServer http_server_{net::EmbeddedTestServer::TYPE_HTTP};
  net::EmbeddedTestServer https_server_{net::EmbeddedTestServer::TYPE_HTTPS};

 private:
  ScopedSystemUiLanguages system_languages_;
  content::ContentMockCertVerifier mock_cert_verifier_;
};

// carry-over: trust-boundaries / Trust zones # Operation authorized by caller
//             zone; trust-boundaries / Internal pages are scoped # Web content
//             navigates to internal scheme, # User opens an internal page
// A web page cannot reach chrome://settings: not by navigating, not by a
// popup, not in a frame, and it has no chrome.send to call settings
// handlers. Typed in the address bar, chrome://settings opens in a process
// with WebUI rights, which the web page's process does not have.
IN_PROC_BROWSER_TEST_F(CarryOverTest, WebPageCannotReachSettings) {
  const GURL page = HttpUrl("a.test", "/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), page));
  content::WebContents* web = contents();
  const int web_process = web->GetPrimaryMainFrame()->GetProcess()->GetID().GetUnsafeValue();

  EXPECT_EQ("undefined", content::EvalJs(
                             web, "typeof (window.chrome && chrome.send)"));

  // Navigating, then a popup, then a frame. Each is followed by a round trip
  // to the page, so that a navigation it started would have begun.
  ASSERT_TRUE(content::ExecJs(web, "location.href = 'chrome://settings/';"));
  ASSERT_TRUE(content::ExecJs(web, "true"));
  EXPECT_TRUE(content::WaitForLoadStop(web));
  EXPECT_EQ(page, web->GetLastCommittedURL());
  EXPECT_EQ(nullptr, web->GetController().GetPendingEntry());

  const int tabs_before = browser()->tab_strip_model()->count();
  EXPECT_EQ("opened-or-blocked",
            content::EvalJs(web,
                            "(window.open('chrome://settings/'), "
                            "'opened-or-blocked')"));
  ASSERT_TRUE(content::ExecJs(
      web,
      "new Promise(done => {"
      "  const f = document.createElement('iframe');"
      "  f.src = 'chrome://settings/';"
      "  f.onload = () => done(true);"
      "  document.body.appendChild(f);"
      "  setTimeout(() => done(false), 2000);"
      "})"));
  content::RunAllTasksUntilIdle();
  for (int i = 0; i < browser()->tab_strip_model()->count(); ++i) {
    EXPECT_TRUE(content::WaitForLoadStop(
        browser()->tab_strip_model()->GetWebContentsAt(i)));
  }
  EXPECT_FALSE(AnyFrameShowsInternalPage(chrome::kChromeUISettingsHost));
  EXPECT_EQ(page, web->GetLastCommittedURL());
  LOG(INFO) << "tabs after the popup attempt: "
            << browser()->tab_strip_model()->count() << " (before "
            << tabs_before << ")";

  // Typed in the address bar.
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("about:blank"), WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ui_test_utils::SendToOmniboxAndSubmit(browser(), "chrome://settings");
  EXPECT_TRUE(content::WaitForLoadStop(contents()));
  EXPECT_EQ(GURL("chrome://settings/"), contents()->GetLastCommittedURL());
  const int settings_process = contents()
                                   ->GetPrimaryMainFrame()
                                   ->GetProcess()
                                   ->GetID()
                                   .GetUnsafeValue();
  auto* policy = content::ChildProcessSecurityPolicy::GetInstance();
  EXPECT_NE(settings_process, web_process);
  EXPECT_TRUE(policy->HasWebUIBindings(settings_process));
  EXPECT_FALSE(policy->HasWebUIBindings(web_process));
  EXPECT_FALSE(policy->CanAccessDataForOrigin(
      web_process, url::Origin::Create(GURL("chrome://settings/"))));
}

// carry-over: trust-boundaries / Web content has no native bridge # Content
//             page probes for IPC, # Content iframe probes for IPC
// Neither a page nor its cross-site frame finds chrome.send, Mojo or any
// object of its own besides Chromium's web-compatibility `window.chrome`.
IN_PROC_BROWSER_TEST_F(CarryOverTest, NoBridgeInPageOrCrossSiteFrame) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), HttpUrl("a.test", "/vb/outer")));
  content::RenderFrameHost* main = contents()->GetPrimaryMainFrame();
  content::RenderFrameHost* inner = content::ChildFrameAt(main, 0);
  ASSERT_TRUE(inner);
  ASSERT_TRUE(content::WaitForLoadStop(contents()));
  EXPECT_EQ("b.test", inner->GetLastCommittedURL().host());
  // Site isolation: the cross-site frame is in a process of its own.
  EXPECT_NE(main->GetProcess(), inner->GetProcess());

  constexpr char kProbe[] = R"(
    JSON.stringify({
      send: typeof (window.chrome && window.chrome.send),
      webui: typeof window.webUIResponse,
      Mojo: typeof window.Mojo,
      mojo: typeof window.mojo,
      chrome: window.chrome ? Object.keys(window.chrome).sort() : [],
      webkit: typeof window.webkit,
      external: typeof (window.external && window.external.invoke),
      ipc: typeof window.ipc,
      tauri: typeof window.__TAURI__,
    }))";
  for (content::RenderFrameHost* frame : {main, inner}) {
    SCOPED_TRACE(frame->GetLastCommittedURL().spec());
    const std::string probe = content::EvalJs(frame, kProbe).ExtractString();
    LOG(INFO) << frame->GetLastCommittedURL().host() << ": " << probe;
    std::optional<base::Value> parsed = base::JSONReader::Read(probe, base::JSON_PARSE_RFC);
    ASSERT_TRUE(parsed && parsed->is_dict());
    const base::DictValue& found = parsed->GetDict();
    for (const char* name :
         {"send", "webui", "Mojo", "mojo", "webkit", "external", "ipc",
          "tauri"}) {
      EXPECT_EQ("undefined", *found.FindString(name)) << name;
    }
    const std::set<std::string> allowed = {"app", "csi", "loadTimes"};
    for (const base::Value& key : *found.FindList("chrome")) {
      EXPECT_TRUE(allowed.contains(key.GetString())) << key.GetString();
    }
  }
}

// carry-over: trust-boundaries / Browser chrome isolation # Web page text
//             cannot inject into chrome
IN_PROC_BROWSER_TEST_F(CarryOverTest, TitleMarkupShownAsText) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), HttpUrl("a.test", "/vb/markup-title")));
  EXPECT_EQ(kMarkupTitle, contents()->GetTitle());
  Tab* tab = browser_view()->horizontal_tab_strip_for_testing()->tab_at(0);
  ASSERT_TRUE(tab);
  EXPECT_EQ(kMarkupTitle, tab->data().title);
  // The page ran no script from its title: neither alert was shown.
  EXPECT_FALSE(javascript_dialogs::TabModalDialogManager::FromWebContents(
                   contents())
                   ->IsShowingDialogForTesting());
}

// carry-over: trust-boundaries / Separate engine environments # Storage is
//             not shared
IN_PROC_BROWSER_TEST_F(CarryOverTest, InternalPageStorageNotVisibleToPages) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://settings/")));
  content::WebContents* settings = contents();
  ASSERT_TRUE(content::ExecJs(
      settings, "localStorage.setItem('vb-carry-over', 'trang nội bộ');"));
  EXPECT_EQ("trang nội bộ",
            content::EvalJs(settings, "localStorage.getItem('vb-carry-over')"));
  const int settings_process =
      settings->GetPrimaryMainFrame()->GetProcess()->GetID().GetUnsafeValue();

  for (const GURL& url :
       {HttpUrl("a.test", "/title1.html"), HttpsUrl("a.test", "/title1.html"),
        HttpUrl("settings.test", "/title1.html")}) {
    SCOPED_TRACE(url.spec());
    ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
        browser(), url, WindowOpenDisposition::NEW_FOREGROUND_TAB,
        ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
    EXPECT_EQ("null", content::EvalJs(
                          contents(),
                          "String(localStorage.getItem('vb-carry-over'))"));
    const int web_process = contents()
                                ->GetPrimaryMainFrame()
                                ->GetProcess()
                                ->GetID()
                                .GetUnsafeValue();
    EXPECT_NE(settings_process, web_process);
    EXPECT_FALSE(
        content::ChildProcessSecurityPolicy::GetInstance()
            ->CanAccessDataForOrigin(
                web_process, url::Origin::Create(GURL("chrome://settings/"))));
  }
}

// carry-over: trust-boundaries / Internal pages are scoped # Internal page
//             exceeds its grant
// The history page is not given the settings page's API that writes
// preferences; the settings page is.
IN_PROC_BROWSER_TEST_F(CarryOverTest, HistoryPageHasNoSettingsApi) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://history/")));
  EXPECT_EQ("undefined",
            content::EvalJs(contents(),
                            "typeof (window.chrome && chrome.settingsPrivate)"));
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://settings/")));
  EXPECT_EQ("object",
            content::EvalJs(contents(),
                            "typeof (window.chrome && chrome.settingsPrivate)"));
}

// carry-over: engine-host / Web view per tab # View released on close, # Only
//             active tab is visible
IN_PROC_BROWSER_TEST_F(CarryOverTest, TabOwnsItsWebContents) {
  SKIP_UNDER_HEADLESS();
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title1.html")));
  chrome::AddTabAt(browser(), HttpUrl("b.test", "/title2.html"), -1, false);
  chrome::AddTabAt(browser(), HttpUrl("c.test", "/title3.html"), -1, false);
  TabStripModel* tabs = browser()->tab_strip_model();
  ASSERT_EQ(3, tabs->count());
  std::set<content::WebContents*> distinct;
  for (int i = 0; i < 3; ++i) {
    EXPECT_TRUE(content::WaitForLoadStop(tabs->GetWebContentsAt(i)));
    distinct.insert(tabs->GetWebContentsAt(i));
  }
  EXPECT_EQ(3u, distinct.size());

  tabs->ActivateTabAt(1);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return tabs->GetWebContentsAt(1)->GetVisibility() ==
               content::Visibility::VISIBLE &&
           tabs->GetWebContentsAt(0)->GetVisibility() ==
               content::Visibility::HIDDEN &&
           tabs->GetWebContentsAt(2)->GetVisibility() ==
               content::Visibility::HIDDEN;
  })) << static_cast<int>(tabs->GetWebContentsAt(0)->GetVisibility()) << " "
      << static_cast<int>(tabs->GetWebContentsAt(1)->GetVisibility()) << " "
      << static_cast<int>(tabs->GetWebContentsAt(2)->GetVisibility());

  content::WebContentsDestroyedWatcher destroyed(tabs->GetWebContentsAt(1));
  tabs->CloseWebContentsAt(1, TabCloseTypes::CLOSE_USER_GESTURE);
  destroyed.Wait();
  EXPECT_EQ(2, tabs->count());
}

// carry-over: browser-shell / Browser windows # Open new window, # Close last
//             tab
IN_PROC_BROWSER_TEST_F(CarryOverTest, NewWindowAndClosingItsLastTab) {
  const size_t windows = GetAllBrowserWindowInterfaces().size();
  BrowserWindowInterface* window = OpenWindow(
      base::BindLambdaForTesting([&] { chrome::NewWindow(browser()); }));
  ASSERT_TRUE(window);
  EXPECT_EQ(windows + 1, GetAllBrowserWindowInterfaces().size());
  TabStripModel* tabs = window->GetTabStripModel();
  ASSERT_EQ(1, tabs->count());
  EXPECT_TRUE(content::WaitForLoadStop(tabs->GetActiveWebContents()));
  EXPECT_EQ(GURL(chrome::kChromeUINewTabURL),
            tabs->GetActiveWebContents()->GetVisibleURL());

  tabs->CloseWebContentsAt(0, TabCloseTypes::CLOSE_USER_GESTURE);
  ui_test_utils::WaitForBrowserToClose(window);
  EXPECT_EQ(windows, GetAllBrowserWindowInterfaces().size());
}

// carry-over: browser-shell / Fullscreen exit affordance # Page enters
//             fullscreen, # Exit with Escape
IN_PROC_BROWSER_TEST_F(CarryOverTest, FullscreenNoticeNamesOriginAndEscExits) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), HttpUrl("fullscreen.test", "/title1.html")));
  {
    ui_test_utils::FullscreenWaiter waiter(browser(), {.tab_fullscreen = true});
    ASSERT_TRUE(
        content::ExecJs(contents(), "document.body.requestFullscreen()"));
    waiter.Wait();
  }
  ExclusiveAccessBubbleViews* bubble =
      browser_view()->GetExclusiveAccessBubble();
  ASSERT_TRUE(bubble);
  EXPECT_TRUE(bubble->IsShowing() || bubble->IsVisible());
  std::u16string text;
  CollectLabelText(bubble->GetView(), &text);
  LOG(INFO) << "fullscreen notice: " << text;
  EXPECT_NE(std::u16string::npos, text.find(u"fullscreen.test")) << text;
  EXPECT_NE(std::u16string::npos, text.find(u"Esc")) << text;

  {
    ui_test_utils::FullscreenWaiter waiter(browser(),
                                           ui_test_utils::FullscreenWaiter::kNoFullscreen);
    TypeKey(contents(), ui::VKEY_ESCAPE, ui::DomCode::ESCAPE,
            ui::DomKey::ESCAPE, blink::WebInputEvent::kNoModifiers);
    waiter.Wait();
  }
  EXPECT_FALSE(browser()->GetWindow()->IsFullscreen());
  EXPECT_TRUE(browser_view()->toolbar()->GetVisible());
}

// carry-over: browser-shell / Keyboard shortcuts # Focus omnibox, # Shortcut
//             while page captures keys
IN_PROC_BROWSER_TEST_F(CarryOverTest, KeyboardShortcuts) {
  struct Shortcut {
    ui::KeyboardCode key;
    int modifiers;
    int command;
  };
  const Shortcut kShortcuts[] = {
      {ui::VKEY_T, ui::EF_CONTROL_DOWN, IDC_NEW_TAB},
      {ui::VKEY_W, ui::EF_CONTROL_DOWN, IDC_CLOSE_TAB},
      {ui::VKEY_T, ui::EF_CONTROL_DOWN | ui::EF_SHIFT_DOWN, IDC_RESTORE_TAB},
      {ui::VKEY_TAB, ui::EF_CONTROL_DOWN, IDC_CYCLE_TO_NEXT_TAB},
      {ui::VKEY_TAB, ui::EF_CONTROL_DOWN | ui::EF_SHIFT_DOWN,
       IDC_CYCLE_TO_PREV_TAB},
      {ui::VKEY_1, ui::EF_CONTROL_DOWN, IDC_SELECT_TAB_0},
      {ui::VKEY_8, ui::EF_CONTROL_DOWN, IDC_SELECT_TAB_7},
      {ui::VKEY_9, ui::EF_CONTROL_DOWN, IDC_SELECT_LAST_TAB},
      {ui::VKEY_N, ui::EF_CONTROL_DOWN, IDC_NEW_WINDOW},
      {ui::VKEY_L, ui::EF_CONTROL_DOWN, IDC_FOCUS_LOCATION},
      {ui::VKEY_F5, ui::EF_NONE, IDC_RELOAD},
      {ui::VKEY_F5, ui::EF_CONTROL_DOWN, IDC_RELOAD_BYPASSING_CACHE},
      {ui::VKEY_F5, ui::EF_SHIFT_DOWN, IDC_RELOAD_BYPASSING_CACHE},
      {ui::VKEY_LEFT, ui::EF_ALT_DOWN, IDC_BACK},
      {ui::VKEY_RIGHT, ui::EF_ALT_DOWN, IDC_FORWARD},
      {ui::VKEY_ESCAPE, ui::EF_NONE, IDC_CLOSE_FIND_OR_STOP},
      {ui::VKEY_HOME, ui::EF_ALT_DOWN, IDC_HOME},
  };
  const std::vector<AcceleratorMapping> table = GetAcceleratorList();
  for (const Shortcut& shortcut : kShortcuts) {
    SCOPED_TRACE(shortcut.command);
    bool found = false;
    for (const AcceleratorMapping& mapping : table) {
      if (mapping.keycode == shortcut.key &&
          mapping.modifiers == shortcut.modifiers &&
          mapping.command_id == shortcut.command) {
        found = true;
      }
    }
    EXPECT_TRUE(found);
  }

  // A page that handles every key and cancels it does not get Ctrl+T.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title1.html")));
  ASSERT_TRUE(content::ExecJs(contents(), R"(
      window.keys = 0;
      for (const type of ['keydown', 'keypress', 'keyup']) {
        addEventListener(type, e => { window.keys++; e.preventDefault(); },
                         true);
      })"));
  // The user types into the window, so it is the active one: browser
  // shortcuts are taken only by an active window (views::View::
  // CanHandleAccelerators).
  browser_view()->GetWidget()->Activate();
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return browser_view()->GetWidget()->IsActive(); }));
  const int tabs = browser()->tab_strip_model()->count();
  content::WebContents* page = contents();
  ui_test_utils::TabAddedWaiter added(browser());
  TypeKey(page, ui::VKEY_T, ui::DomCode::US_T, ui::DomKey::FromCharacter('t'),
          blink::WebInputEvent::kControlKey);
  added.Wait();
  EXPECT_EQ(tabs + 1, browser()->tab_strip_model()->count());
  EXPECT_EQ(0, content::EvalJs(page, "window.keys"));

  // Ctrl+L from a page puts the focus in the address bar, text selected.
  // Unlike Ctrl+T it is not reserved: the page sees it first, and a page
  // that cancels it keeps it, as in Chromium. So an ordinary page here.
  browser()->tab_strip_model()->ActivateTabAt(0);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("b.test", "/title2.html")));
  contents()->Focus();
  TypeKey(contents(), ui::VKEY_L, ui::DomCode::US_L,
          ui::DomKey::FromCharacter('l'), blink::WebInputEvent::kControlKey);
  EXPECT_TRUE(base::test::RunUntil([&] { return omnibox()->HasFocus(); }));
  EXPECT_TRUE(omnibox()->IsSelectAll());
}

// carry-over: browser-shell / Graceful shutdown # Exit with pending writes
// The first part visits a page and ends at once; the browser then exits as a
// user's exit does. After the relaunch, the visit is in history. (Engine
// processes after exit: smoke_test.py's quit step.)
IN_PROC_BROWSER_TEST_F(CarryOverTest, PRE_VisitJustBeforeExitIsKept) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), HttpUrl("exit.test", "/title2.html?ngay-truoc-khi-thoat")));
}
IN_PROC_BROWSER_TEST_F(CarryOverTest, VisitJustBeforeExitIsKept) {
  bool found = false;
  for (const GURL& url : SearchHistory(u"")) {
    if (url.host() == "exit.test" && url.query() == "ngay-truoc-khi-thoat") {
      found = true;
    }
  }
  EXPECT_TRUE(found);
}

// carry-over: tab-management / Activate tab # Switch tab preserves omnibox
//             edits
IN_PROC_BROWSER_TEST_F(CarryOverTest, UnsubmittedAddressKeptPerTab) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title1.html")));
  chrome::FocusLocationBar(browser());
  omnibox()->SetUserText(u"chưa gửi đi");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), HttpUrl("b.test", "/title2.html"),
      WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  EXPECT_EQ(std::u16string::npos, omnibox()->GetText().find(u"chưa gửi đi"));
  browser()->tab_strip_model()->ActivateTabAt(0);
  EXPECT_EQ(u"chưa gửi đi", omnibox()->GetText());
}

// carry-over: tab-management / Close tab # Close active middle tab, # Close
//             rightmost active tab, # Page blocks unload
IN_PROC_BROWSER_TEST_F(CarryOverTest, ClosingTabsAndBeforeUnload) {
  TabStripModel* tabs = browser()->tab_strip_model();
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title1.html")));
  // Tabs opened as Ctrl+T and typing would: no opener.
  chrome::AddTabAt(browser(), HttpUrl("b.test", "/title2.html"), -1, true);
  chrome::AddTabAt(browser(), HttpUrl("c.test", "/title3.html"), -1, true);
  ASSERT_EQ(3, tabs->count());
  content::WebContents* c = tabs->GetWebContentsAt(2);

  tabs->ActivateTabAt(1);
  tabs->CloseWebContentsAt(1, TabCloseTypes::CLOSE_USER_GESTURE);
  EXPECT_EQ(c, tabs->GetActiveWebContents());  // A, B (active), C: C

  chrome::AddTabAt(browser(), HttpUrl("d.test", "/title1.html"), -1, true);
  content::WebContents* before_last = tabs->GetWebContentsAt(1);
  ASSERT_EQ(2, tabs->active_index());
  tabs->CloseWebContentsAt(2, TabCloseTypes::CLOSE_USER_GESTURE);
  EXPECT_EQ(before_last, tabs->GetActiveWebContents());  // rightmost: left

  // A page with a beforeunload handler, after the user interacted with it
  // (pages that had no user activation get no dialog). The hang timer is
  // off, as in Chromium's own beforeunload tests.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), HttpUrl("a.test", "/vb/beforeunload")));
  content::WebContents* page = contents();
  content::PrepContentsForBeforeUnloadTest(page);
  const int count = tabs->count();

  chrome::CloseTab(browser());
  javascript_dialogs::AppModalDialogController* dialog =
      ui_test_utils::WaitForAppModalDialog();
  ASSERT_TRUE(dialog);
  EXPECT_TRUE(dialog->is_before_unload_dialog());
  dialog->view()->CancelAppModalDialog();
  content::RunAllPendingInMessageLoop();
  EXPECT_EQ(count, tabs->count());
  EXPECT_EQ(page, contents());

  content::WebContentsDestroyedWatcher destroyed(page);
  content::PrepContentsForBeforeUnloadTest(page);
  chrome::CloseTab(browser());
  dialog = ui_test_utils::WaitForAppModalDialog();
  ASSERT_TRUE(dialog);
  dialog->view()->AcceptAppModalDialog();
  destroyed.Wait();
  EXPECT_EQ(count - 1, tabs->count());
}

// carry-over: tab-management / New window requests from pages # Link with
//             new-window target, # Opener relationship preserved, # Popup
//             without user gesture
IN_PROC_BROWSER_TEST_F(CarryOverTest, NewWindowRequestsFromPages) {
  TabStripModel* tabs = browser()->tab_strip_model();
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), HttpUrl("a.test", "/vb/opener")));
  content::WebContents* opener = contents();
  // A second, unrelated tab to the right, so that "to the right of the
  // opener" differs from "at the end".
  chrome::AddTabAt(browser(), HttpUrl("z.test", "/title3.html"), -1, false);
  ASSERT_EQ(0, tabs->active_index());

  // The user follows the link (a click carries a user gesture).
  ui_test_utils::TabAddedWaiter added(browser());
  ASSERT_TRUE(
      content::ExecJs(opener, "document.getElementById('blank').click();"));
  added.Wait();
  EXPECT_EQ(1, tabs->active_index());
  content::WebContents* linked = tabs->GetWebContentsAt(1);
  EXPECT_TRUE(content::WaitForLoadStop(linked));
  EXPECT_EQ(HttpUrl("a.test", "/title2.html"), linked->GetLastCommittedURL());

  // A sign-in popup opened by a click posts a message to its opener.
  tabs->ActivateTabAt(0);
  ASSERT_TRUE(content::ExecJs(
      opener, "window.open('/vb/popup', 'dang-nhap', 'popup,width=400');"));
  EXPECT_EQ("đã đăng nhập",
            content::EvalJs(opener,
                            "new Promise(done => {"
                            "  const check = () => window.messages.length ?"
                            "      done(window.messages[0]) :"
                            "      setTimeout(check, 50);"
                            "  check();"
                            "})",
                            content::EXECUTE_SCRIPT_NO_USER_GESTURE));

  // window.open without a user gesture, on a page the user has not touched:
  // blocked, and the address bar shows the blocked-popup icon.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), HttpUrl("khong-cu-chi.test", "/vb/opener")));
  opener = contents();
  const size_t windows = GetAllBrowserWindowInterfaces().size();
  const int count = tabs->count();
  EXPECT_EQ(true, content::EvalJs(opener,
                                  "window.open('/title1.html') === null",
                                  content::EXECUTE_SCRIPT_NO_USER_GESTURE));
  EXPECT_EQ(count, tabs->count());
  EXPECT_EQ(windows, GetAllBrowserWindowInterfaces().size());
  ContentSettingImageView* popups =
      ContentSettingView(ContentSettingImageModel::ImageType::kPopups);
  ASSERT_TRUE(popups);
  EXPECT_TRUE(base::test::RunUntil([&] { return popups->GetVisible(); }));
}

// carry-over: navigation / History navigation controls # Back and forward,
//             # Fresh tab, # Stop loading, # Home
IN_PROC_BROWSER_TEST_F(CarryOverTest, HistoryNavigationControls) {
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), HttpUrl("a.test", "/title1.html"),
      WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  EXPECT_FALSE(chrome::CanGoBack(browser()));
  EXPECT_FALSE(chrome::CanGoForward(browser()));

  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title2.html")));
  EXPECT_TRUE(chrome::CanGoBack(browser()));
  content::TestNavigationObserver back(contents());
  chrome::GoBack(browser(), WindowOpenDisposition::CURRENT_TAB);
  back.Wait();
  EXPECT_EQ(HttpUrl("a.test", "/title1.html"),
            contents()->GetLastCommittedURL());
  EXPECT_TRUE(chrome::CanGoForward(browser()));

  // Stop: the button shows stop while the page loads, reload after.
  ReloadButton* reload = browser_view()->toolbar()->reload_button();
  ui_test_utils::NavigateToURLWithDisposition(
      browser(), HttpUrl("a.test", "/vb/hung"),
      WindowOpenDisposition::CURRENT_TAB, ui_test_utils::BROWSER_TEST_NO_WAIT);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return contents()->IsLoading() &&
           reload->GetVisibleMode() == ReloadButton::Mode::kStop;
  }));
  EXPECT_TRUE(chrome::IsCommandEnabled(browser(), IDC_STOP));
  chrome::Stop(browser());
  EXPECT_TRUE(base::test::RunUntil([&] {
    return !contents()->IsLoading() &&
           reload->GetVisibleMode() == ReloadButton::Mode::kReload;
  }));

  // Home goes to the home page.
  const GURL home = HttpUrl("home.test", "/title3.html");
  profile()->GetPrefs()->SetBoolean(prefs::kHomePageIsNewTabPage, false);
  profile()->GetPrefs()->SetString(prefs::kHomePage, home.spec());
  content::TestNavigationObserver home_load(contents());
  chrome::Home(browser(), WindowOpenDisposition::CURRENT_TAB);
  home_load.Wait();
  EXPECT_EQ(home, contents()->GetLastCommittedURL());
}

// Records whether the loading UI was shown each time a load starts.
class LoadingUiRecorder : public content::WebContentsObserver {
 public:
  explicit LoadingUiRecorder(content::WebContents* contents)
      : WebContentsObserver(contents) {}
  void DidStartLoading() override {
    shown_.push_back(web_contents()->ShouldShowLoadingUI());
  }
  const std::vector<bool>& shown() const { return shown_; }

 private:
  std::vector<bool> shown_;
};

// carry-over: navigation / Load state reporting # Loading indicator,
//             # Same-document navigation
IN_PROC_BROWSER_TEST_F(CarryOverTest, LoadStateReporting) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title1.html")));
  Tab* tab = browser_view()->horizontal_tab_strip_for_testing()->tab_at(0);
  EXPECT_EQ(tabs::TabNetworkState::kNone, tab->data().network_state);

  ui_test_utils::NavigateToURLWithDisposition(
      browser(), HttpUrl("a.test", "/vb/hung"),
      WindowOpenDisposition::CURRENT_TAB, ui_test_utils::BROWSER_TEST_NO_WAIT);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return tab->data().network_state != tabs::TabNetworkState::kNone;
  }));
  chrome::Stop(browser());
  EXPECT_TRUE(base::test::RunUntil([&] {
    return tab->data().network_state == tabs::TabNetworkState::kNone;
  }));

  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title2.html")));
  const bool could_go_back = chrome::CanGoBack(browser());
  LoadingUiRecorder recorder(contents());
  content::TestNavigationObserver same_document(contents());
  ASSERT_TRUE(
      content::ExecJs(contents(), "history.pushState({}, '', '/trang-moi');"));
  same_document.Wait();
  EXPECT_TRUE(same_document.last_navigation_succeeded());
  EXPECT_EQ("/trang-moi", contents()->GetLastCommittedURL().path());
  EXPECT_NE(std::u16string::npos, omnibox()->GetText().find(u"/trang-moi"));
  EXPECT_TRUE(chrome::CanGoBack(browser()));
  EXPECT_TRUE(could_go_back);
  for (bool shown : recorder.shown()) {
    EXPECT_FALSE(shown);
  }
  EXPECT_EQ(tabs::TabNetworkState::kNone, tab->data().network_state);

  ASSERT_TRUE(content::ExecJs(contents(), "location.hash = 'muc-2';"));
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return contents()->GetLastCommittedURL().ref() == "muc-2"; }));
  for (bool shown : recorder.shown()) {
    EXPECT_FALSE(shown);
  }
}

// carry-over: navigation / Navigation error pages # Error page cannot be
//             spoofed as success (and # Unknown host)
IN_PROC_BROWSER_TEST_F(CarryOverTest, ErrorPageKeepsAddressAndIsNotSecure) {
  const GURL missing = HttpsUrl("khong-ton-tai.test", "/title1.html");
  // The error page commits in place of the page.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), missing));
  EXPECT_TRUE(contents()->GetPrimaryMainFrame()->IsErrorDocument());
  EXPECT_EQ(missing, contents()->GetLastCommittedURL());
  EXPECT_NE(std::u16string::npos,
            omnibox()->GetText().find(u"khong-ton-tai.test"));
  EXPECT_NE(security_state::SECURE, SecurityLevel());
  const std::string text =
      content::EvalJs(contents(), "document.body.innerText").ExtractString();
  if (content::EvalJs(contents(), "navigator.onLine").ExtractBool()) {
    // "This site can't be reached", the name, and a Reload button.
    EXPECT_NE(std::string::npos, text.find("khong-ton-tai.test")) << text;
    EXPECT_EQ(true, content::EvalJs(
                        contents(),
                        "!!document.getElementById('reload-button')"));
  } else {
    // Without a network the offline page is shown instead (# Offline).
    LOG(INFO) << "no network: the offline error page";
    EXPECT_NE(std::string::npos, text.find("ERR_INTERNET_DISCONNECTED"))
        << text;
  }
}

// carry-over: navigation / Downloads before download management # File
//             download
IN_PROC_BROWSER_TEST_F(CarryOverTest, DownloadIsSavedAndNotOpened) {
  DownloadPrefs* download_prefs = DownloadPrefs::FromBrowserContext(profile());
  // The default (before this test's own folder): the user's Downloads folder.
  const base::Value* default_folder =
      profile()->GetPrefs()->GetDefaultPrefValue(
          prefs::kDownloadDefaultDirectory);
  ASSERT_TRUE(default_folder && default_folder->is_string());
  // The pref holds the path as UTF-8 on every platform.
  EXPECT_EQ(DownloadPrefs::GetDefaultDownloadDirectory().AsUTF8Unsafe(),
            default_folder->GetString());
  LOG(INFO) << "default download folder: " << default_folder->GetString();

  content::DownloadManager* manager = profile()->GetDownloadManager();
  content::DownloadTestObserverTerminal done(
      manager, 1,
      content::DownloadTestObserver::ON_DANGEROUS_DOWNLOAD_FAIL);
  ui_test_utils::NavigateToURLWithDisposition(
      browser(), HttpUrl("a.test", "/vb/download.txt"),
      WindowOpenDisposition::CURRENT_TAB, ui_test_utils::BROWSER_TEST_NO_WAIT);
  done.WaitForFinished();
  EXPECT_EQ(1u, done.NumDownloadsSeenInState(download::DownloadItem::COMPLETE));

  content::DownloadManager::DownloadVector items;
  manager->GetAllDownloads(&items);
  ASSERT_EQ(1u, items.size());
  download::DownloadItem* item = items[0];
  EXPECT_EQ(download_prefs->DownloadPath(),
            item->GetTargetFilePath().DirName());
  EXPECT_FALSE(item->GetOpenWhenComplete());
  EXPECT_FALSE(item->GetOpened());
  EXPECT_FALSE(item->ShouldOpenFileBasedOnExtension());
  EXPECT_FALSE(download_prefs->IsAutoOpenByUserUsed());
  base::ScopedAllowBlockingForTesting allow_blocking;
  EXPECT_TRUE(base::PathExists(item->GetTargetFilePath()));
}

// carry-over: navigation / Browser-owned script dialogs # Alert in background
//             tab, # Dialog shows origin
IN_PROC_BROWSER_TEST_F(CarryOverTest, ScriptDialogs) {
  SKIP_UNDER_HEADLESS();
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), HttpUrl("hop-thoai.test", "/title1.html")));
  content::WebContents* foreground = contents();
  auto* manager =
      javascript_dialogs::TabModalDialogManager::FromWebContents(foreground);
  base::RunLoop shown;
  manager->SetDialogShownCallbackForTesting(shown.QuitClosure());
  content::ExecuteScriptAsync(foreground,
                              "window.answer = confirm('Tiếp tục chứ?');");
  shown.Run();
  EXPECT_TRUE(manager->IsShowingDialogForTesting());
  LOG(INFO) << "confirm title: " << manager->GetDialogTitleForTesting();
  EXPECT_NE(std::u16string::npos,
            manager->GetDialogTitleForTesting().find(u"hop-thoai.test"));
  manager->ClickDialogButtonForTesting(true, std::u16string());
  EXPECT_EQ(true, content::EvalJs(foreground, "window.answer"));

  // An alert from a background tab waits until that tab is shown; the
  // active tab stays usable meanwhile.
  chrome::AddTabAt(browser(), HttpUrl("nen.test", "/title2.html"), -1, false);
  content::WebContents* background = browser()->tab_strip_model()->GetWebContentsAt(1);
  ASSERT_TRUE(content::WaitForLoadStop(background));
  auto* background_manager =
      javascript_dialogs::TabModalDialogManager::FromWebContents(background);
  base::RunLoop background_shown;
  background_manager->SetDialogShownCallbackForTesting(
      background_shown.QuitClosure());
  content::ExecuteScriptAsync(background, "alert('Thông báo từ tab nền');");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title2.html")));
  EXPECT_EQ(foreground, contents());
  EXPECT_FALSE(background_manager->IsShowingDialogForTesting());
  browser()->tab_strip_model()->ActivateTabAt(1);
  background_shown.Run();
  EXPECT_TRUE(background_manager->IsShowingDialogForTesting());
  EXPECT_NE(std::u16string::npos,
            background_manager->GetDialogTitleForTesting().find(u"nen.test"));
  background_manager->ClickDialogButtonForTesting(true, std::u16string());
}

// carry-over: omnibox / Input classification (the nine scenarios); omnibox /
//             Default scheme is HTTPS # Scheme-less public host; omnibox /
//             Search engine query construction # Vietnamese query encoding,
//             # Search engine changed
IN_PROC_BROWSER_TEST_F(CarryOverTest, AddressBarInputClassification) {
  TemplateURLService* engines =
      TemplateURLServiceFactory::GetForProfile(profile());
  search_test_utils::WaitForTemplateURLServiceToLoad(engines);
  const TemplateURL* engine = engines->GetDefaultSearchProvider();
  ASSERT_TRUE(engine);
  LOG(INFO) << "default search engine: " << engine->short_name();
  AutocompleteClassifier* classifier =
      AutocompleteClassifierFactory::GetForProfile(profile());

  auto classify = [&](const std::u16string& text) {
    AutocompleteMatch match;
    classifier->Classify(text, false, false,
                         metrics::OmniboxEventProto::OTHER, &match, nullptr);
    return match;
  };
  auto search_url = [&](const TemplateURL* t, const std::u16string& terms) {
    return GURL(t->url_ref().ReplaceSearchTerms(
        TemplateURLRef::SearchTermsArgs(terms), engines->search_terms_data()));
  };

  struct Case {
    std::u16string input;
    bool search;
    std::string url;  // for URLs
  };
  const Case kCases[] = {
      {u"vnexpress.net", false, "http://vnexpress.net/"},
      {u"thời tiết Hà Nội", true, ""},
      {u"weather", true, ""},
      {u"example.notarealtld", true, ""},
      {u"localhost:3000", false, "http://localhost:3000/"},
      {u"192.168.1.1", false, "http://192.168.1.1/"},
      {u"https://example.com/a b", false, "https://example.com/a%20b"},
      {u"tênmiền.vn", false, "http://xn--tnmin-hsa0954c.vn/"},
  };
  for (const Case& c : kCases) {
    SCOPED_TRACE(c.input);
    AutocompleteMatch match = classify(c.input);
    LOG(INFO) << c.input << " -> " << match.destination_url.spec()
              << " (type " << static_cast<int>(match.type) << ")";
    EXPECT_EQ(c.search, AutocompleteMatch::IsSearchType(match.type));
    if (c.search) {
      // The engine's search address with the text as typed as the terms
      // (the omnibox adds its own parameters, such as source=).
      std::u16string terms;
      EXPECT_TRUE(engine->ExtractSearchTermsFromURL(
          match.destination_url, engines->search_terms_data(), &terms));
      EXPECT_EQ(c.input, terms);
      EXPECT_EQ(search_url(engine, c.input).host(),
                match.destination_url.host());
    } else {
      EXPECT_EQ(GURL(c.url), match.destination_url);
    }
  }

  // The query is sent as UTF-8, percent-encoded: "phở bò".
  const GURL pho = classify(u"phở bò").destination_url;
  EXPECT_NE(std::string::npos, pho.spec().find("ph%E1%BB%9F")) << pho;
  EXPECT_NE(std::string::npos, pho.spec().find("b%C3%B2")) << pho;

  // After the user picks another engine, its template is used.
  TemplateURLData data;
  data.SetShortName(u"Tìm thử");
  data.SetKeyword(u"timthu");
  data.SetURL("https://tim.example/?q={searchTerms}");
  TemplateURL* other = engines->Add(std::make_unique<TemplateURL>(data));
  ASSERT_TRUE(other);
  engines->SetUserSelectedDefaultSearchProvider(other);
  const GURL other_url = classify(u"phở bò").destination_url;
  EXPECT_EQ("tim.example", other_url.host());
  std::u16string other_terms;
  EXPECT_TRUE(other->ExtractSearchTermsFromURL(
      other_url, engines->search_terms_data(), &other_terms));
  EXPECT_EQ(u"phở bò", other_terms);

  // A scheme-less public host typed and submitted loads over HTTPS (the
  // upgrade goes to the test HTTPS server).
  ui_test_utils::SendToOmniboxAndSubmit(browser(), "vnexpress.net/title1.html");
  EXPECT_TRUE(content::WaitForLoadStop(contents()));
  EXPECT_EQ("https", contents()->GetLastCommittedURL().scheme());
  EXPECT_EQ("vnexpress.net", contents()->GetLastCommittedURL().host());

  // An internationalized name loads under its punycode form and shows in
  // Unicode; a name that mixes Latin and Cyrillic letters shows as punycode.
  const GURL idn = HttpsUrl("tênmiền.vn", "/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), idn));
  EXPECT_EQ("xn--tnmin-hsa0954c.vn", contents()->GetLastCommittedURL().host());
  EXPECT_NE(std::u16string::npos, omnibox()->GetText().find(u"tênmiền.vn"))
      << omnibox()->GetText();
  const GURL mixed = HttpsUrl("vietcombаnk.com", "/title1.html");  // Cyrillic а
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), mixed));
  EXPECT_NE(std::u16string::npos, omnibox()->GetText().find(u"xn--"))
      << omnibox()->GetText();
}

// carry-over: omnibox / Omnibox display # Pending navigation does not spoof
// (# Display emphasis: OmniboxViewViewsTest.Emphasis in unit_tests)
IN_PROC_BROWSER_TEST_F(CarryOverTest, AddressBarDisplay) {
  const GURL page = HttpsUrl("accounts.example.com.vn", "/title1.html?x=1");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), page));
  const std::u16string text = omnibox()->GetText();
  LOG(INFO) << "address bar: " << text;
  EXPECT_NE(std::u16string::npos, text.find(u"accounts.example.com.vn"));

  // A navigation the page starts to another site does not change the address
  // bar before it commits.
  const GURL other = HttpsUrl("khac.test", "/vb/hung");
  content::TestNavigationManager pending(contents(), other);
  ASSERT_TRUE(content::ExecJs(contents(),
                              "location.href = '" + other.spec() + "';"));
  ASSERT_TRUE(pending.WaitForRequestStart());
  EXPECT_NE(std::u16string::npos,
            omnibox()->GetText().find(u"accounts.example.com.vn"));
  EXPECT_EQ(std::u16string::npos, omnibox()->GetText().find(u"khac.test"));
}

// carry-over: browsing-history / Delete history # Delete last hour, # Deleted
//             entry not suggested, # Deleted text not recoverable from search
//             index; browsing-history / Engine browsing data cleared with
//             history # Clear cookies with history
IN_PROC_BROWSER_TEST_F(CarryOverTest, DeletingHistory) {
  ui_test_utils::WaitForHistoryToLoad(history());
  const base::Time now = base::Time::Now();
  const GURL recent("https://gan-day.test/trang");
  const GURL yesterday("https://hom-qua.test/trang");
  history()->AddPage(recent, now - base::Minutes(30), history::SOURCE_BROWSED);
  history()->AddPage(yesterday, now - base::Days(1), history::SOURCE_BROWSED);

  // "Delete browsing data", last hour: what the dialog asks the remover for.
  RemoveBrowsingData(chrome_browsing_data_remover::DATA_TYPE_HISTORY,
                     now - base::Hours(1));
  std::vector<GURL> left = SearchHistory(u"");
  EXPECT_FALSE(std::ranges::contains(left, recent));
  EXPECT_TRUE(std::ranges::contains(left, yesterday));

  // A site's visits deleted: no longer suggested, and its title's words no
  // longer found.
  const GURL example("http://example.com/");
  history()->AddPage(example, now - base::Minutes(5), history::SOURCE_BROWSED);
  history()->SetPageTitle(example, u"Trang mẫu xyzzyvietbrowser");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title1.html")));
  EXPECT_TRUE(base::test::RunUntil([&] {
    return std::ranges::contains(Suggestions(u"exam"), example);
  }));
  EXPECT_TRUE(std::ranges::contains(SearchHistory(u"xyzzyvietbrowser"), example));
  base::RunLoop deleted;
  base::CancelableTaskTracker tracker;
  history()->DeleteURLs({example});
  history()->FlushForTest(deleted.QuitClosure());
  deleted.Run();
  EXPECT_FALSE(std::ranges::contains(Suggestions(u"exam"), example));
  EXPECT_TRUE(SearchHistory(u"xyzzyvietbrowser").empty());

  // All time, with cookies: a site that set a cookie no longer has it.
  const GURL site = HttpUrl("dang-nhap.test", "/title1.html");
  ASSERT_TRUE(content::SetCookie(profile(), site, "phien=da-dang-nhap"));
  EXPECT_EQ("phien=da-dang-nhap", content::GetCookies(profile(), site));
  RemoveBrowsingData(chrome_browsing_data_remover::DATA_TYPE_HISTORY |
                         content::BrowsingDataRemover::DATA_TYPE_COOKIES,
                     base::Time());
  EXPECT_EQ("", content::GetCookies(profile(), site));
  EXPECT_TRUE(SearchHistory(u"").empty());
}

// carry-over: browsing-history / Delete history, "all visits to a site".
// Chromium's history page has no "delete this site" action. The nearest
// steps, "More from this site", select all and delete, delete only the
// entries the page has loaded, the first 150: with 200 visits, 50 stay. The
// claim fails, so the row is in "customize" (requirements-carry-over.md).
// This test still records those steps of Chromium's, which VietBrowser keeps
// as they are. VietBrowser's own action, "Delete all from this site" (patch
// 0031), leaves none; history_site_deletion_browsertest.cc tests it.
IN_PROC_BROWSER_TEST_F(CarryOverTest, SiteDeletionFromHistoryPageLeavesVisits) {
  SKIP_UNDER_HEADLESS();
  ui_test_utils::WaitForHistoryToLoad(history());
  const base::Time now = base::Time::Now();
  constexpr int kVisits = 200;
  for (int i = 0; i < kVisits; ++i) {
    const GURL url(base::StringPrintf("https://nhieu-trang.test/trang-%d", i));
    history()->AddPage(url, now - base::Minutes(i + 1),
                       history::SOURCE_BROWSED);
    history()->SetPageTitle(url, base::UTF8ToUTF16(
                                     base::StringPrintf("Trang số %d", i)));
  }
  history()->AddPage(GURL("https://khac.test/"), now - base::Minutes(300),
                     history::SOURCE_BROWSED);
  ASSERT_EQ(static_cast<size_t>(kVisits) + 1, SearchHistory(u"").size());

  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://history/")));
  // The page's own steps: the item's menu, "More from this site", then
  // select all and delete, confirmed in the dialog.
  const std::string result = content::EvalJs(contents(), R"(
    (async () => {
      const wait = async (test) => {
        for (let i = 0; i < 200; i++) {
          const value = test();
          if (value) return value;
          await new Promise(r => setTimeout(r, 50));
        }
        throw new Error('timed out');
      };
      const app = document.querySelector('history-app');
      const list = await wait(() =>
          app.shadowRoot.querySelector('history-list'));
      const item = await wait(() => Array.from(
          list.shadowRoot.querySelectorAll('history-item')).find(
              i => i.item && i.item.domain === 'nhieu-trang.test'));
      item.shadowRoot.querySelector('#menuButton').click();
      const more = await wait(() =>
          list.shadowRoot.querySelector('#menuMoreButton'));
      more.click();
      await wait(() => list.queryState && !list.queryState.querying &&
          list.queryState.searchTerm.startsWith('host:') &&
          list.historyData_.length > 0);
      const loaded = list.historyData_.length;
      app.selectOrUnselectAll();
      const selected = list.getSelectedItemCount();
      list.deleteSelectedWithPrompt();
      const confirm = await wait(() =>
          list.shadowRoot.querySelector('cr-dialog .action-button'));
      confirm.click();
      await wait(() => list.getSelectedItemCount() === 0);
      return JSON.stringify({loaded, selected});
    })())").ExtractString();
  LOG(INFO) << "history page: " << result;

  // What history holds for the site afterwards.
  base::RunLoop flushed;
  history()->FlushForTest(flushed.QuitClosure());
  flushed.Run();
  int left = 0;
  for (const GURL& url : SearchHistory(u"")) {
    if (url.host() == "nhieu-trang.test") {
      ++left;
    }
  }
  LOG(INFO) << "visits to the site left after deleting it: " << left;
  EXPECT_EQ(R"({"loaded":150,"selected":150})", result);
  EXPECT_EQ(kVisits - 150, left) << result;
}

class CarryOverVietnameseTest : public CarryOverTest {
 public:
  CarryOverVietnameseTest() : CarryOverTest("vi") {}
};

// carry-over: browsing-history / History page # Grouped listing;
//             localization / Locale-aware formatting # Vietnamese date
IN_PROC_BROWSER_TEST_F(CarryOverVietnameseTest, HistoryGroupedByDayInVietnamese) {
  SKIP_UNDER_HEADLESS();
  ASSERT_EQ("vi", g_browser_process->GetApplicationLocale());
  ui_test_utils::WaitForHistoryToLoad(history());
  const base::Time now = base::Time::Now();
  // Noon of today and of yesterday, so that both stay on their own day.
  const base::Time today = now.LocalMidnight() + base::Hours(12) <= now
                               ? now.LocalMidnight() + base::Hours(12)
                               : now - base::Minutes(1);
  const base::Time yesterday = now.LocalMidnight() - base::Hours(12);
  history()->AddPage(GURL("https://hom-nay.test/"), today,
                     history::SOURCE_BROWSED);
  history()->SetPageTitle(GURL("https://hom-nay.test/"), u"Hôm nay đọc");
  history()->AddPage(GURL("https://hom-qua.test/"), yesterday,
                     history::SOURCE_BROWSED);
  history()->SetPageTitle(GURL("https://hom-qua.test/"), u"Hôm qua đọc");

  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://history/")));
  const std::string headings = content::EvalJs(contents(), R"(
    (async () => {
      for (let i = 0; i < 200; i++) {
        const app = document.querySelector('history-app');
        const list = app && app.shadowRoot.querySelector('history-list');
        const items = list ?
            Array.from(list.shadowRoot.querySelectorAll('history-item')) : [];
        if (items.length >= 2) {
          return items.map(item => {
            const heading = item.shadowRoot.querySelector('#date-accessed');
            return item.item.title + ' | ' +
                (heading ? heading.innerText.trim() : '');
          }).join('\n');
        }
        await new Promise(r => setTimeout(r, 50));
      }
      return 'no items';
    })())").ExtractString();
  LOG(INFO) << "history page headings:\n" << headings;
  // Newest first, under Vietnamese day headings with Vietnamese dates.
  const size_t today_line = headings.find("Hôm nay đọc | Hôm nay");
  const size_t yesterday_line = headings.find("Hôm qua đọc | Hôm qua");
  EXPECT_NE(std::string::npos, today_line) << headings;
  EXPECT_NE(std::string::npos, yesterday_line) << headings;
  EXPECT_LT(today_line, yesterday_line);
  EXPECT_NE(std::string::npos, headings.find("tháng")) << headings;
}

// carry-over: browser-settings / Typed settings with defaults # Default on
//             first run
IN_PROC_BROWSER_TEST_F(CarryOverTest, DefaultsOnFirstRun) {
  PrefService* prefs = profile()->GetPrefs();
  for (const char* name : {prefs::kHomePage, prefs::kShowHomeButton,
                           prefs::kHomePageIsNewTabPage}) {
    SCOPED_TRACE(name);
    const PrefService::Preference* pref = prefs->FindPreference(name);
    ASSERT_TRUE(pref);
    EXPECT_TRUE(pref->IsDefaultValue());
  }
  TemplateURLService* engines =
      TemplateURLServiceFactory::GetForProfile(profile());
  search_test_utils::WaitForTemplateURLServiceToLoad(engines);
  const TemplateURL* engine = engines->GetDefaultSearchProvider();
  ASSERT_TRUE(engine);
  EXPECT_GT(engine->prepopulate_id(), 0);  // from the built-in list
}

// carry-over: browser-settings / Persistence and change notification
//             # Survives restart (and changes reach every window)
IN_PROC_BROWSER_TEST_F(CarryOverTest, PRE_SettingsSurviveRestart) {
  BrowserWindowInterface* second = OpenWindow(
      base::BindLambdaForTesting([&] { chrome::NewWindow(browser()); }));
  ASSERT_TRUE(second);
  PrefService* prefs = profile()->GetPrefs();
  prefs->SetBoolean(prefs::kHomePageIsNewTabPage, false);
  prefs->SetString(prefs::kHomePage, "https://nha.test/");
  prefs->SetBoolean(prefs::kShowHomeButton, true);
  for (BrowserWindowInterface* window : {static_cast<BrowserWindowInterface*>(browser()), second}) {
    BrowserView* view = BrowserView::GetBrowserViewForBrowser(window);
    EXPECT_TRUE(base::test::RunUntil(
        [&] { return view->toolbar()->home_button()->GetVisible(); }));
  }
}
IN_PROC_BROWSER_TEST_F(CarryOverTest, SettingsSurviveRestart) {
  PrefService* prefs = profile()->GetPrefs();
  EXPECT_EQ("https://nha.test/", prefs->GetString(prefs::kHomePage));
  EXPECT_FALSE(prefs->GetBoolean(prefs::kHomePageIsNewTabPage));
  EXPECT_TRUE(prefs->GetBoolean(prefs::kShowHomeButton));
  EXPECT_TRUE(browser_view()->toolbar()->home_button()->GetVisible());
}

// The profile's Preferences file is replaced before the browser starts.
class CarryOverPreferencesFileTest : public CarryOverTest {
 public:
  explicit CarryOverPreferencesFileTest(std::string contents)
      : contents_(std::move(contents)) {}

  bool SetUpUserDataDirectory() override {
    base::FilePath user_data;
    if (!base::PathService::Get(chrome::DIR_USER_DATA, &user_data)) {
      return false;
    }
    const base::FilePath profile = user_data.AppendASCII("Default");
    return base::CreateDirectory(profile) &&
           base::WriteFile(profile.AppendASCII("Preferences"), contents_);
  }

 protected:
  base::FilePath PreferencesFile() {
    return profile()->GetPath().AppendASCII("Preferences");
  }

 private:
  const std::string contents_;
};

class CarryOverCorruptPreferencesTest : public CarryOverPreferencesFileTest {
 public:
  CarryOverCorruptPreferencesTest()
      : CarryOverPreferencesFileTest("{ \"homepage\": \"https://") {}

  // The browser tells the user about the unreadable file in a message box
  // (ProfileErrorBrowserTest checks it). With no browser window yet, Windows
  // shows it as a native message box, which waits for a click and would
  // stop the test; --noerrdialogs leaves it out.
  void SetUpCommandLine(base::CommandLine* command_line) override {
    CarryOverPreferencesFileTest::SetUpCommandLine(command_line);
    command_line->AppendSwitch(switches::kNoErrorDialogs);
  }
};

// carry-over: browser-settings / Settings file resilience # Corrupted
//             settings (the backup and the defaults; the notice is
//             ProfileErrorBrowserTest.CorruptedProfile)
IN_PROC_BROWSER_TEST_F(CarryOverCorruptPreferencesTest,
                       CorruptFileIsSetAsideAndDefaultsUsed) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  const base::FilePath bad =
      PreferencesFile().AddExtensionASCII("bad");
  EXPECT_TRUE(base::PathExists(bad));
  std::string kept;
  ASSERT_TRUE(base::ReadFileToString(bad, &kept));
  EXPECT_EQ("{ \"homepage\": \"https://", kept);
  EXPECT_TRUE(
      profile()->GetPrefs()->FindPreference(prefs::kHomePage)->IsDefaultValue());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title1.html")));
}

class CarryOverUnknownPreferenceTest : public CarryOverPreferencesFileTest {
 public:
  CarryOverUnknownPreferenceTest()
      : CarryOverPreferencesFileTest(
            "{\"vietbrowser_future\": {\"tinh_nang_moi\": 7}}") {}
};

// carry-over: browser-settings / Settings file resilience # Settings from
//             newer version
// The browser writes a setting of its own to the file. Not the home page:
// on Windows the home page is a protected setting, kept in the "Secure
// Preferences" file instead.
IN_PROC_BROWSER_TEST_F(CarryOverUnknownPreferenceTest, UnknownKeyIsKept) {
  PrefService* prefs = profile()->GetPrefs();
  prefs->SetString(language::prefs::kAcceptLanguages, "fr-FR,vi-VN");
  base::RunLoop written;
  prefs->CommitPendingWrite(written.QuitClosure());
  written.Run();
  base::ScopedAllowBlockingForTesting allow_blocking;
  std::string file;
  ASSERT_TRUE(base::ReadFileToString(PreferencesFile(), &file));
  std::optional<base::Value> parsed = base::JSONReader::Read(file, base::JSON_PARSE_RFC);
  ASSERT_TRUE(parsed && parsed->is_dict());
  EXPECT_EQ(7, parsed->GetDict().FindIntByDottedPath(
                   "vietbrowser_future.tinh_nang_moi"));
  EXPECT_NE(std::string::npos, file.find("fr-FR,vi-VN"));
}

// carry-over: connection-security / Security state indicator # Valid HTTPS,
//             # Plain HTTP, # Mixed content downgrade, # Pending navigation
IN_PROC_BROWSER_TEST_F(CarryOverTest, SecurityStateIndicator) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpsUrl("a.test", "/title1.html")));
  EXPECT_EQ(security_state::SECURE, SecurityLevel());

  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title1.html")));
  EXPECT_EQ(security_state::WARNING, SecurityLevel());
  const std::u16string chip =
      browser_view()->GetLocationBarView()->location_icon_view()->GetText();
  LOG(INFO) << "HTTP page chip: " << chip;
  EXPECT_EQ(u"Not secure", chip);

  // An image over HTTP on an HTTPS page. By default Chromium loads it over
  // HTTPS instead, and the page stays secure.
  const auto image_loaded = [&] {
    return content::EvalJs(contents(),
                           "new Promise(done => {"
                           "  const i = document.getElementById('i');"
                           "  if (i.complete) done(i.naturalWidth > 0);"
                           "  i.onload = () => done(true);"
                           "  i.onerror = () => done(false);"
                           "})");
  };
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), HttpsUrl("a.test", "/vb/mixed-image?upgrade")));
  EXPECT_EQ(true, image_loaded());
  EXPECT_EQ(security_state::SECURE, SecurityLevel());
  const GURL mixed = HttpsUrl("a.test", "/vb/mixed-image");
  // With insecure content allowed for the site, the image loads over HTTP and
  // the page is no longer shown as secure.
  HostContentSettingsMapFactory::GetForProfile(profile())
      ->SetContentSettingDefaultScope(mixed, GURL(),
                                      ContentSettingsType::MIXEDSCRIPT,
                                      CONTENT_SETTING_ALLOW);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), mixed));
  EXPECT_EQ(true, image_loaded());
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return SecurityLevel() != security_state::SECURE; }));
  LOG(INFO) << "with an HTTP image displayed: " << SecurityLevel();

  // A secure page starts going to an HTTP page: the indicator changes only
  // when that page commits.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpsUrl("b.test", "/title1.html")));
  ASSERT_EQ(security_state::SECURE, SecurityLevel());
  const GURL insecure = HttpUrl("b.test", "/title2.html");
  content::TestNavigationManager pending(contents(), insecure);
  ASSERT_TRUE(content::ExecJs(contents(),
                              "location.href = '" + insecure.spec() + "';"));
  ASSERT_TRUE(pending.WaitForResponse());
  EXPECT_EQ(security_state::SECURE, SecurityLevel());
  ASSERT_TRUE(pending.WaitForNavigationFinished());
  EXPECT_EQ(security_state::WARNING, SecurityLevel());
}

// carry-over: site-permissions / Denied permission indicator # Indicator
//             after denial, # Indicator cleared on navigation
IN_PROC_BROWSER_TEST_F(CarryOverTest, BlockedLocationIndicator) {
  const GURL page = HttpsUrl("vi-tri.test", "/vb/geolocation");
  HostContentSettingsMapFactory::GetForProfile(profile())
      ->SetContentSettingDefaultScope(page, page,
                                      ContentSettingsType::GEOLOCATION,
                                      CONTENT_SETTING_BLOCK);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), page));
  EXPECT_EQ("denied:1",
            content::EvalJs(contents(),
                            "new Promise(done =>"
                            "  navigator.geolocation.getCurrentPosition("
                            "    () => done('allowed'),"
                            "    e => done('denied:' + e.code)))"));
  ContentSettingImageView* location =
      ContentSettingView(ContentSettingImageModel::ImageType::kGeolocation);
  ASSERT_TRUE(location);
  EXPECT_TRUE(base::test::RunUntil([&] { return location->GetVisible(); }));

  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), HttpsUrl("trang-khac.test", "/title1.html")));
  EXPECT_TRUE(base::test::RunUntil([&] { return !location->GetVisible(); }));
}

// carry-over: site-permissions / Permissions never granted by web content
//             # Page simulates click on prompt
IN_PROC_BROWSER_TEST_F(CarryOverTest, PageCannotClickThePermissionPrompt) {
  SKIP_UNDER_HEADLESS();
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), HttpsUrl("thong-bao.test", "/title1.html")));
  auto* requests =
      permissions::PermissionRequestManager::FromWebContents(contents());
  requests->set_auto_response_for_test(
      permissions::PermissionRequestManager::NONE);
  content::ExecuteScriptAsync(contents(),
                              "window.answer = 'pending';"
                              "Notification.requestPermission().then("
                              "  a => window.answer = a);");
  EXPECT_TRUE(
      base::test::RunUntil([&] { return requests->IsRequestInProgress(); }));
  // The page clicks everywhere it can, and presses Enter.
  ASSERT_TRUE(content::ExecJs(contents(), R"(
      for (let x = 0; x < innerWidth; x += 20) {
        for (let y = 0; y < innerHeight; y += 20) {
          const target = document.elementFromPoint(x, y) || document.body;
          target.dispatchEvent(new MouseEvent('click', {
              bubbles: true, clientX: x, clientY: y}));
        }
      }
      document.dispatchEvent(new KeyboardEvent('keydown', {key: 'Enter'}));
      true;)",
                              content::EXECUTE_SCRIPT_NO_USER_GESTURE));
  EXPECT_TRUE(requests->IsRequestInProgress());
  EXPECT_EQ("pending", content::EvalJs(contents(), "window.answer"));
  EXPECT_EQ("default", content::EvalJs(contents(), "Notification.permission"));
  EXPECT_NE(CONTENT_SETTING_ALLOW,
            HostContentSettingsMapFactory::GetForProfile(profile())
                ->GetContentSetting(contents()->GetLastCommittedURL(),
                                    contents()->GetLastCommittedURL(),
                                    ContentSettingsType::NOTIFICATIONS));
  requests->Dismiss(/*prompt_options=*/std::monostate());
}

// carry-over: accessibility / Keyboard operability # Focus to content and
//             back, # Tab strip by keyboard
IN_PROC_BROWSER_TEST_F(CarryOverTest, KeyboardOperability) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           HttpUrl("a.test", "/title1.html")));
  chrome::AddTabAt(browser(), HttpUrl("b.test", "/title2.html"), -1, false);
  ASSERT_TRUE(content::WaitForLoadStop(
      browser()->tab_strip_model()->GetWebContentsAt(1)));
  browser_view()->GetWidget()->Activate();
  views::FocusManager* focus = browser_view()->GetFocusManager();
  TabStrip* tab_strip = browser_view()->horizontal_tab_strip_for_testing();

  auto where = [&]() -> std::string {
    views::View* view = focus->GetFocusedView();
    if (!view) {
      return "none";
    }
    if (tab_strip->Contains(view)) {
      return "tab strip";
    }
    if (browser_view()->contents_web_view_for_testing()->Contains(view)) {
      return "web content";
    }
    if (browser_view()->toolbar()->Contains(view)) {
      return "toolbar";
    }
    return "other";
  };

  // F6 from the address bar visits the toolbar, the tab strip and the web
  // content, and comes back.
  chrome::FocusLocationBar(browser());
  ASSERT_EQ("toolbar", where());
  std::set<std::string> visited;
  std::string order = where();
  for (int i = 0; i < 6; ++i) {
    chrome::FocusNextPane(browser());
    visited.insert(where());
    order += " > " + where();
  }
  LOG(INFO) << "F6 order: " << order;
  EXPECT_TRUE(visited.contains("tab strip")) << order;
  EXPECT_TRUE(visited.contains("web content")) << order;
  EXPECT_TRUE(visited.contains("toolbar")) << order;

  // In the tab strip, an arrow key moves to the next tab and Enter
  // activates it. Keys go through the window, as typed keys do.
  chrome::FocusLocationBar(browser());
  for (int i = 0; i < 6 && where() != "tab strip"; ++i) {
    chrome::FocusNextPane(browser());
  }
  ASSERT_EQ("tab strip", where());
  Tab* first = tab_strip->tab_at(0);
  Tab* second = tab_strip->tab_at(1);
  if (focus->GetFocusedView() != first) {
    first->RequestFocus();
  }
  ASSERT_EQ(first, focus->GetFocusedView());
  auto press = [&](ui::KeyboardCode key) {
    ui::KeyEvent down(ui::EventType::kKeyPressed, key, ui::EF_NONE);
    browser_view()->GetWidget()->OnKeyEvent(&down);
    ui::KeyEvent up(ui::EventType::kKeyReleased, key, ui::EF_NONE);
    browser_view()->GetWidget()->OnKeyEvent(&up);
  };
  auto name = [&](views::View* view) -> std::string {
    for (int i = 0; i < tab_strip->GetTabCount(); ++i) {
      if (view == tab_strip->tab_at(i)) {
        return base::StringPrintf("tab %d", i);
      }
      if (view == tab_strip->tab_at(i)->close_button()) {
        return base::StringPrintf("close button of tab %d", i);
      }
    }
    return view ? std::string(view->GetClassName()) : std::string("none");
  };
  std::string path = name(focus->GetFocusedView());
  for (int i = 0; i < 4 && focus->GetFocusedView() != second; ++i) {
    press(ui::VKEY_RIGHT);
    path += " > " + name(focus->GetFocusedView());
  }
  LOG(INFO) << "right arrow in the tab strip: " << path;
  EXPECT_EQ(second, focus->GetFocusedView()) << path;
  press(ui::VKEY_RETURN);
  EXPECT_EQ(1, browser()->tab_strip_model()->active_index());
  // The close button is reachable from the keyboard.
  EXPECT_EQ(views::View::FocusBehavior::ACCESSIBLE_ONLY,
            second->close_button()->GetFocusBehavior());
}

}  // namespace
}  // namespace vietbrowser

// VietBrowser's new-tab page (change add-new-tab-page). Task 3.1: which page a
// new tab opens, the overrides that are kept, search, the app tiles, the cards,
// and that the page makes no network request of its own. Task 4.1: its
// colours, font and focus outlines, and its text in Vietnamese and English.
//
// Every network request is logged and failed by a URL loader interceptor, so
// none reaches the network; requests to the embedded test server are let
// through. Where a test sees no request, a positive control shows that the
// same log sees the request that would otherwise be made.

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/environment.h"
#include "base/functional/bind.h"
#include "base/run_loop.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/lock.h"
#include "base/task/single_thread_task_runner.h"
#include "base/test/run_until.h"
#include "base/test/scoped_feature_list.h"
#include "base/test/scoped_run_loop_timeout.h"
#include "base/thread_annotations.h"
#include "base/time/time.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/search_engines/ui_thread_search_terms_data.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/location_bar/location_bar.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/omnibox/omnibox_view.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/search_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/policy/core/browser/browser_policy_connector.h"
#include "components/policy/core/common/mock_configuration_policy_provider.h"
#include "components/policy/core/common/policy_map.h"
#include "components/policy/core/common/policy_types.h"
#include "components/policy/policy_constants.h"
#include "components/search_engines/search_engine_type.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_service.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/hit_test_region_observer.h"
#include "content/public/test/navigation_handle_observer.h"
#include "content/public/test/test_navigation_observer.h"
#include "content/public/test/url_loader_interceptor.h"
#include "net/base/net_errors.h"
#include "net/base/url_util.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "ui/base/base_window.h"
#include "ui/events/keycodes/dom/dom_code.h"
#include "ui/events/keycodes/dom/dom_key.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/native_theme/mock_os_settings_provider.h"
#include "ui/native_theme/native_theme.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "vietbrowser/browser/new_tab/vietsoft_apps.h"
#include "vietbrowser/common/new_tab_page.h"

namespace vietbrowser {
namespace {

using ::testing::IsEmpty;

// How long a test waits for a request that must not come. The positive
// controls see their request within a second.
constexpr base::TimeDelta kQuietPeriod = base::Seconds(5);

// The address an administrator's NewTabPageLocation policy names in the
// tests. The request log answers it with a page of its own.
constexpr char kPolicyStartPage[] = "https://start.example.test/";
constexpr char kPolicyStartPageTitle[] = "Company start page";

// A search engine's new-tab address, which must receive no request.
constexpr char kEngineNewTabPage[] = "https://ntp.example.test/newtab";

// The incognito card's shortcut on this platform.
#if BUILDFLAG(IS_MAC)
constexpr char kIncognitoShortcut[] = "⌘ ⇧ N";
#else
constexpr char kIncognitoShortcut[] = "Ctrl + Shift + N";
#endif

// Lets the browser run for `period`.
void RunFor(base::TimeDelta period) {
  base::RunLoop run_loop;
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, run_loop.QuitClosure(), period);
  run_loop.Run();
}

// Logs the HTTP and HTTPS requests made while it exists, by the browser or by
// any page, and fails each one, so that nothing leaves the machine. Requests
// to the embedded test server are logged and let through, and the policy's
// start page is answered with a small page.
class NetworkRequestLog {
 public:
  struct Entry {
    GURL url;
    std::optional<url::Origin> initiator;
  };

  NetworkRequestLog()
      : interceptor_(std::make_unique<content::URLLoaderInterceptor>(
            base::BindRepeating(&NetworkRequestLog::Intercept,
                                base::Unretained(this)))) {}

  std::vector<Entry> Entries() const {
    base::AutoLock lock(lock_);
    return entries_;
  }

  size_t size() const { return Entries().size(); }

  // The URLs logged since the first `skip` requests.
  std::vector<std::string> UrlsSince(size_t skip) const {
    std::vector<std::string> urls;
    const std::vector<Entry> entries = Entries();
    for (size_t i = skip; i < entries.size(); ++i) {
      urls.push_back(entries[i].url.spec());
    }
    return urls;
  }

  // The URLs of the requests that `initiator` made.
  std::vector<std::string> UrlsFrom(const url::Origin& initiator) const {
    std::vector<std::string> urls;
    for (const Entry& entry : Entries()) {
      if (entry.initiator == initiator) {
        urls.push_back(entry.url.spec());
      }
    }
    return urls;
  }

  // The URLs of the requests to `host`.
  std::vector<std::string> UrlsTo(std::string_view host) const {
    std::vector<std::string> urls;
    for (const Entry& entry : Entries()) {
      if (entry.url.host() == host) {
        urls.push_back(entry.url.spec());
      }
    }
    return urls;
  }

  // True once a request to `host` is logged, false after `timeout`.
  bool WaitForRequestTo(std::string_view host,
                        base::TimeDelta timeout = base::Seconds(15)) {
    base::test::ScopedRunLoopTimeout scoped_timeout(FROM_HERE, timeout);
    return base::test::RunUntil([&] { return !UrlsTo(host).empty(); });
  }

 private:
  bool Intercept(content::URLLoaderInterceptor::RequestParams* params) {
    const GURL& url = params->url_request.url;
    if (!url.SchemeIsHTTPOrHTTPS()) {
      return false;
    }
    {
      base::AutoLock lock(lock_);
      entries_.push_back({url, params->url_request.request_initiator});
    }
    if (net::IsLocalhost(url)) {
      return false;  // The embedded test server.
    }
    if (url == GURL(kPolicyStartPage)) {
      content::URLLoaderInterceptor::WriteResponse(
          "HTTP/1.1 200 OK\nContent-Type: text/html; charset=utf-8\n\n",
          std::string("<title>") + kPolicyStartPageTitle + "</title>",
          params->client.get());
      return true;
    }
    params->client->OnComplete(
        network::URLLoaderCompletionStatus(net::ERR_CONNECTION_REFUSED));
    return true;
  }

  mutable base::Lock lock_;
  std::vector<Entry> entries_ GUARDED_BY(lock_);
  std::unique_ptr<content::URLLoaderInterceptor> interceptor_;
};

// Answers /search on the embedded test server, standing in for a search
// engine's results page, and /fetches, a page that loads an image from
// another site (the positive control of the request log).
std::unique_ptr<net::test_server::HttpResponse> HandleTestPages(
    const net::test_server::HttpRequest& request) {
  auto response = std::make_unique<net::test_server::BasicHttpResponse>();
  response->set_content_type("text/html; charset=utf-8");
  if (request.GetURL().path() == "/search") {
    response->set_content("<title>Results</title>");
    return response;
  }
  if (request.GetURL().path() == "/fetches") {
    response->set_content(
        "<title>Fetches</title>"
        "<img src='https://images.example.test/picture.png'>");
    return response;
  }
  return nullptr;
}

class NewTabPageTest : public InProcessBrowserTest {
 protected:
  void SetUpInProcessBrowserTestFixture() override {
    InProcessBrowserTest::SetUpInProcessBrowserTestFixture();
    provider_.SetDefaultReturns(
        /*is_initialization_complete_return=*/true,
        /*is_first_policy_load_complete_return=*/true);
    policy::PolicyMap policies;
    SetPolicies(policies);
    provider_.UpdateChromePolicy(policies);
    policy::BrowserPolicyConnector::SetPolicyProviderForTesting(&provider_);
    requests_ = std::make_unique<NetworkRequestLog>();
  }

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    embedded_test_server()->RegisterRequestHandler(
        base::BindRepeating(&HandleTestPages));
    ASSERT_TRUE(embedded_test_server()->Start());
  }

  void TearDownOnMainThread() override {
    requests_.reset();
    InProcessBrowserTest::TearDownOnMainThread();
  }

  // Policies set before the browser starts. None by default.
  virtual void SetPolicies(policy::PolicyMap& policies) {}

  static void SetPolicy(policy::PolicyMap& policies,
                        const char* name,
                        base::Value value) {
    policies.Set(name, policy::POLICY_LEVEL_MANDATORY,
                 policy::POLICY_SCOPE_USER, policy::POLICY_SOURCE_PLATFORM,
                 std::move(value), /*external_data_fetcher=*/nullptr);
  }

  // Opens a new tab in `window` as Ctrl+T does, and waits for its page to
  // load and to have a size. Under the headless platform a test window is only
  // as tall as its toolbar, which leaves the page no size, so that input
  // reaches no element: the window first gets the review captures' size.
  static content::WebContents* OpenNewTab(BrowserWindowInterface* window) {
    window->GetWindow()->SetBounds(gfx::Rect(0, 0, 1280, 860));
    content::WebContents& contents =
        chrome::NewTab(window, NewTabTypes::kNewTabCommand);
    EXPECT_TRUE(content::WaitForLoadStop(&contents));
    EXPECT_TRUE(base::test::RunUntil(
        [&] { return !contents.GetContainerBounds().IsEmpty(); }))
        << "the page has no size";
    return &contents;
  }
  content::WebContents* OpenNewTab() { return OpenNewTab(browser()); }

  // The address the page was served from. WebContents::GetLastCommittedURL()
  // gives the virtual address, chrome://newtab/ for every new-tab page.
  static GURL ServedURL(content::WebContents* contents) {
    return contents->GetPrimaryMainFrame()->GetLastCommittedURL();
  }

  static bool IsVietBrowserPage(content::WebContents* contents) {
    return ServedURL(contents) == GURL(kNewTabPageURL);
  }

  LocationBar* location_bar() {
    return BrowserView::GetBrowserViewForBrowser(browser())->GetLocationBar();
  }

  TemplateURLService* search_engines() {
    TemplateURLService* service =
        TemplateURLServiceFactory::GetForProfile(GetProfile());
    search_test_utils::WaitForTemplateURLServiceToLoad(service);
    return service;
  }

  // Adds a search engine whose results come from the embedded test server
  // and whose new-tab address is kEngineNewTabPage, and makes it the default.
  void UseTestSearchEngine() {
    TemplateURLData data;
    data.SetShortName(u"Test search");
    data.SetKeyword(u"search.test");
    data.SetURL(embedded_test_server()->base_url().spec() +
                "search?q={searchTerms}");
    data.new_tab_url = kEngineNewTabPage;
    TemplateURL* engine =
        search_engines()->Add(std::make_unique<TemplateURL>(data));
    ASSERT_TRUE(engine);
    search_engines()->SetUserSelectedDefaultSearchProvider(engine);
  }

  // Gives the page the keyboard focus, and waits until key presses reach it.
  // Under the headless platform the first key sent after the focus moves is
  // sometimes lost, even once the document has the focus, so Shift, which
  // changes nothing on the page, is pressed until the page sees a key.
  static void FocusPage(content::WebContents* contents) {
    contents->Focus();
    EXPECT_TRUE(base::test::RunUntil([&] {
      return content::EvalJs(contents, "document.hasFocus()") == true;
    })) << "the page did not get the focus";
    ASSERT_TRUE(content::ExecJs(
        contents,
        "window.keysSeen = 0;"
        "addEventListener('keydown', () => ++window.keysSeen, true);"));
    EXPECT_TRUE(base::test::RunUntil([&] {
      content::SimulateKeyPress(contents, ui::DomKey::SHIFT,
                                ui::DomCode::SHIFT_LEFT, ui::VKEY_SHIFT,
                                /*control=*/false, /*shift=*/false,
                                /*alt=*/false, /*command=*/false);
      content::RunUntilInputProcessed(
          contents->GetRenderWidgetHostView()->GetRenderWidgetHost());
      return content::EvalJs(contents, "window.keysSeen > 0") == true;
    })) << "no key reached the page";
  }

  // Presses `key` in `contents` and waits until the page has handled it.
  static void Press(content::WebContents* contents,
                    ui::DomKey key,
                    ui::DomCode code,
                    ui::KeyboardCode key_code) {
    content::SimulateKeyPress(contents, key, code, key_code, /*control=*/false,
                              /*shift=*/false, /*alt=*/false,
                              /*command=*/false);
    content::RunUntilInputProcessed(
        contents->GetRenderWidgetHostView()->GetRenderWidgetHost());
  }

  // Clicks the element with `id`, as the mouse does, once the page can be hit
  // there, and checks that the click reached it.
  static void Click(content::WebContents* contents, const std::string& id) {
    ASSERT_TRUE(content::ExecJs(
        contents,
        content::JsReplace("window.clicked = false;"
                           "const e = document.getElementById($1);"
                           "e.scrollIntoView({block: 'center'});"
                           "e.addEventListener('click', () => {"
                           "  window.clicked = true;"
                           "}, true);",
                           id)));
    content::WaitForHitTestData(contents->GetPrimaryMainFrame());
    content::SimulateMouseClickOrTapElementWithId(contents, id);
    EXPECT_TRUE(base::test::RunUntil([&] {
      return content::EvalJs(contents, "window.clicked") == true;
    })) << "the click did not reach #" << id;
  }

  // Moves through the page with the Tab key `presses` times from its start,
  // and returns what had the focus after each press: an element's id, or the
  // app of a tile.
  static std::string TabWalk(content::WebContents* contents, int presses) {
    FocusPage(contents);
    EXPECT_TRUE(content::ExecJs(contents, "document.activeElement.blur()"));
    std::vector<std::string> focused;
    for (int i = 0; i < presses; ++i) {
      Press(contents, ui::DomKey::TAB, ui::DomCode::TAB, ui::VKEY_TAB);
      focused.push_back(
          content::EvalJs(contents,
                          "(e => e.id || e.closest('[data-app]')?.dataset.app"
                          " || e.tagName)(document.activeElement)")
              .ExtractString());
    }
    return base::JoinString(focused, " ");
  }

  NetworkRequestLog& requests() { return *requests_; }

 private:
  testing::NiceMock<policy::MockConfigurationPolicyProvider> provider_;
  std::unique_ptr<NetworkRequestLog> requests_;
};

// --- Which page a new tab opens --------------------------------------------

// covers: new-tab-page/vietbrowsers-page-opens-in-a-new-tab#new-tab-with-google-as-the-search-engine
IN_PROC_BROWSER_TEST_F(NewTabPageTest, GoogleAsSearchEngineOpensOurPage) {
  const TemplateURL* engine = search_engines()->GetDefaultSearchProvider();
  ASSERT_TRUE(engine);
  ASSERT_EQ(engine->GetEngineType(UIThreadSearchTermsData()),
            SEARCH_ENGINE_GOOGLE);

  content::WebContents* page = OpenNewTab();
  EXPECT_TRUE(IsVietBrowserPage(page)) << ServedURL(page);
  EXPECT_NE(ServedURL(page).host(),
            chrome::kChromeUINewTabPageHost);
  EXPECT_EQ(page->GetVisibleURL(), GURL(chrome::kChromeUINewTabURL));
  EXPECT_EQ(location_bar()->GetOmniboxView()->GetText(), u"");
  EXPECT_TRUE(location_bar()->GetOmniboxController()->edit_model()->has_focus())
      << "the address bar does not have the focus";
}

// covers: new-tab-page/vietbrowsers-page-opens-in-a-new-tab#new-tab-with-another-search-engine
IN_PROC_BROWSER_TEST_F(NewTabPageTest, AnotherSearchEngineOpensOurPage) {
  UseTestSearchEngine();
  content::WebContents* page = OpenNewTab();
  EXPECT_TRUE(IsVietBrowserPage(page)) << ServedURL(page);
  RunFor(kQuietPeriod);
  EXPECT_THAT(requests().UrlsTo(GURL(kEngineNewTabPage).host()), IsEmpty());
}

// Positive control: with VietBrowser's page off, Chromium opens the search
// engine's new-tab address, and the log sees the request.
class ChromiumNewTabPageTest : public NewTabPageTest {
 public:
  ChromiumNewTabPageTest() {
    features_.InitAndDisableFeature(kVietBrowserNewTabPage);
  }

 private:
  base::test::ScopedFeatureList features_;
};

IN_PROC_BROWSER_TEST_F(ChromiumNewTabPageTest, SearchEngineNewTabIsRequested) {
  UseTestSearchEngine();
  chrome::NewTab(browser(), NewTabTypes::kNewTabCommand);
  EXPECT_TRUE(requests().WaitForRequestTo(GURL(kEngineNewTabPage).host()))
      << "no request to the search engine's new-tab address";
}

// --- Overrides that are kept -----------------------------------------------

class NewTabPageLocationPolicyTest : public NewTabPageTest {
 protected:
  void SetPolicies(policy::PolicyMap& policies) override {
    SetPolicy(policies, policy::key::kNewTabPageLocation,
              base::Value(kPolicyStartPage));
  }
};

// covers: new-tab-page/overrides-of-the-new-tab-page-are-kept#administrator-sets-the-new-tab-location
IN_PROC_BROWSER_TEST_F(NewTabPageLocationPolicyTest, PolicyPageIsShown) {
  content::WebContents* page = OpenNewTab();
  EXPECT_EQ(ServedURL(page), GURL(kPolicyStartPage));
  EXPECT_EQ(page->GetTitle(), base::UTF8ToUTF16(std::string_view(kPolicyStartPageTitle)));
}

// covers: new-tab-page/overrides-of-the-new-tab-page-are-kept#incognito-window
IN_PROC_BROWSER_TEST_F(NewTabPageTest, IncognitoWindowKeepsItsPage) {
  BrowserWindowInterface* incognito = CreateIncognitoBrowser();
  content::WebContents* page = OpenNewTab(incognito);
  EXPECT_TRUE(page->GetBrowserContext()->IsOffTheRecord());
  EXPECT_EQ(ServedURL(page), GURL(chrome::kChromeUINewTabURL));
  EXPECT_FALSE(IsVietBrowserPage(page));
}

// --- Search ----------------------------------------------------------------

class NewTabPageSearchTest : public NewTabPageTest {
 protected:
  // Types the search text into the page's box, then submits it with
  // `submit`, and returns the page the tab then shows.
  GURL Search(base::OnceCallback<void(content::WebContents*)> submit) {
    UseTestSearchEngine();
    content::WebContents* page = OpenNewTab();
    EXPECT_TRUE(IsVietBrowserPage(page));
    const int tabs = browser()->tab_strip_model()->count();
    FocusPage(page);
    EXPECT_TRUE(content::ExecJs(page,
                                "const q = document.getElementById('query');"
                                "q.focus(); q.value = 'phở hà nội';"));
    content::TestNavigationObserver navigation(page);
    std::move(submit).Run(page);
    navigation.Wait();
    EXPECT_EQ(browser()->tab_strip_model()->count(), tabs);
    EXPECT_EQ(browser()->tab_strip_model()->GetActiveWebContents(), page);
    return ServedURL(page);
  }

  // The search text in a results address of the test engine.
  static std::string SearchText(const GURL& results) {
    std::string text;
    EXPECT_TRUE(net::GetValueForKeyInQuery(results, "q", &text)) << results;
    return text;
  }
};

// covers: new-tab-page/search-from-the-new-tab-page#searching
IN_PROC_BROWSER_TEST_F(NewTabPageSearchTest, EnterSearches) {
  const GURL results = Search(base::BindOnce([](content::WebContents* page) {
    Press(page, ui::DomKey::ENTER, ui::DomCode::ENTER, ui::VKEY_RETURN);
  }));
  EXPECT_EQ(results.host(), embedded_test_server()->base_url().host());
  EXPECT_EQ(results.path(), "/search");
  EXPECT_EQ(SearchText(results), "phở hà nội");
}

// covers: new-tab-page/search-from-the-new-tab-page#searching
IN_PROC_BROWSER_TEST_F(NewTabPageSearchTest, ButtonSearches) {
  const GURL results = Search(base::BindOnce([](content::WebContents* page) {
    Click(page, "search-button");
  }));
  EXPECT_EQ(results.path(), "/search");
  EXPECT_EQ(SearchText(results), "phở hà nội");
}

// covers: new-tab-page/search-from-the-new-tab-page#typing-sends-nothing
IN_PROC_BROWSER_TEST_F(NewTabPageTest, TypingSendsNothing) {
  UseTestSearchEngine();
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  FocusPage(page);
  ASSERT_TRUE(
      content::ExecJs(page, "document.getElementById('query').focus()"));
  const size_t before = requests().size();
  for (char c : std::string_view("pho ha noi")) {
    Press(page, ui::DomKey::FromCharacter(c), ui::DomCode::NONE,
          ui::VKEY_UNKNOWN);
  }
  EXPECT_EQ(content::EvalJs(page, "document.getElementById('query').value"),
            "pho ha noi");
  RunFor(kQuietPeriod);
  EXPECT_THAT(requests().UrlsSince(before), IsEmpty());
  EXPECT_TRUE(IsVietBrowserPage(page));
}

class NewTabPageSearchOffTest : public NewTabPageTest {
 protected:
  void SetPolicies(policy::PolicyMap& policies) override {
    SetPolicy(policies, policy::key::kDefaultSearchProviderEnabled,
              base::Value(false));
  }
};

// covers: new-tab-page/search-from-the-new-tab-page#search-turned-off-by-policy
IN_PROC_BROWSER_TEST_F(NewTabPageSearchOffTest, NoSearchBox) {
  ASSERT_FALSE(search_engines()->GetDefaultSearchProvider());
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  EXPECT_EQ(content::EvalJs(page, "document.getElementById('search').hidden"),
            true);
  EXPECT_EQ(content::EvalJs(page,
                            "getComputedStyle(document.getElementById("
                            "'search')).display"),
            "none");
}

// --- App tiles -------------------------------------------------------------

constexpr char kTileApps[] =
    "[...document.querySelectorAll('#apps > li')]"
    ".map(t => t.dataset.app).join(' ')";
constexpr char kTileNames[] =
    "[...document.querySelectorAll('#apps .tile-name')]"
    ".map(n => n.textContent).join(' ')";
constexpr char kLoadedLogos[] =
    "(async () => {"
    "  const logos = [...document.querySelectorAll('#apps img')];"
    "  await Promise.all(logos.map(l => l.decode()));"
    "  return logos.filter(l => l.naturalWidth > 0)"
    "      .map(l => new URL(l.src).pathname).join(' ');"
    "})()";

// covers: new-tab-page/vietsoft-app-tiles#apps-not-yet-launched
IN_PROC_BROWSER_TEST_F(NewTabPageTest, AppsNotYetLaunched) {
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  EXPECT_EQ(content::EvalJs(page, kTileApps),
            "store vietmail vietcalendar vietword vietcell vietnotion");
  EXPECT_EQ(content::EvalJs(page, kTileNames),
            "Store VietMail VietCalendar VietWord VietCell VietNotion");
  EXPECT_EQ(content::EvalJs(page, kLoadedLogos),
            "/generated/logos/vietsoft-mark.svg /generated/logos/VietMail.svg "
            "/generated/logos/VietCalendar.svg /generated/logos/VietWord.svg "
            "/generated/logos/VietCell.svg /generated/logos/VietNotion.svg");
  EXPECT_EQ(content::EvalJs(page,
                            "[...document.querySelectorAll('#apps .tile-soon')]"
                            ".filter(s => s.textContent === 'Coming soon')"
                            ".length"),
            6);
  EXPECT_EQ(content::EvalJs(page, "document.querySelectorAll('#apps a').length"),
            0);
  // No tile takes the focus: the Tab key goes from the search button to the
  // incognito card.
  EXPECT_EQ(TabWalk(page, 3), "query search-button incognito");
}

class NewTabPageAppAddressTest : public NewTabPageTest {
 private:
  ScopedVietSoftAppsForTesting apps_{{
      {"store", "Store", "vietsoft-mark.svg", ""},
      {"vietmail", "VietMail", "VietMail.svg", "https://mail.example.test/"},
      {"vietcalendar", "VietCalendar", "VietCalendar.svg",
       "http://calendar.example.test/"},  // Not HTTPS: treated as empty.
      {"vietword", "VietWord", "VietWord.svg", ""},
      {"vietcell", "VietCell", "VietCell.svg", ""},
      {"vietnotion", "VietNotion", "VietNotion.svg", ""},
  }};
};

// covers: new-tab-page/vietsoft-app-tiles#app-with-an-address
IN_PROC_BROWSER_TEST_F(NewTabPageAppAddressTest, AppWithAnAddressIsALink) {
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  EXPECT_EQ(
      content::EvalJs(page,
                      "[...document.querySelectorAll('#apps a')]"
                      ".map(a => a.closest('li').dataset.app + '=' + a.href)"
                      ".join(' ')"),
      "vietmail=https://mail.example.test/");
  EXPECT_EQ(content::EvalJs(
                page, "!!document.querySelector('[data-app=vietmail] .tile-soon')"),
            false);
  EXPECT_EQ(content::EvalJs(
                page, "document.querySelectorAll('#apps .tile-soon').length"),
            5);
  EXPECT_EQ(TabWalk(page, 4), "query search-button vietmail incognito");
}

// --- Cards -----------------------------------------------------------------

// covers: new-tab-page/cards-state-only-what-is-true#cards-in-this-build
IN_PROC_BROWSER_TEST_F(NewTabPageTest, CardsInThisBuild) {
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  EXPECT_EQ(content::EvalJs(page,
                            "[...document.querySelectorAll('.card')]"
                            ".filter(c => getComputedStyle(c).display !== "
                            "'none').map(c => c.id).join(' ')"),
            "incognito device-data");
  EXPECT_EQ(content::EvalJs(page,
                            "document.querySelector('#device-data .card-text')"
                            ".textContent"),
            "Your bookmarks, passwords and settings stay on this device only.");
  const std::string text = base::ToLowerASCII(
      content::EvalJs(page, "document.body.innerText").ExtractString());
  for (const char* word : {"track", "sync", "đồng bộ", "theo dõi"}) {
    EXPECT_EQ(text.find(word), std::string::npos) << word << " in: " << text;
  }
}

// covers: new-tab-page/cards-state-only-what-is-true#opening-an-incognito-window-from-its-card
IN_PROC_BROWSER_TEST_F(NewTabPageTest, IncognitoCardOpensIncognitoWindow) {
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  // The window can open before the click is confirmed, so the observer is
  // created first.
  ui_test_utils::BrowserCreatedObserver window_created;
  Click(page, "incognito");
  BrowserWindowInterface* incognito = window_created.Wait();
  ASSERT_TRUE(incognito);
  EXPECT_TRUE(incognito->GetProfile()->IsOffTheRecord());
}

// covers: new-tab-page/cards-state-only-what-is-true#shortcut-shown-for-the-platform
IN_PROC_BROWSER_TEST_F(NewTabPageTest, ShortcutShownForThePlatform) {
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  EXPECT_EQ(content::EvalJs(
                page, "document.querySelector('#incognito .card-text').textContent"),
            kIncognitoShortcut);
}

// With incognito turned off by policy, the page does not offer it (design
// D6: a card states only what works).
class NewTabPageIncognitoOffTest : public NewTabPageTest {
 protected:
  void SetPolicies(policy::PolicyMap& policies) override {
    SetPolicy(policies, policy::key::kIncognitoModeAvailability,
              base::Value(1));  // Disabled.
  }
};

// covers: new-tab-page/cards-state-only-what-is-true#cards-in-this-build
IN_PROC_BROWSER_TEST_F(NewTabPageIncognitoOffTest, NoIncognitoCard) {
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  EXPECT_EQ(content::EvalJs(page,
                            "getComputedStyle(document.getElementById("
                            "'incognito')).display"),
            "none");
}

// --- No network request ----------------------------------------------------

// covers: new-tab-page/no-network-request-from-the-new-tab-page#opening-the-page
IN_PROC_BROWSER_TEST_F(NewTabPageTest, OpeningThePageMakesNoRequest) {
  const size_t before = requests().size();
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  EXPECT_EQ(content::EvalJs(page, kLoadedLogos).ExtractString().empty(), false);
  RunFor(kQuietPeriod);
  EXPECT_THAT(requests().UrlsSince(before), IsEmpty());
  EXPECT_THAT(requests().UrlsFrom(url::Origin::Create(GURL(kNewTabPageURL))),
              IsEmpty());
}

// Positive control: the log sees a page's request to another site, with the
// page as its initiator.
IN_PROC_BROWSER_TEST_F(NewTabPageTest, LogSeesAPagesRequests) {
  const GURL fetches = embedded_test_server()->GetURL("/fetches");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), fetches));
  EXPECT_TRUE(requests().WaitForRequestTo("images.example.test"));
  EXPECT_THAT(requests().UrlsFrom(url::Origin::Create(fetches)),
              ::testing::Contains("https://images.example.test/picture.png"));
}

// covers: new-tab-page/no-network-request-from-the-new-tab-page#strict-content-policy
IN_PROC_BROWSER_TEST_F(NewTabPageTest, StrictContentPolicy) {
  content::WebContents* tab =
      browser()->tab_strip_model()->GetActiveWebContents();
  content::NavigationHandleObserver navigation(tab, GURL(kNewTabPageURL));
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           GURL(chrome::kChromeUINewTabURL)));
  ASSERT_TRUE(navigation.has_committed());
  const std::string policy =
      navigation.GetNormalizedResponseHeader("content-security-policy");
  LOG(INFO) << "Content-Security-Policy: " << policy;
  EXPECT_NE(policy.find("default-src 'none'"), std::string::npos) << policy;
  EXPECT_NE(policy.find("connect-src 'none'"), std::string::npos) << policy;
  EXPECT_EQ(policy.find("unsafe-inline"), std::string::npos) << policy;
  EXPECT_EQ(policy.find("unsafe-eval"), std::string::npos) << policy;

  // The policy is enforced: a connection and an inline script are refused,
  // and no request leaves the page.
  const size_t before = requests().size();
  EXPECT_EQ(content::EvalJs(tab,
                            "fetch('https://connect.example.test/')"
                            ".then(() => 'connected', () => 'refused')"),
            "refused");
  EXPECT_EQ(content::EvalJs(tab,
                            "(() => {"
                            "  try {"
                            "    const s = document.createElement('script');"
                            "    s.textContent = 'window.inlineRan = true';"
                            "    document.body.append(s);"
                            "  } catch (e) {}"
                            "  return window.inlineRan === true;"
                            "})()"),
            false);
  EXPECT_THAT(requests().UrlsSince(before), IsEmpty());
}

// --- Style (task 4.1) -------------------------------------------------------
// The expected colours are VietSoft tokens from design/vietsoft/tokens.json,
// which fork/scripts/brand.py writes into the page's vietsoft_tokens.css: the
// page background (vs-bg), the heading text (vs-heading) and the focus ring
// (vs-ring), in light and dark mode.

struct PageColours {
  const char* background;
  const char* text;
  const char* ring;
};
constexpr PageColours kLightColours = {"rgb(245, 245, 247)", "rgb(29, 29, 31)",
                                       "rgb(67, 56, 202)"};
constexpr PageColours kDarkColours = {"rgb(0, 0, 0)", "rgb(245, 245, 247)",
                                      "rgb(165, 164, 247)"};

class NewTabPageStyleTest : public NewTabPageTest {
 protected:
  // Sets the system's colour scheme, which the browser follows by default,
  // and opens a new tab.
  content::WebContents* OpenNewTabIn(bool dark) {
    os_settings_.SetPreferredColorScheme(
        dark ? ui::NativeTheme::PreferredColorScheme::kDark
             : ui::NativeTheme::PreferredColorScheme::kLight);
    content::WebContents* page = OpenNewTab();
    EXPECT_TRUE(IsVietBrowserPage(page));
    EXPECT_EQ(content::EvalJs(
                  page, "matchMedia('(prefers-color-scheme: dark)').matches"),
              dark);
    return page;
  }

  // What has the focus after a Tab key press, and the outline that shows it:
  // the search box's outline is drawn around the whole box.
  static std::string FocusOutlineAfterTab(content::WebContents* page) {
    Press(page, ui::DomKey::TAB, ui::DomCode::TAB, ui::VKEY_TAB);
    return content::EvalJs(
               page,
               "(() => {"
               "  const e = document.activeElement;"
               "  const shown = e.id === 'query' ?"
               "      document.getElementById('search') : e;"
               "  const s = getComputedStyle(shown);"
               "  return `${e.id}: ${s.outlineStyle} ${s.outlineWidth} "
               "${s.outlineColor}`;"
               "})()")
        .ExtractString();
  }

 private:
  ui::MockOsSettingsProvider os_settings_;
};

// covers: new-tab-page/new-tab-page-in-vietsoft-style#light-and-dark-mode
IN_PROC_BROWSER_TEST_F(NewTabPageStyleTest, LightAndDarkMode) {
  for (const bool dark : {false, true}) {
    SCOPED_TRACE(dark ? "dark" : "light");
    const PageColours& colours = dark ? kDarkColours : kLightColours;
    content::WebContents* page = OpenNewTabIn(dark);
    EXPECT_EQ(
        content::EvalJs(page, "getComputedStyle(document.body).backgroundColor"),
        colours.background);
    EXPECT_EQ(content::EvalJs(page, "getComputedStyle(document.body).color"),
              colours.text);
  }
}

// covers: new-tab-page/new-tab-page-in-vietsoft-style#light-and-dark-mode
// The text is set in Be Vietnam Pro, including Vietnamese letters. A font
// check alone passes when no face matches, so the test also requires the
// faces for the letters to have loaded from the page.
IN_PROC_BROWSER_TEST_F(NewTabPageStyleTest, TextInBeVietnamPro) {
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  EXPECT_THAT(
      content::EvalJs(page, "getComputedStyle(document.body).fontFamily")
          .ExtractString(),
      ::testing::StartsWith("\"Be Vietnam Pro\""));
  EXPECT_EQ(content::EvalJs(
                page,
                "(async () => {"
                "  const font = '400 16px \"Be Vietnam Pro\"';"
                "  const faces = await document.fonts.load(font, 'ặữĐ');"
                "  return faces.length > 0 &&"
                "      faces.every(f => f.status === 'loaded') &&"
                "      document.fonts.check(font, 'ặữĐ');"
                "})()"),
            true);
}

// covers: new-tab-page/new-tab-page-in-vietsoft-style#keyboard-focus
IN_PROC_BROWSER_TEST_F(NewTabPageStyleTest, KeyboardFocusIsVisible) {
  for (const bool dark : {false, true}) {
    SCOPED_TRACE(dark ? "dark" : "light");
    const std::string ring = (dark ? kDarkColours : kLightColours).ring;
    content::WebContents* page = OpenNewTabIn(dark);
    FocusPage(page);
    ASSERT_TRUE(content::ExecJs(page, "document.activeElement.blur()"));
    EXPECT_EQ(FocusOutlineAfterTab(page), "query: solid 3px " + ring);
    EXPECT_EQ(FocusOutlineAfterTab(page), "search-button: solid 3px " + ring);
    EXPECT_EQ(FocusOutlineAfterTab(page), "incognito: solid 3px " + ring);
  }
}

// --- Languages (task 4.1) ----------------------------------------------------
// On Linux the interface language comes from the environment (LANGUAGE), as
// in ui_languages_browsertest.cc; on Windows and macOS it comes from the
// system, which task 5.2 checks by hand.

#if BUILDFLAG(IS_LINUX)
class NewTabPageLanguageTest : public NewTabPageTest {
 public:
  explicit NewTabPageLanguageTest(const char* language) {
    environment_->SetVar("LANGUAGE", language);
  }
  ~NewTabPageLanguageTest() override { environment_->UnSetVar("LANGUAGE"); }

 protected:
  static std::string Text(content::WebContents* page, const char* selector) {
    return content::EvalJs(page, std::string("document.querySelector('") +
                                     selector + "').textContent")
        .ExtractString();
  }

 private:
  std::unique_ptr<base::Environment> environment_ = base::Environment::Create();
};

class NewTabPageVietnameseTest : public NewTabPageLanguageTest {
 public:
  NewTabPageVietnameseTest() : NewTabPageLanguageTest("vi") {}
};

// covers: new-tab-page/new-tab-page-in-vietnamese-and-english#vietnamese-interface
IN_PROC_BROWSER_TEST_F(NewTabPageVietnameseTest, VietnameseText) {
  ASSERT_EQ(g_browser_process->GetApplicationLocale(), "vi");
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  EXPECT_EQ(page->GetTitle(), u"Thẻ mới");
  EXPECT_EQ(content::EvalJs(page, "document.documentElement.lang"), "vi");
  EXPECT_EQ(Text(page, "#search-button"), "Tìm");
  EXPECT_EQ(content::EvalJs(page, "document.getElementById('query').placeholder"),
            "Tìm kiếm trên web");
  EXPECT_EQ(Text(page, "#incognito .card-title"), "Cửa sổ ẩn danh");
  EXPECT_EQ(Text(page, "#device-data .card-title"), "Dữ liệu trên thiết bị này");
  EXPECT_EQ(Text(page, "#apps .tile-soon"), "Sắp ra mắt");
}

class NewTabPageEnglishTest : public NewTabPageLanguageTest {
 public:
  NewTabPageEnglishTest() : NewTabPageLanguageTest("en-US") {}
};

// covers: new-tab-page/new-tab-page-in-vietnamese-and-english#english-interface
IN_PROC_BROWSER_TEST_F(NewTabPageEnglishTest, EnglishText) {
  ASSERT_EQ(g_browser_process->GetApplicationLocale(), "en-US");
  content::WebContents* page = OpenNewTab();
  ASSERT_TRUE(IsVietBrowserPage(page));
  EXPECT_EQ(page->GetTitle(), u"New Tab");
  EXPECT_EQ(content::EvalJs(page, "document.documentElement.lang"), "en");
  EXPECT_EQ(Text(page, "#search-button"), "Search");
  EXPECT_EQ(content::EvalJs(page,
                            "[...document.querySelectorAll('#apps .tile-soon')]"
                            ".every(s => s.textContent === 'Coming soon')"),
            true);
  EXPECT_EQ(Text(page, "#incognito .card-title"), "Incognito window");
}
#endif  // BUILDFLAG(IS_LINUX)

}  // namespace
}  // namespace vietbrowser

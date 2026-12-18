// Page summaries in the browser (add-ai-page-summary, design D12): the way
// in from the AI panel's provider list (add-ai-side-panel, task 4.1, design
// D9), both menus while the AI panel is off, the summary's panel, settings,
// and a fake gateway on an EmbeddedTestServer
// that records every request it receives. Pages are synthetic, under made-up
// .test sites. The interface is in Vietnamese, the language of the panel's
// messages in the spec. Each test names the spec scenario it covers.

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/i18n/time_formatting.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/test/scoped_feature_list.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/lock.h"
#include "base/task/sequenced_task_runner.h"
#include "base/test/run_until.h"
#include "base/test/test_future.h"
#include "base/thread_annotations.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/interstitials/security_interstitial_page_test_utils.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/renderer_context_menu/render_view_context_menu_test_util.h"
#include "chrome/browser/safe_browsing/test_safe_browsing_service.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_id.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_key.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/toolbar/app_menu_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "components/safe_browsing/core/browser/db/fake_database_manager.h"
#include "components/safe_browsing/core/browser/db/sb_protocol_manager_util.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/dns/mock_host_resolver.h"
#include "net/http/http_status_code.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "services/service_manager/public/cpp/interface_provider.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/mojom/link_to_text/link_to_text.mojom.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/gfx/geometry/rect.h"
#include "url/gurl.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/events/event_utils.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/combobox/combobox.h"
#include "ui/views/test/button_test_api.h"
#include "ui/views/test/combobox_test_api.h"
#include "ui/views/view_utils.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_panel/ai_panel_controller.h"
#include "vietbrowser/browser/ai_panel/ai_panel_view.h"
#include "vietbrowser/browser/ai_panel/features.h"
#include "vietbrowser/browser/ai_panel/prefs.h"
#include "vietbrowser/browser/ai_summary/config.h"
#include "vietbrowser/browser/ai_summary/consent_store.h"
#include "vietbrowser/browser/ai_summary/summary_controller.h"
#include "vietbrowser/browser/ai_summary/summary_panel.h"
#include "vietbrowser/browser/ai_summary/summary_ui.h"
#include "vietbrowser/common/security_services.h"
#include "vietbrowser/test/system_ui_languages.h"

namespace vietbrowser {
namespace {

using ai_summary::ConsentStore;
using ai_summary::SummaryController;
using Step = ai_summary::SummaryController::Step;

constexpr char kProvider[] = "Anthropic (Claude)";
constexpr char kRainSentence[] = "Hà Nội có mưa lớn vào chiều nay.";

// The synthetic pages, served on any .test host.
// - /tin-N.html: a short article, N from 1 to 3.
constexpr char kNewsPath[] = "/tin-";
// - A long article: the cited paragraphs below 40 paragraphs of filler.
constexpr char kArticlePath[] = "/bai-dai.html";
// - The article of "What a request carries", with a search box.
constexpr char kRequestPagePath[] = "/bai-viet";
// - A sign-in page.
constexpr char kSignInPath[] = "/dang-nhap.html";
// - An article in English.
constexpr char kEnglishPath[] = "/article.html";
// - A page whose text is over three times kShortLimit characters.
constexpr char kLongPagePath[] = "/rat-dai.html";

// The text limit the fake gateway reports for "Long page".
constexpr int kShortLimit = 2000;

// The passages of the long article. Each is in a paragraph of its own.
constexpr char kLongPassage[] =
    "Người dân nên mang theo áo mưa và tránh đi qua những tuyến phố thường "
    "bị ngập khi trời mưa to.";
constexpr char kFirstOfTwo[] =
    "Trung tâm khí tượng cho biết mưa sẽ kéo dài đến tối.";
constexpr char kSecondOfTwo[] =
    "Từ ngày mai trời tạnh dần và nhiệt độ tăng trở lại.";
// A paragraph with a no-break space between its first words, as Wikipedia
// writes dates ("13&nbsp;tháng 9"); the page text has the no-break space
// between two spaces.
constexpr char kFoundingHtml[] =
    "13<span>&nbsp;</span>tháng 9 năm 1988 là ngày thành lập của công ty.";
constexpr char kFoundingText[] =
    "13 \u00a0 tháng 9 năm 1988 là ngày thành lập của công ty.";
constexpr char kFoundingHighlight[] =
    "13 tháng 9 năm 1988 là ngày thành lập của công ty.";
// A section of the long article whose heading the table of contents at the
// top of the article also shows.
constexpr char kHistoryHeading[] = "Lịch sử";
// The links after the heading, as on Wikipedia: inline blocks that cannot
// be selected, which Chromium does not find in a text directive.
constexpr char kEditLinks[] = "[sửa | sửa mã nguồn]";
constexpr char kHistoryParagraph[] =
    "Ngày 13 tháng 9 năm 1988, công ty được thành lập tại Hà Nội.";

// The English article's sentences, one per paragraph.
constexpr const char* kEnglishSentences[] = {
    "Setting the air conditioner to 26 degrees cuts monthly power use.",
    "Unplug devices you are not using, because they draw power on standby.",
    "A fan spreads the cool air through the room faster.",
    "Clean the air conditioner's filter every two weeks.",
    "Close the curtains in the afternoon to keep the sun out.",
    "Turn off the lights in rooms nobody is using.",
};

std::string Page(std::string_view title, std::string_view body) {
  return base::StrCat(
      {"<!doctype html><html lang=\"vi\"><head>"
       "<meta charset=\"utf-8\"><title>",
       title, "</title></head><body>\n", body, "\n</body></html>"});
}

std::string NewsHtml(std::string_view number) {
  return Page(base::StrCat({"Tin số ", number}),
              base::StrCat({"<h1>Tin số ", number, "</h1>\n<p>", kRainSentence,
                            "</p>\n<p>Đây là bài số ", number,
                            " của trang tin thử nghiệm.</p>"}));
}

std::string ArticleHtml() {
  std::string filler;
  for (int i = 1; i <= 40; ++i) {
    base::StrAppend(&filler,
                    {"<p>Đoạn văn số ", base::NumberToString(i),
                     " của bài viết thử nghiệm, viết để trang đủ dài.</p>\n"});
  }
  return Page(
      "Thời tiết Hà Nội",
      base::StrCat({"<h1>Thời tiết Hà Nội</h1>\n<ul id=\"muc-luc\"><li>"
                    "<a href=\"#lich-su\">",
                    kHistoryHeading,
                    "</a></li></ul>\n",
                    filler,
                    "<p id=\"ngan\">",
                    kRainSentence,
                    "</p>\n<p id=\"dai\">",
                    kLongPassage,
                    "</p>\n<p id=\"dau\">",
                    kFirstOfTwo,
                    "</p>\n<p id=\"cuoi\">",
                    kSecondOfTwo,
                    "</p>\n<p id=\"thanh-lap\">",
                    kFoundingHtml,
                    "</p>\n<div><h2 id=\"lich-su\">",
                    kHistoryHeading,
                    "</h2><span style=\"user-select:none\">[<a "
                    "href=\"#lich-su\" style=\"display:inline-block\">sửa</a>"
                    " | <a href=\"#lich-su\" style=\"display:inline-block\">"
                    "sửa mã nguồn</a>]</span></div>\n<p id=\"lich-su-doan\">",
                    kHistoryParagraph,
                    "</p>\n",
                    filler}));
}

std::string RequestPageHtml() {
  return Page("Thời tiết hôm nay",
              base::StrCat({"<h1>Thời tiết hôm nay</h1>\n"
                            "<form role=\"search\"><input type=\"search\" "
                            "id=\"tim\" name=\"q\" aria-label=\"Tìm kiếm\">"
                            "</form>\n<p>",
                            kRainSentence,
                            "</p>\n<p>Người dân nên mang theo áo mưa.</p>"}));
}

std::string SignInHtml() {
  return Page("Đăng nhập",
              "<h1>Ngân hàng thử nghiệm</h1>\n"
              "<p>Đăng nhập để xem tài khoản của bạn.</p>\n"
              "<form action=\"/dang-nhap\" method=\"post\">"
              "<input type=\"text\" name=\"ten\" autocomplete=\"username\">"
              "<input type=\"password\" name=\"mat-khau\" "
              "autocomplete=\"current-password\">"
              "<button>Đăng nhập</button></form>");
}

std::string EnglishHtml() {
  std::string body = "<h1>Saving power in summer</h1>\n";
  for (const char* sentence : kEnglishSentences) {
    base::StrAppend(&body, {"<p>", sentence, "</p>\n"});
  }
  return base::StrCat(
      {"<!doctype html><html lang=\"en\"><head>"
       "<meta charset=\"utf-8\"><title>Saving power in summer"
       "</title></head><body>\n",
       body, "</body></html>"});
}

std::string LongPageHtml() {
  std::string body =
      base::StrCat({"<h1>Bản tin dài</h1>\n<p>", kRainSentence, "</p>\n"});
  for (int i = 1; i <= 100; ++i) {
    base::StrAppend(&body,
                    {"<p>Đoạn ", base::NumberToString(i),
                     ": người dân nên mang theo áo mưa khi ra đường vào buổi "
                     "chiều.</p>\n"});
  }
  return Page("Bản tin dài", body);
}

// Characters, not bytes, of UTF-8 `text`.
size_t CountChars(std::string_view text) {
  return static_cast<size_t>(std::ranges::count_if(text, [](char c) {
    return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
  }));
}

std::string Vietnamese(int message_id) {
  return l10n_util::GetStringUTF8(message_id);
}

// Script helpers for the AI page of settings, whose elements are in shadow
// roots: `sectionPart(selector)` finds an element of the page summaries
// section, and `waitFor(find)` waits up to 20 seconds for `find()` to return
// something.
constexpr char kSettingsHelpers[] = R"(
  const deepQuery = (selector, root) => {
    const found = root.querySelector(selector);
    if (found) {
      return found;
    }
    for (const element of root.querySelectorAll('*')) {
      if (element.shadowRoot) {
        const inner = deepQuery(selector, element.shadowRoot);
        if (inner) {
          return inner;
        }
      }
    }
    return null;
  };
  const sectionPart = selector => {
    const section =
        deepQuery('settings-vietbrowser-summary-section', document);
    return section && section.shadowRoot ?
        section.shadowRoot.querySelector(selector) : null;
  };
  const waitFor = find => new Promise(resolve => {
    const end = Date.now() + 20000;
    const check = () => {
      const value = find();
      if (value) {
        resolve(value);
      } else if (Date.now() > end) {
        resolve(null);
      } else {
        setTimeout(check, 50);
      }
    };
    check();
  });
)";

// A request the fake gateway received.
struct GatewayRequest {
  std::string method;
  std::string path;
  std::string query;
  std::string body;
  net::test_server::HttpRequest::HeaderMap headers;
};

// A point of the fake gateway's answer.
struct FakePoint {
  std::string text;
  std::vector<std::string> sources;
};

// Every step one tab's summary went through, from its creation on.
class StepRecorder : public SummaryController::Observer {
 public:
  explicit StepRecorder(content::WebContents* tab) {
    SummaryController::CreateForWebContents(tab);
    controller_ = SummaryController::FromWebContents(tab);
    controller_->AddObserver(this);
  }
  StepRecorder(const StepRecorder&) = delete;
  StepRecorder& operator=(const StepRecorder&) = delete;
  ~StepRecorder() override {
    if (controller_) {
      controller_->RemoveObserver(this);
    }
  }

  bool Saw(Step step) const { return std::ranges::contains(steps_, step); }

 private:
  // SummaryController::Observer:
  void OnSummaryStateChanged() override {
    steps_.push_back(controller_->state().step);
  }
  void OnSummaryControllerGone() override { controller_ = nullptr; }

  raw_ptr<SummaryController> controller_ = nullptr;
  std::vector<Step> steps_;
};

// Finds when a navigation of the tab finishes, and whether it was within
// the same document.
class NavigationRecorder : public content::WebContentsObserver {
 public:
  explicit NavigationRecorder(content::WebContents* contents)
      : content::WebContentsObserver(contents) {}

  void Wait() { run_loop_.Run(); }

  bool same_document() const { return same_document_; }
  bool committed() const { return committed_; }
  const GURL& url() const { return url_; }

 private:
  // content::WebContentsObserver:
  void DidFinishNavigation(content::NavigationHandle* navigation) override {
    if (!navigation->IsInPrimaryMainFrame() || finished_) {
      return;
    }
    finished_ = true;
    same_document_ = navigation->IsSameDocument();
    committed_ = navigation->HasCommitted();
    url_ = navigation->GetURL();
    run_loop_.Quit();
  }

  base::RunLoop run_loop_;
  bool finished_ = false;
  bool same_document_ = false;
  bool committed_ = false;
  GURL url_;
};

class NoAccelerators : public ui::AcceleratorProvider {
 public:
  bool GetAcceleratorForCommandId(int command_id,
                                  ui::Accelerator* accelerator) const override {
    return false;
  }
};

class AiPageSummaryTest : public InProcessBrowserTest {
 protected:
  AiPageSummaryTest() : system_languages_("vi") {}

  // The gateway address the browser is given; empty for none.
  virtual std::string GatewayAddress() { return gateway_.base_url().spec(); }

  void SetUp() override {
    gateway_.RegisterRequestHandler(base::BindRepeating(
        &AiPageSummaryTest::HandleGateway, base::Unretained(this)));
    ASSERT_TRUE(gateway_.InitializeAndListen());
    InProcessBrowserTest::SetUp();
  }

  void SetUpCommandLine(base::CommandLine* command_line) override {
    InProcessBrowserTest::SetUpCommandLine(command_line);
    const std::string address = GatewayAddress();
    if (!address.empty()) {
      command_line->AppendSwitchASCII(ai_summary::switches::kAiGatewayUrl,
                                      address);
    }
  }

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    ASSERT_EQ("vi", g_browser_process->GetApplicationLocale());
    host_resolver()->AddRule("*", "127.0.0.1");
    gateway_.StartAcceptingConnections();
    embedded_test_server()->RegisterRequestHandler(
        base::BindRepeating(&AiPageSummaryTest::HandlePage));
    embedded_test_server()->RegisterRequestMonitor(base::BindRepeating(
        &AiPageSummaryTest::CountPageRequest, base::Unretained(this)));
    ASSERT_TRUE(embedded_test_server()->Start());
    GiveWindowASize(browser());
  }

  void TearDownOnMainThread() override {
    ASSERT_TRUE(gateway_.ShutdownAndWaitUntilComplete());
    InProcessBrowserTest::TearDownOnMainThread();
  }

  // Under the headless platform a test window is only as tall as its
  // toolbar, which leaves the page and the panel no size: each window first
  // gets the size of the screenshots' window.
  static void GiveWindowASize(BrowserWindowInterface* window) {
    window->GetWindow()->SetBounds(gfx::Rect(0, 0, 1400, 900));
  }

  // The fake gateway.

  void SetMaxTextChars(int max_text_chars) {
    base::AutoLock lock(lock_);
    max_text_chars_ = max_text_chars;
  }

  // What the fake gateway answers to the next summary requests.
  void SetSummaryAnswer(const std::vector<FakePoint>& points) {
    base::ListValue list;
    for (const FakePoint& point : points) {
      base::ListValue sources;
      for (const std::string& source : point.sources) {
        sources.Append(source);
      }
      list.Append(base::DictValue()
                      .Set("text", point.text)
                      .Set("sources", std::move(sources)));
    }
    const std::string answer =
        base::WriteJson(base::DictValue()
                            .Set("points", std::move(list))
                            .Set("model", "fake")
                            .Set("usage", base::DictValue()
                                              .Set("input_tokens", 100)
                                              .Set("output_tokens", 40)))
            .value_or("");
    base::AutoLock lock(lock_);
    summary_status_ = net::HTTP_OK;
    summary_answer_ = answer;
  }

  // An error answer to the next summary requests.
  void SetSummaryError(net::HttpStatusCode status, std::string body) {
    base::AutoLock lock(lock_);
    summary_status_ = status;
    summary_answer_ = std::move(body);
  }

  std::vector<GatewayRequest> GatewayRequests() {
    base::AutoLock lock(lock_);
    return gateway_requests_;
  }

  size_t RequestsTo(std::string_view path) {
    base::AutoLock lock(lock_);
    return static_cast<size_t>(std::ranges::count_if(
        gateway_requests_,
        [&](const GatewayRequest& request) { return request.path == path; }));
  }

  // The body of the only summary request, as a dictionary.
  base::DictValue OnlySummaryRequest() {
    std::vector<GatewayRequest> summaries;
    for (GatewayRequest& request : GatewayRequests()) {
      if (request.path == "/v1/summary") {
        summaries.push_back(std::move(request));
      }
    }
    EXPECT_EQ(1u, summaries.size());
    if (summaries.empty()) {
      return base::DictValue();
    }
    return base::JSONReader::ReadDict(summaries[0].body, base::JSON_PARSE_RFC)
        .value_or(base::DictValue());
  }

  GURL GatewayUrl(std::string_view path) { return gateway_.GetURL(path); }

  // The pages.

  int page_requests() {
    base::AutoLock lock(lock_);
    return page_requests_;
  }

  GURL PageUrl(std::string_view host, std::string_view path) {
    return embedded_test_server()->GetURL(host, path);
  }

  GURL NewsUrl(std::string_view host, int number) {
    return PageUrl(
        host, base::StrCat({kNewsPath, base::NumberToString(number), ".html"}));
  }

  content::WebContents* tab() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }

  void Remember(const GURL& url) {
    ConsentStore(*browser()->GetProfile()->GetPrefs()).Remember(url);
  }

  bool IsRemembered(const GURL& url) {
    return ConsentStore(*browser()->GetProfile()->GetPrefs()).IsRemembered(url);
  }

  // Waits a moment, for requests that should not come.
  static void RunFor(base::TimeDelta delay) {
    base::RunLoop run_loop;
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, run_loop.QuitClosure(), delay);
    run_loop.Run();
  }

  // The menus.

  // Whether the app menu of `window` offers "Tóm tắt trang".
  static bool AppMenuOffers(BrowserWindowInterface* window) {
    NoAccelerators accelerators;
    AppMenuModel model(&accelerators, window);
    model.Init();
    return model.GetIndexOfCommandId(IDC_VIETBROWSER_SUMMARIZE_PAGE)
        .has_value();
  }

  // The page context menu of `contents`, as a right-click on the page's
  // text opens it.
  static std::unique_ptr<TestRenderViewContextMenu> PageContextMenu(
      content::WebContents* contents) {
    std::unique_ptr<TestRenderViewContextMenu> menu =
        TestRenderViewContextMenu::Create(contents,
                                          contents->GetLastCommittedURL());
    return menu;
  }

  // The panel.

  // Runs `action`, which opens the panel if it is not open, and returns the
  // panel's page.
  content::WebContents* RunAndGetPanel(base::OnceClosure action) {
    if (panel_) {
      std::move(action).Run();
      return panel_.get();
    }
    content::WebContentsAddedObserver added;
    std::move(action).Run();
    content::WebContents* panel = added.GetWebContents();
    EXPECT_TRUE(content::WaitForLoadStop(panel));
    EXPECT_EQ(GURL(ai_summary::kSummaryURL), panel->GetLastCommittedURL());
    panel_ = panel->GetWeakPtr();
    return panel;
  }

  // Runs the command both menus run.
  content::WebContents* RunCommand() {
    return RunAndGetPanel(base::BindOnce(
        [](BrowserWindowInterface* window) {
          EXPECT_TRUE(
              chrome::ExecuteCommand(window, IDC_VIETBROWSER_SUMMARIZE_PAGE));
        },
        base::Unretained(browser())));
  }

  // Waits until the panel shows `step` (the `data-step` of its content), for
  // up to 20 seconds.
  [[nodiscard]] static bool WaitForStep(content::WebContents* panel,
                                        const std::string& step) {
    return content::EvalJs(panel, content::JsReplace(R"(
      new Promise(resolve => {
        const content = document.getElementById('content');
        const shown = () => content.dataset.step === $1;
        if (shown()) {
          resolve(true);
          return;
        }
        const observer = new MutationObserver(() => {
          if (shown()) {
            observer.disconnect();
            resolve(true);
          }
        });
        observer.observe(content, {attributes: true,
                                   attributeFilter: ['data-step']});
        setTimeout(() => {
          observer.disconnect();
          resolve(shown());
        }, 20000);
      }))",
                                                     step))
        .ExtractBool();
  }

  // Answers the consent question with "Gửi" (Send).
  static void Agree(content::WebContents* panel, bool remember) {
    ASSERT_TRUE(WaitForStep(panel, "consent"));
    if (remember) {
      ASSERT_TRUE(content::ExecJs(
          panel, "document.getElementById('remember').click()"));
    }
    ASSERT_TRUE(content::ExecJs(
        panel, "document.querySelector('#content button.primary').click()"));
  }

  static std::string PanelText(content::WebContents* panel) {
    return content::EvalJs(panel,
                           "document.getElementById('content').textContent")
        .ExtractString();
  }

  static std::string PrimaryButton(content::WebContents* panel) {
    return content::EvalJs(panel,
                           "document.querySelector('#content button.primary')"
                           "?.textContent ?? ''")
        .ExtractString();
  }

  static std::vector<std::string> PointTexts(content::WebContents* panel) {
    std::vector<std::string> texts;
    for (const base::Value& text :
         content::EvalJs(panel,
                         "[...document.querySelectorAll('#content "
                         ".point-text')].map(p => p.textContent)")
             .ExtractList()) {
      texts.push_back(text.GetString());
    }
    return texts;
  }

  bool SidePanelShowsSummary() {
    return SidePanelUI::From(browser())->IsSidePanelEntryShowing(
        SidePanelEntryKey(SidePanelEntryId::kVietBrowserSummary));
  }

  // The AI panel of the window, opened with its command, as the toolbar
  // button and the app menu open it (add-ai-side-panel).
  ai_panel::AiPanelView* OpenAiPanel() {
    EXPECT_TRUE(chrome::ExecuteCommand(browser(), IDC_VIETBROWSER_AI_PANEL));
    ai_panel::AiPanelView* view = nullptr;
    EXPECT_TRUE(base::test::RunUntil([&] {
      view = FindAiPanelView(
          BrowserView::GetBrowserViewForBrowser(browser()));
      return view && view->GetVisible();
    })) << "the AI panel did not open";
    return view;
  }

  static ai_panel::AiPanelView* FindAiPanelView(views::View* root) {
    if (auto* view = views::AsViewClass<ai_panel::AiPanelView>(root)) {
      return view;
    }
    for (views::View* child : root->children()) {
      if (ai_panel::AiPanelView* found = FindAiPanelView(child)) {
        return found;
      }
    }
    return nullptr;
  }

  // The development summary's row in the AI panel's provider list, or null.
  static views::MdTextButton* DevelopmentSummaryRow(
      ai_panel::AiPanelView* view) {
    for (const raw_ptr<views::MdTextButton>& button : view->chooser_buttons()) {
      if (base::UTF16ToUTF8(button->GetText()) ==
          Vietnamese(IDS_VIETBROWSER_AI_PANEL_DEV_SUMMARY)) {
        return button.get();
      }
    }
    return nullptr;
  }

  // Sources.

  // The text the page highlights for its text fragments, once there is
  // some, or nothing after 5 seconds.
  std::vector<std::string> WaitForHighlights() {
    mojo::Remote<blink::mojom::TextFragmentReceiver> receiver;
    tab()->GetPrimaryMainFrame()->GetRemoteInterfaces()->GetInterface(
        receiver.BindNewPipeAndPassReceiver());
    for (int attempt = 0; attempt < 50; ++attempt) {
      base::test::TestFuture<std::vector<std::string>> matches;
      receiver->ExtractTextFragmentsMatches(
          matches.GetCallback<const std::vector<std::string>&>());
      std::vector<std::string> text = matches.Take();
      if (!text.empty()) {
        return text;
      }
      RunFor(base::Milliseconds(100));
    }
    return {};
  }

  // Whether the page's highlighted text becomes exactly `expected` within 5
  // seconds.
  bool HighlightsBecome(const std::vector<std::string>& expected) {
    mojo::Remote<blink::mojom::TextFragmentReceiver> receiver;
    tab()->GetPrimaryMainFrame()->GetRemoteInterfaces()->GetInterface(
        receiver.BindNewPipeAndPassReceiver());
    std::vector<std::string> text;
    for (int attempt = 0; attempt < 50; ++attempt) {
      base::test::TestFuture<std::vector<std::string>> matches;
      receiver->ExtractTextFragmentsMatches(
          matches.GetCallback<const std::vector<std::string>&>());
      text = matches.Take();
      if (text == expected) {
        return true;
      }
      RunFor(base::Milliseconds(100));
    }
    ADD_FAILURE() << "highlighted: [" << base::JoinString(text, "] [") << "]";
    return false;
  }

  // Opens the long article, makes a summary of one point citing `source`,
  // and chooses that source in the panel. Checks that the tab moved to the
  // passage within the same document; returns the highlighted text.
  std::vector<std::string> JumpToSource(const std::string& source,
                                        const std::string& paragraph_id) {
    const GURL article = PageUrl("tin-tuc.test", kArticlePath);
    EXPECT_TRUE(ui_test_utils::NavigateToURL(browser(), article));
    EXPECT_TRUE(base::test::RunUntil([&] {
      return !tab()->GetContainerBounds().IsEmpty();
    })) << "the page has no size";
    EXPECT_EQ(true, content::EvalJs(tab(), "window.innerHeight > 0"));
    EXPECT_EQ(1, page_requests());
    EXPECT_TRUE(content::ExecJs(tab(), "window.trangCu = true"));
    EXPECT_EQ(0, content::EvalJs(tab(), "window.scrollY"));
    EXPECT_EQ(false, InView(paragraph_id));

    SetSummaryAnswer({{"Chiều nay Hà Nội mưa lớn.", {source}}});
    content::WebContents* panel = RunCommand();
    Agree(panel, /*remember=*/false);
    EXPECT_TRUE(WaitForStep(panel, "done"));

    NavigationRecorder navigation(tab());
    EXPECT_TRUE(content::ExecJs(
        panel, "document.querySelector('#content button.source').click()"));
    navigation.Wait();

    // No new document: the same document, with its script state, and no
    // request to the page's server.
    EXPECT_TRUE(navigation.committed());
    EXPECT_TRUE(navigation.same_document()) << navigation.url();
    EXPECT_EQ(article.path(), navigation.url().path());
    EXPECT_TRUE(navigation.url().ref().starts_with(":~:text="))
        << navigation.url();
    EXPECT_EQ(true, content::EvalJs(tab(), "window.trangCu === true"));
    EXPECT_EQ(1, page_requests());

    std::vector<std::string> highlights = WaitForHighlights();
    // The scroll position: the page moved down to the passage, which is
    // now within the viewport.
    EXPECT_EQ(true, content::EvalJs(tab(), "window.scrollY > 0"));
    EXPECT_EQ(true, InView(paragraph_id, /*wait=*/true))
        << Geometry(paragraph_id);
    // The panel still shows the same summary.
    EXPECT_EQ("done", content::EvalJs(panel,
                                      "document.getElementById('content')"
                                      ".dataset.step"));
    return highlights;
  }

  // Whether the element `id` of the tab's page is wholly in the viewport;
  // with `wait`, whether it is within 5 seconds.
  content::EvalJsResult InView(const std::string& id, bool wait = false) {
    return content::EvalJs(tab(), content::JsReplace(R"(
      new Promise(resolve => {
        const inView = () => {
          const box = document.getElementById($1).getBoundingClientRect();
          return box.top >= 0 && box.bottom <= window.innerHeight;
        };
        const end = Date.now() + ($2 ? 5000 : 0);
        const check = () => {
          if (inView() || Date.now() >= end) {
            resolve(inView());
          } else {
            setTimeout(check, 50);
          }
        };
        check();
      }))",
                                                     id, wait));
  }

  // The element's box and the viewport, for a failure message.
  std::string Geometry(const std::string& id) {
    return content::EvalJs(tab(), content::JsReplace(R"(
      (() => {
        const box = document.getElementById($1).getBoundingClientRect();
        return 'top ' + box.top + ', bottom ' + box.bottom + ', viewport ' +
            window.innerWidth + ' x ' + window.innerHeight + ', scrollY ' +
            window.scrollY;
      })())",
                                                     id))
        .ExtractString();
  }

  // Settings.

  // Runs `body`, an async function body that can use kSettingsHelpers, in
  // the tab, which shows the AI page of settings.
  content::EvalJsResult InSettings(std::string_view body) {
    return content::EvalJs(
        tab(),
        base::StrCat({"(async () => {", kSettingsHelpers, body, "})()"}));
  }

 private:
  static std::unique_ptr<net::test_server::HttpResponse> HandlePage(
      const net::test_server::HttpRequest& request) {
    const std::string path(request.GetURL().path());
    std::string html;
    if (path == kArticlePath) {
      html = ArticleHtml();
    } else if (path == kRequestPagePath) {
      html = RequestPageHtml();
    } else if (path == kSignInPath) {
      html = SignInHtml();
    } else if (path == kEnglishPath) {
      html = EnglishHtml();
    } else if (path == kLongPagePath) {
      html = LongPageHtml();
    } else if (path.starts_with(kNewsPath) && path.ends_with(".html") &&
               path.size() == std::string_view(kNewsPath).size() + 6) {
      html = NewsHtml(path.substr(std::string_view(kNewsPath).size(), 1));
    } else {
      return nullptr;
    }
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    response->set_content_type("text/html; charset=utf-8");
    response->set_content(html);
    return response;
  }

  void CountPageRequest(const net::test_server::HttpRequest& request) {
    if (request.GetURL().path() == kArticlePath) {
      base::AutoLock lock(lock_);
      ++page_requests_;
    }
  }

  // Runs on the gateway's thread.
  std::unique_ptr<net::test_server::HttpResponse> HandleGateway(
      const net::test_server::HttpRequest& request) {
    const GURL url = request.GetURL();
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    base::AutoLock lock(lock_);
    gateway_requests_.push_back(GatewayRequest{
        request.method_string, std::string(url.path()),
        std::string(url.query()), request.content, request.headers});
    response->set_content_type("application/json");
    if (url.path() == "/v1/info" &&
        request.method == net::test_server::METHOD_GET) {
      response->set_content(
          base::WriteJson(base::DictValue()
                              .Set("provider", kProvider)
                              .Set("max_text_chars", max_text_chars_))
              .value_or(""));
    } else if (url.path() == "/v1/summary" &&
               request.method == net::test_server::METHOD_POST) {
      response->set_code(summary_status_);
      response->set_content(summary_answer_);
    } else if (url.path() == "/dat-cookie") {
      // A cookie of the gateway's own origin, which summary requests must
      // not carry.
      response->set_content_type("text/html; charset=utf-8");
      response->AddCustomHeader("Set-Cookie",
                                "vb_gateway=cookie-cua-gateway; Path=/");
      response->set_content("<p>Đã đặt cookie.</p>");
    } else {
      response->set_code(net::HTTP_NOT_FOUND);
      response->set_content(R"({"error": "not_found"})");
    }
    return response;
  }

  ScopedSystemUiLanguages system_languages_;
  net::EmbeddedTestServer gateway_;
  base::WeakPtr<content::WebContents> panel_;
  base::Lock lock_;
  int max_text_chars_ GUARDED_BY(lock_) = 40000;
  net::HttpStatusCode summary_status_ GUARDED_BY(lock_) = net::HTTP_OK;
  std::string summary_answer_ GUARDED_BY(lock_);
  std::vector<GatewayRequest> gateway_requests_ GUARDED_BY(lock_);
  int page_requests_ GUARDED_BY(lock_) = 0;
};

// Summary on request.

// covers: ai-page-summary/summary-on-request#summary-from-the-ai-panel
// covers: ai-side-panel/the-development-summary-in-the-panel#development-build-with-a-gateway
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, SummaryFromTheAiPanel) {
  Remember(NewsUrl("tin-tuc.test", 1));
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  SetSummaryAnswer({{"Chiều nay Hà Nội mưa lớn.", {kRainSentence}}});
  StepRecorder steps(tab());

  // Neither menu offers "Tóm tắt trang" while the AI panel is on.
  EXPECT_FALSE(AppMenuOffers(browser()));
  EXPECT_FALSE(
      PageContextMenu(tab())->IsItemPresent(IDC_VIETBROWSER_SUMMARIZE_PAGE));

  // The AI panel's provider list ends with the development summary.
  ai_panel::AiPanelView* view = OpenAiPanel();
  ASSERT_TRUE(view);
  views::MdTextButton* row = DevelopmentSummaryRow(view);
  ASSERT_TRUE(row) << "no development summary in the provider list";
  EXPECT_EQ(row, view->chooser_buttons().back().get());
  content::WebContents* panel = RunAndGetPanel(base::BindOnce(
      [](views::MdTextButton* row) {
        views::test::ButtonTestApi(row).NotifyClick(ui::MouseEvent(
            ui::EventType::kMousePressed, gfx::Point(), gfx::Point(),
            ui::EventTimeForNow(), ui::EF_LEFT_MOUSE_BUTTON,
            ui::EF_LEFT_MOUSE_BUTTON));
      },
      base::Unretained(row)));

  ASSERT_TRUE(WaitForStep(panel, "done"));
  EXPECT_TRUE(base::test::RunUntil([&] { return SidePanelShowsSummary(); }));
  EXPECT_EQ(std::vector<std::string>{"Chiều nay Hà Nội mưa lớn."},
            PointTexts(panel));
  EXPECT_FALSE(steps.Saw(Step::kConsent));
  EXPECT_EQ(1u, RequestsTo("/v1/summary"));
  // It is not a provider: the choice is unchanged.
  EXPECT_FALSE(ai_panel::AiPanelController::From(browser())->GetProvider());
}

// The development summary in the provider menu at the top of the AI panel,
// once a provider is chosen.
// covers: ai-side-panel/the-development-summary-in-the-panel#development-build-with-a-gateway
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, SummaryFromTheProviderMenu) {
  Remember(NewsUrl("tin-tuc.test", 1));
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  SetSummaryAnswer({{"Chiều nay Hà Nội mưa lớn.", {kRainSentence}}});
  // A provider is chosen; its page is not loaded until the panel shows it,
  // and the test's host resolver sends it nowhere.
  ai_panel::SetChosenProvider(*browser()->GetProfile()->GetPrefs(), "claude");
  ai_panel::AiPanelView* view = OpenAiPanel();
  ASSERT_TRUE(view);
  views::Combobox* menu = view->provider_menu();
  ASSERT_TRUE(menu->GetVisible());
  const size_t last = menu->GetModel()->GetItemCount() - 1;
  EXPECT_EQ(base::UTF16ToUTF8(menu->GetModel()->GetItemAt(last)),
            Vietnamese(IDS_VIETBROWSER_AI_PANEL_DEV_SUMMARY));
  content::WebContents* panel = RunAndGetPanel(base::BindOnce(
      [](views::Combobox* menu, size_t index) {
        views::test::ComboboxTestApi(menu).PerformActionAt(index);
      },
      base::Unretained(menu), last));
  ASSERT_TRUE(WaitForStep(panel, "done"));
  EXPECT_EQ(1u, RequestsTo("/v1/summary"));
  // Claude stays chosen.
  EXPECT_EQ(ai_panel::GetChosenProvider(*browser()->GetProfile()->GetPrefs()),
            "claude");
}

// With the AI panel off, both menus offer "Tóm tắt trang" again, as before
// add-ai-side-panel (task 4.1).
class AiPageSummaryMenusTest : public AiPageSummaryTest {
 protected:
  AiPageSummaryMenusTest() {
    features_.InitAndDisableFeature(ai_panel::kVietBrowserAiPanel);
  }

  base::test::ScopedFeatureList features_;
};

// covers: ai-page-summary/summary-on-request#summary-from-the-ai-panel
// (the app menu, with the AI panel off)
IN_PROC_BROWSER_TEST_F(AiPageSummaryMenusTest, SummaryFromTheAppMenu) {
  Remember(NewsUrl("tin-tuc.test", 1));
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  SetSummaryAnswer({{"Chiều nay Hà Nội mưa lớn.", {kRainSentence}}});
  StepRecorder steps(tab());
  EXPECT_FALSE(ai_panel::AiPanelController::From(browser()));

  NoAccelerators accelerators;
  AppMenuModel model(&accelerators, browser());
  model.Init();
  EXPECT_FALSE(model.GetIndexOfCommandId(IDC_VIETBROWSER_AI_PANEL));
  const std::optional<size_t> item =
      model.GetIndexOfCommandId(IDC_VIETBROWSER_SUMMARIZE_PAGE);
  ASSERT_TRUE(item.has_value());
  EXPECT_EQ(Vietnamese(IDS_VIETBROWSER_AI_SUMMARY_MENU),
            base::UTF16ToUTF8(model.GetLabelAt(*item)));
  content::WebContents* panel = RunAndGetPanel(base::BindOnce(
      [](AppMenuModel* model, size_t index) { model->ActivatedAt(index); },
      base::Unretained(&model), *item));

  ASSERT_TRUE(WaitForStep(panel, "done"));
  EXPECT_TRUE(base::test::RunUntil([&] { return SidePanelShowsSummary(); }));
  EXPECT_EQ(std::vector<std::string>{"Chiều nay Hà Nội mưa lớn."},
            PointTexts(panel));
  EXPECT_FALSE(steps.Saw(Step::kConsent));
  EXPECT_EQ(1u, RequestsTo("/v1/summary"));
}

// The other menu: the page's context menu, through
// RenderViewContextMenu::ExecuteCommand, which stopped the browser before
// task 3.1 fixed it.
// covers: ai-page-summary/summary-on-request#summary-from-the-ai-panel
// (the context menu, with the AI panel off)
IN_PROC_BROWSER_TEST_F(AiPageSummaryMenusTest, SummaryFromTheContextMenu) {
  Remember(NewsUrl("tin-tuc.test", 1));
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  SetSummaryAnswer({{"Chiều nay Hà Nội mưa lớn.", {kRainSentence}}});

  std::unique_ptr<TestRenderViewContextMenu> menu = PageContextMenu(tab());
  ASSERT_TRUE(menu->IsItemPresent(IDC_VIETBROWSER_SUMMARIZE_PAGE));
  content::WebContents* panel = RunAndGetPanel(base::BindOnce(
      [](TestRenderViewContextMenu* menu) {
        menu->ExecuteCommand(IDC_VIETBROWSER_SUMMARIZE_PAGE, 0);
      },
      base::Unretained(menu.get())));

  ASSERT_TRUE(WaitForStep(panel, "done"));
  EXPECT_TRUE(base::test::RunUntil([&] { return SidePanelShowsSummary(); }));
  EXPECT_EQ(std::vector<std::string>{"Chiều nay Hà Nội mưa lớn."},
            PointTexts(panel));
  EXPECT_EQ(1u, RequestsTo("/v1/summary"));
}

// covers: ai-page-summary/summary-on-request#reading-a-page-sends-nothing
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, ReadingAPageSendsNothing) {
  Remember(PageUrl("tin-tuc.test", kArticlePath));
  for (int page = 1; page <= 3; ++page) {
    ASSERT_TRUE(ui_test_utils::NavigateToURL(
        browser(),
        PageUrl("tin-tuc.test", base::StrCat({kArticlePath, "?trang=",
                                              base::NumberToString(page)}))));
    ASSERT_TRUE(content::ExecJs(tab(), "window.scrollTo(0, 1500)"));
    EXPECT_EQ(true, content::EvalJs(tab(), "window.scrollY > 0"));
  }
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("about:blank")));
  RunFor(base::Seconds(1));
  EXPECT_TRUE(GatewayRequests().empty());
}

// Shown as unavailable without a gateway.

class AiPageSummaryWithoutGatewayTest : public AiPageSummaryTest {
 protected:
  std::string GatewayAddress() override { return std::string(); }
};

// covers: ai-page-summary/shown-as-unavailable-without-a-gateway#build-without-a-gateway-address
// covers: ai-side-panel/the-development-summary-in-the-panel#release-build
IN_PROC_BROWSER_TEST_F(AiPageSummaryWithoutGatewayTest, NoGatewayAddress) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  EXPECT_FALSE(AppMenuOffers(browser()));
  EXPECT_FALSE(
      PageContextMenu(tab())->IsItemPresent(IDC_VIETBROWSER_SUMMARIZE_PAGE));
  // The AI panel's provider list has the providers only.
  ai_panel::AiPanelView* view = OpenAiPanel();
  ASSERT_TRUE(view);
  EXPECT_FALSE(DevelopmentSummaryRow(view));
  EXPECT_EQ(view->chooser_buttons().size(), 4u);
  EXPECT_FALSE(ai_panel::AiPanelController::OffersDevelopmentSummary());

  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://settings/ai")));
  EXPECT_EQ(Vietnamese(IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_NO_SERVICE),
            InSettings("const reason = await waitFor("
                       "    () => sectionPart('#unavailable'));"
                       "return reason ? reason.textContent.trim() : '';"));
  EXPECT_TRUE(GatewayRequests().empty());
}

// Consent per site, naming the provider.

// covers: ai-page-summary/consent-per-site-naming-the-provider#first-summary-on-a-site
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, FirstSummaryOnASite) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  content::WebContents* panel = RunCommand();
  ASSERT_TRUE(WaitForStep(panel, "consent"));
  const std::string text = PanelText(panel);
  EXPECT_NE(std::string::npos, text.find("tin-tuc.test")) << text;
  EXPECT_NE(std::string::npos, text.find(kProvider)) << text;
  EXPECT_EQ(1u, RequestsTo("/v1/info"));
  EXPECT_EQ(0u, RequestsTo("/v1/summary"));
}

// covers: ai-page-summary/consent-per-site-naming-the-provider#declined
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, Declined) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  content::WebContents* panel = RunCommand();
  ASSERT_TRUE(WaitForStep(panel, "consent"));
  ASSERT_TRUE(content::ExecJs(
      panel, "document.querySelector('#content button.secondary').click()"));
  ASSERT_TRUE(WaitForStep(panel, "declined"));
  const std::string text = PanelText(panel);
  EXPECT_NE(std::string::npos,
            text.find(Vietnamese(IDS_VIETBROWSER_AI_SUMMARY_DECLINED)))
      << text;
  RunFor(base::Milliseconds(500));
  EXPECT_EQ(0u, RequestsTo("/v1/summary"));
  EXPECT_FALSE(IsRemembered(NewsUrl("tin-tuc.test", 1)));
}

// covers: ai-page-summary/consent-per-site-naming-the-provider#remembered-for-the-site
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, RememberedForTheSite) {
  SetSummaryAnswer({{"Chiều nay Hà Nội mưa lớn.", {kRainSentence}}});
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  content::WebContents* panel = RunCommand();
  Agree(panel, /*remember=*/true);
  ASSERT_TRUE(WaitForStep(panel, "done"));
  EXPECT_TRUE(IsRemembered(NewsUrl("tin-tuc.test", 2)));

  // Another page of the site: no question.
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 2)));
  ASSERT_TRUE(WaitForStep(panel, "idle"));
  {
    StepRecorder steps(tab());
    ASSERT_EQ(panel, RunCommand());
    ASSERT_TRUE(WaitForStep(panel, "done"));
    EXPECT_FALSE(steps.Saw(Step::kConsent));
  }
  EXPECT_EQ(2u, RequestsTo("/v1/summary"));

  // Another site still asks first.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), NewsUrl("khac.test", 3)));
  ASSERT_TRUE(WaitForStep(panel, "idle"));
  ASSERT_EQ(panel, RunCommand());
  ASSERT_TRUE(WaitForStep(panel, "consent"));
  EXPECT_NE(std::string::npos, PanelText(panel).find("khac.test"));
  EXPECT_EQ(2u, RequestsTo("/v1/summary"));
}

// The section of task 3.2 removes the site, and the panel asks again.
// covers: ai-page-summary/consent-per-site-naming-the-provider#removed-in-settings
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, RemovedInSettings) {
  Remember(NewsUrl("tin-tuc.test", 1));
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://settings/ai")));
  EXPECT_EQ("http://tin-tuc.test", InSettings(R"(
      const remove = await waitFor(() => sectionPart('#sites cr-button'));
      if (!remove) {
        return 'no site listed';
      }
      const label = sectionPart('#site0').textContent.trim();
      remove.click();
      const none = await waitFor(() => sectionPart('#noSites'));
      return none ? label : 'still listed';)"));
  EXPECT_FALSE(IsRemembered(NewsUrl("tin-tuc.test", 1)));

  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  content::WebContents* panel = RunCommand();
  EXPECT_TRUE(WaitForStep(panel, "consent"));
  EXPECT_EQ(0u, RequestsTo("/v1/summary"));
}

// Only the page's text is sent.

// covers: ai-page-summary/only-the-pages-text-is-sent#what-a-request-carries
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, WhatARequestCarries) {
  // A cookie of the gateway's origin, set as any site sets one.
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GatewayUrl("/dat-cookie")));
  ASSERT_EQ("vb_gateway=cookie-cua-gateway",
            content::EvalJs(tab(), "document.cookie"));

  const GURL page = PageUrl("tin-tuc.test", "/bai-viet?id=123");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), page));
  ASSERT_TRUE(content::ExecJs(tab(),
                              "document.getElementById('tim').value = "
                              "'tim kiem bi mat';"
                              "document.cookie = 'phien=cookie-bi-mat';"));
  SetSummaryAnswer({{"Chiều nay Hà Nội mưa lớn.", {kRainSentence}}});
  content::WebContents* panel = RunCommand();
  Agree(panel, /*remember=*/false);
  ASSERT_TRUE(WaitForStep(panel, "done"));

  // The browser's requests to the gateway: the provider, then the summary.
  // (Opening /dat-cookie as a page also asked for its favicon.)
  std::vector<GatewayRequest> requests;
  for (GatewayRequest& request : GatewayRequests()) {
    if (request.path.starts_with("/v1/")) {
      requests.push_back(std::move(request));
    } else {
      EXPECT_TRUE(request.path == "/dat-cookie" ||
                  request.path == "/favicon.ico")
          << request.path;
    }
  }
  ASSERT_EQ(2u, requests.size());
  EXPECT_EQ("/v1/info", requests[0].path);
  EXPECT_EQ("/v1/summary", requests[1].path);
  for (const GatewayRequest& request : requests) {
    SCOPED_TRACE(request.path);
    EXPECT_FALSE(request.headers.contains("Cookie"));
    EXPECT_FALSE(request.headers.contains("Referer"));
    EXPECT_TRUE(request.query.empty());
    for (const char* secret : {"tin-tuc.test", "bai-viet", "id=123",
                               "tim kiem bi mat", "cookie-bi-mat"}) {
      EXPECT_EQ(std::string::npos, request.body.find(secret)) << secret;
      for (const auto& [name, value] : request.headers) {
        EXPECT_EQ(std::string::npos, value.find(secret))
            << name << ": " << value;
      }
    }
  }
  const base::DictValue body = OnlySummaryRequest();
  std::set<std::string> keys;
  for (const auto entry : body) {
    keys.insert(entry.first);
  }
  EXPECT_EQ((std::set<std::string>{"language", "text", "title", "truncated"}),
            keys);
  ASSERT_TRUE(body.FindString("text"));
  EXPECT_NE(std::string::npos, body.FindString("text")->find(kRainSentence));
  EXPECT_EQ("vi", *body.FindString("language"));
  EXPECT_EQ(false, body.FindBool("truncated"));
  EXPECT_EQ("Thời tiết hôm nay", *body.FindString("title"));
}

// covers: ai-page-summary/only-the-pages-text-is-sent#long-page
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, LongPage) {
  SetMaxTextChars(kShortLimit);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), PageUrl("tin-tuc.test", kLongPagePath)));
  ASSERT_LE(
      3 * kShortLimit,
      content::EvalJs(tab(), "document.body.innerText.length").ExtractInt());
  SetSummaryAnswer({{"Chiều nay Hà Nội mưa lớn.", {kRainSentence}}});
  content::WebContents* panel = RunCommand();
  Agree(panel, /*remember=*/false);
  ASSERT_TRUE(WaitForStep(panel, "done"));

  const base::DictValue body = OnlySummaryRequest();
  ASSERT_TRUE(body.FindString("text"));
  EXPECT_LE(CountChars(*body.FindString("text")),
            static_cast<size_t>(kShortLimit));
  EXPECT_TRUE(body.FindString("text")->starts_with(
      base::StrCat({"Bản tin dài\n", kRainSentence})))
      << "not the page's beginning";
  EXPECT_EQ(true, body.FindBool("truncated"));
  EXPECT_EQ(Vietnamese(IDS_VIETBROWSER_AI_SUMMARY_TRUNCATED),
            content::EvalJs(panel,
                            "document.querySelector('#content .note')"
                            "?.textContent ?? ''"));
}

// Not offered where the page may be private.

// covers: ai-page-summary/not-offered-where-the-page-may-be-private#incognito-window
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, IncognitoWindow) {
  BrowserWindowInterface* incognito = CreateIncognitoBrowser();
  GiveWindowASize(incognito);
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(incognito, NewsUrl("tin-tuc.test", 1)));
  EXPECT_FALSE(AppMenuOffers(incognito));
  EXPECT_FALSE(
      PageContextMenu(incognito->GetTabStripModel()->GetActiveWebContents())
          ->IsItemPresent(IDC_VIETBROWSER_SUMMARIZE_PAGE));
  RunFor(base::Milliseconds(500));
  EXPECT_TRUE(GatewayRequests().empty());
}

// covers: ai-page-summary/not-offered-where-the-page-may-be-private#sign-in-page
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, SignInPage) {
  Remember(PageUrl("ngan-hang.test", kSignInPath));
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), PageUrl("ngan-hang.test", kSignInPath)));
  // The panel knows once the password manager has seen the field.
  ASSERT_TRUE(base::test::RunUntil([&] {
    return ai_summary::HasKnownPasswordField(*tab());
  })) << "the password manager did not see the field";
  EXPECT_FALSE(ai_summary::IsOfferedFor(tab()));
  EXPECT_FALSE(AppMenuOffers(browser()));
  EXPECT_FALSE(
      PageContextMenu(tab())->IsItemPresent(IDC_VIETBROWSER_SUMMARIZE_PAGE));

  // The panel, if it is open, says why.
  content::WebContents* panel = RunCommand();
  ASSERT_TRUE(WaitForStep(panel, "unavailable"));
  const std::string text = PanelText(panel);
  EXPECT_NE(
      std::string::npos,
      text.find(Vietnamese(IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_PASSWORD)))
      << text;
  RunFor(base::Milliseconds(500));
  EXPECT_TRUE(GatewayRequests().empty());
}

// A phishing warning, from a fake Safe Browsing database.
class AiPageSummaryWarningTest : public AiPageSummaryTest {
 protected:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    AiPageSummaryTest::SetUpCommandLine(command_line);
    // A configured list server turns phishing protection on
    // (phishing-protection spec). Nothing answers there; the fake database
    // below decides.
    command_line->AppendSwitchASCII(switches::kSafeBrowsingUrl,
                                    "http://127.0.0.1:9/v4");
  }

  void CreatedBrowserMainParts(content::BrowserMainParts* parts) override {
    AiPageSummaryTest::CreatedBrowserMainParts(parts);
    database_ =
        base::MakeRefCounted<safe_browsing::FakeSafeBrowsingDatabaseManager>(
            content::GetUIThreadTaskRunner({}));
    factory_.SetTestDatabaseManager(database_.get());
    safe_browsing::SafeBrowsingService::RegisterFactory(&factory_);
  }

  void TearDown() override {
    AiPageSummaryTest::TearDown();
    safe_browsing::SafeBrowsingService::RegisterFactory(nullptr);
  }

  safe_browsing::TestSafeBrowsingServiceFactory factory_;
  scoped_refptr<safe_browsing::FakeSafeBrowsingDatabaseManager> database_;
};

// covers: ai-page-summary/not-offered-where-the-page-may-be-private#warning-page
IN_PROC_BROWSER_TEST_F(AiPageSummaryWarningTest, PhishingWarningPage) {
  const GURL phishing = NewsUrl("lua-dao.test", 1);
  database_->AddDangerousUrl(
      phishing, safe_browsing::SBThreatType::SB_THREAT_TYPE_URL_PHISHING);
  std::ignore = ui_test_utils::NavigateToURL(browser(), phishing);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return chrome_browser_interstitials::IsShowingInterstitial(tab());
  })) << "no phishing warning was shown";

  EXPECT_FALSE(AppMenuOffers(browser()));
  EXPECT_FALSE(
      PageContextMenu(tab())->IsItemPresent(IDC_VIETBROWSER_SUMMARIZE_PAGE));
  content::WebContents* panel = RunCommand();
  ASSERT_TRUE(WaitForStep(panel, "unavailable"));
  const std::string text = PanelText(panel);
  EXPECT_NE(
      std::string::npos,
      text.find(Vietnamese(IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_ERROR_PAGE)))
      << text;
  RunFor(base::Milliseconds(500));
  EXPECT_TRUE(GatewayRequests().empty());
}

// Short summary in Vietnamese.

// The browser asks for Vietnamese whatever the page's language, and shows
// at most 5 points.
// covers: ai-page-summary/short-summary-in-vietnamese#english-page
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, EnglishPage) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           PageUrl("news.test", kEnglishPath)));
  std::vector<FakePoint> points;
  std::vector<std::string> expected;
  for (const char* sentence : kEnglishSentences) {
    const std::string text = base::StrCat(
        {"Ý ", base::NumberToString(points.size() + 1), ": tiết kiệm điện."});
    if (points.size() < 5) {
      expected.push_back(text);
    }
    points.push_back({text, {sentence}});
  }
  ASSERT_EQ(6u, points.size());
  SetSummaryAnswer(points);
  content::WebContents* panel = RunCommand();
  Agree(panel, /*remember=*/false);
  ASSERT_TRUE(WaitForStep(panel, "done"));

  EXPECT_EQ(expected, PointTexts(panel));
  const base::DictValue body = OnlySummaryRequest();
  ASSERT_TRUE(body.FindString("language"));
  EXPECT_EQ("vi", *body.FindString("language"));
}

// covers: ai-page-summary/short-summary-in-vietnamese#markup-and-links-in-the-answer
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, MarkupAndLinksInTheAnswer) {
  constexpr char kMarkup[] =
      "Mưa lớn <b>bold</b> <img src=x onerror=alert(1)> https://lua-dao.test";
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  SetSummaryAnswer({{kMarkup, {kRainSentence}}});
  content::WebContents* panel = RunCommand();
  ASSERT_TRUE(WaitForStep(panel, "consent"));
  ASSERT_TRUE(
      content::ExecJs(panel,
                      "window.alertCalled = false;"
                      "window.alert = () => { window.alertCalled = true; };"));
  Agree(panel, /*remember=*/false);
  ASSERT_TRUE(WaitForStep(panel, "done"));

  EXPECT_EQ(std::vector<std::string>{kMarkup}, PointTexts(panel));
  EXPECT_EQ(0, content::EvalJs(panel,
                               "document.querySelectorAll('#content b, "
                               "#content img, #content [href], "
                               "#content [src], a').length"));
  RunFor(base::Milliseconds(300));
  EXPECT_EQ(false, content::EvalJs(panel, "window.alertCalled"));
}

// A source for every point.

// The spec's example: a short passage, which is the whole text directive.
// covers: ai-page-summary/a-source-for-every-point#jump-to-the-source
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, SourceJumpScrollsAndHighlights) {
  EXPECT_EQ(std::vector<std::string>{kRainSentence},
            JumpToSource(kRainSentence, "ngan"));
}

// A passage of more than 8 words is found by its first and last 4 words
// (design D7); the highlight still covers the whole passage.
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, LongSourceFoundByItsEnds) {
  EXPECT_EQ(std::vector<std::string>{kLongPassage},
            JumpToSource(kLongPassage, "dai"));
}

// A passage over two paragraphs (two lines of the text sent) is found by
// the first words of the first and the last words of the second.
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, SourceOverTwoParagraphs) {
  const std::vector<std::string> highlights =
      JumpToSource(base::StrCat({kFirstOfTwo, "\n", kSecondOfTwo}), "cuoi");
  ASSERT_EQ(1u, highlights.size());
  EXPECT_EQ(base::StrCat({kFirstOfTwo, " ", kSecondOfTwo}),
            base::CollapseWhitespaceASCII(highlights[0],
                                          /*trim_sequences_with_line_breaks=*/
                                          false));
}

// A passage whose first words are also earlier in the page: the heading of
// its section, which the table of contents at the top shows too. Only the
// passage is highlighted, not the page from the table of contents on (found
// in the run on a real page after task 5.2). The heading is left out of the
// highlight, since it cannot be told from the table of contents' entry, and
// so are the edit links after it, which Chromium does not find (found in a
// second run on the real page).
// covers: ai-page-summary/a-source-for-every-point#passage-whose-first-words-come-earlier
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, PassageWhoseFirstWordsComeEarlier) {
  EXPECT_EQ(std::vector<std::string>{kHistoryParagraph},
            JumpToSource(base::StrCat({kHistoryHeading, "\n", kEditLinks, "\n",
                                       kHistoryParagraph}),
                         "lich-su-doan"));
}

// A passage with a no-break space between two of its first words: the
// highlight still covers it, as Chromium finds a space where the page has a
// no-break space, but not the spaces the page text adds around it (found in
// a third run on the real page).
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, NoBreakSpaceInThePassage) {
  std::vector<std::string> highlights =
      JumpToSource(kFoundingText, "thanh-lap");
  ASSERT_EQ(1u, highlights.size());
  base::ReplaceSubstringsAfterOffset(&highlights[0], 0, "\u00a0", " ");
  EXPECT_EQ(kFoundingHighlight, highlights[0]);
}

// Chromium keeps the highlight of an earlier text directive on a
// same-document navigation; the summary removes it, so that only the passage
// chosen last is highlighted (found in the manual run of task 5.2).
// covers: ai-page-summary/a-source-for-every-point#another-source-moves-the-highlight
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, AnotherSourceMovesTheHighlight) {
  const GURL article = PageUrl("tin-tuc.test", kArticlePath);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), article));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return !tab()->GetContainerBounds().IsEmpty();
  })) << "the page has no size";
  ASSERT_TRUE(content::ExecJs(tab(), "window.trangCu = true"));
  EXPECT_EQ(false, InView("dai"));

  SetSummaryAnswer(
      {{"Chiều nay Hà Nội mưa lớn.", {kRainSentence, kLongPassage}}});
  content::WebContents* panel = RunCommand();
  Agree(panel, /*remember=*/false);
  ASSERT_TRUE(WaitForStep(panel, "done"));
  ASSERT_EQ(
      2, content::EvalJs(panel,
                         "document.querySelectorAll('#content button.source')"
                         ".length"));

  // A page has one connection for its highlights, and a new one ends the
  // one before; the test asks for the highlights only once the tab is at
  // the source, so that it does not end the connection the summary uses.
  // Removing the highlights first takes the directive out of the address,
  // so the tab is at the source when its address has a new directive.
  const auto choose = [&](int index) {
    const GURL before = tab()->GetLastCommittedURL();
    EXPECT_TRUE(content::ExecJs(
        panel, content::JsReplace("document.querySelectorAll("
                                  "'#content button.source')[$1].click()",
                                  index)));
    EXPECT_TRUE(base::test::RunUntil([&] {
      const GURL url = tab()->GetLastCommittedURL();
      return url != before && url.ref().starts_with(":~:text=");
    })) << tab()->GetLastCommittedURL();
  };
  choose(0);
  EXPECT_TRUE(HighlightsBecome({kRainSentence}));

  choose(1);
  EXPECT_TRUE(HighlightsBecome({kLongPassage}));
  EXPECT_EQ(true, InView("dai", /*wait=*/true)) << Geometry("dai");

  // Still the same document, with no new request to the page's server, and
  // the same summary.
  EXPECT_EQ(true, content::EvalJs(tab(), "window.trangCu === true"));
  EXPECT_EQ(1, page_requests());
  EXPECT_EQ("done", content::EvalJs(panel,
                                    "document.getElementById('content')"
                                    ".dataset.step"));
}

// covers: ai-page-summary/a-source-for-every-point#point-without-a-source-in-the-page
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, PointWithoutASourceInThePage) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  SetSummaryAnswer({
      {"Chiều nay Hà Nội mưa lớn.", {kRainSentence}},
      {"Một ý không có nguồn trong trang.", {"Câu này không có trong trang."}},
      {"Đây là bài thử nghiệm.", {"Đây là bài số 1 của trang tin thử nghiệm."}},
  });
  content::WebContents* panel = RunCommand();
  Agree(panel, /*remember=*/false);
  ASSERT_TRUE(WaitForStep(panel, "done"));
  EXPECT_EQ((std::vector<std::string>{"Chiều nay Hà Nội mưa lớn.",
                                      "Đây là bài thử nghiệm."}),
            PointTexts(panel));
}

// Clear messages when no summary is made.

class AiPageSummaryGatewayDownTest : public AiPageSummaryTest {
 protected:
  // Nothing listens there.
  std::string GatewayAddress() override { return "http://127.0.0.1:9/"; }
};

// The browser asks the gateway for its provider before the consent
// question (design D10), so an address that does not answer fails there,
// before anything of the page could be sent.
// covers: ai-page-summary/clear-messages-when-no-summary-is-made#gateway-not-running
IN_PROC_BROWSER_TEST_F(AiPageSummaryGatewayDownTest, GatewayNotRunning) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  content::WebContents* panel = RunCommand();
  ASSERT_TRUE(WaitForStep(panel, "failed"));
  const std::string text = PanelText(panel);
  EXPECT_NE(std::string::npos,
            text.find(Vietnamese(IDS_VIETBROWSER_AI_SUMMARY_ERROR_UNREACHABLE)))
      << text;
  EXPECT_EQ(Vietnamese(IDS_VIETBROWSER_AI_SUMMARY_TRY_AGAIN),
            PrimaryButton(panel));
  EXPECT_TRUE(PointTexts(panel).empty());
}

// covers: ai-page-summary/clear-messages-when-no-summary-is-made#request-limit-reached
IN_PROC_BROWSER_TEST_F(AiPageSummaryTest, RequestLimitReached) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), NewsUrl("tin-tuc.test", 1)));
  SetSummaryError(net::HTTP_TOO_MANY_REQUESTS,
                  R"({"error": "rate_limited", "retry_after_seconds": 1800})");
  content::WebContents* panel = RunCommand();
  const base::Time before = base::Time::Now() + base::Seconds(1800);
  Agree(panel, /*remember=*/false);
  ASSERT_TRUE(WaitForStep(panel, "failed"));
  const base::Time after = base::Time::Now() + base::Seconds(1800);

  const std::string text = PanelText(panel);
  const std::string at_before =
      l10n_util::GetStringFUTF8(IDS_VIETBROWSER_AI_SUMMARY_ERROR_RATE_LIMITED,
                                base::TimeFormatTimeOfDay(before));
  const std::string at_after =
      l10n_util::GetStringFUTF8(IDS_VIETBROWSER_AI_SUMMARY_ERROR_RATE_LIMITED,
                                base::TimeFormatTimeOfDay(after));
  EXPECT_TRUE(text.find(at_before) != std::string::npos ||
              text.find(at_after) != std::string::npos)
      << text;
  EXPECT_EQ(Vietnamese(IDS_VIETBROWSER_AI_SUMMARY_TRY_AGAIN),
            PrimaryButton(panel));
  EXPECT_TRUE(PointTexts(panel).empty());
  EXPECT_EQ(1u, RequestsTo("/v1/summary"));
}

}  // namespace
}  // namespace vietbrowser

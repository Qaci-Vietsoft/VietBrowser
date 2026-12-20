// Browser tests of the AI extension ("Tiện ích AI"): its toolbar button, its
// window-wide side panel and the windows without it (change
// add-ai-side-panel, task 1.2, design D1, D9); the provider list and the
// choice (task 2.1, D4); the provider's website in the panel, where its pages
// may go, sign-in pop-ups and "Mở trong tab" (task 2.2, D2, D3, D8); what the
// panel allows (task 2.3, D5); the quick actions and the consent (tasks 3.2
// to 3.5, D6, D7). Fake providers run on an https test server under names of
// their own, so that no test reaches a real provider.

#include "vietbrowser/browser/ai_panel/ai_panel.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "base/run_loop.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/lock.h"
#include "base/task/sequenced_task_runner.h"
#include "base/test/bind.h"
#include "base/test/run_until.h"
#include "base/test/test_future.h"
#include "base/thread_annotations.h"
#include "base/threading/thread_restrictions.h"
#include "base/time/time.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/renderer_context_menu/render_view_context_menu_test_util.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_id.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_key.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/toolbar/app_menu_model.h"
#include "chrome/browser/ui/toolbar/pinned_toolbar/pinned_toolbar_actions_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/toolbar_button_provider.h"
#include "chrome/browser/ui/views/toolbar/pinned_action_toolbar_button.h"
#include "chrome/browser/ui/views/toolbar/pinned_toolbar_actions_container.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/download/public/common/download_item.h"
#include "components/input/native_web_keyboard_event.h"
#include "components/javascript_dialogs/app_modal_dialog_controller.h"
#include "components/javascript_dialogs/app_modal_dialog_queue.h"
#include "components/javascript_dialogs/app_modal_dialog_view.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/context_menu_params.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/url_loader_interceptor.h"
#include "net/base/filename_util.h"
#include "net/base/url_util.h"
#include "net/dns/mock_host_resolver.h"
#include "net/http/http_status_code.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/common/input/web_input_event.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/clipboard/clipboard.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/base/ui_base_switches.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/events/event_utils.h"
#include "ui/events/keycodes/dom/dom_code.h"
#include "ui/events/keycodes/dom/dom_key.h"
#include "ui/events/keycodes/dom/keycode_converter.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/image/image.h"
#include "ui/shell_dialogs/fake_select_file_dialog.h"
#include "ui/views/controls/button/checkbox.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/combobox/combobox.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/test/button_test_api.h"
#include "ui/views/test/combobox_test_api.h"
#include "ui/views/test/views_test_utils.h"
#include "ui/views/view_utils.h"
#include "url/gurl.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_panel/ai_panel_controller.h"
#include "vietbrowser/browser/ai_panel/ai_panel_view.h"
#include "vietbrowser/browser/ai_panel/prefs.h"
#include "vietbrowser/browser/ai_panel/provider_list.h"
#include "vietbrowser/browser/ai_summary/summary_panel.h"
#include "vietbrowser/browser/frame/vector_icons.h"
#include "vietbrowser/test/system_ui_languages.h"
#include "vietbrowser/test/view_capture.h"

namespace vietbrowser::ai_panel {
namespace {

using net::test_server::BasicHttpResponse;
using net::test_server::HttpRequest;
using net::test_server::HttpResponse;

// The fake providers' names, and the other fake sites.
constexpr char kClaudeHost[] = "claude.test";
constexpr char kChatHost[] = "chatgpt.test";
constexpr char kGeminiHost[] = "gemini.test";
constexpr char kPerplexityHost[] = "perplexity.test";
// The sign-in pages of another company (D3), on the providers' lists.
constexpr char kSignInHost[] = "accounts.test";
constexpr char kNewsHost[] = "tin-tuc.test";
constexpr char kBankHost[] = "ngan-hang.test";

constexpr char kArticleTitle[] = "Hà Nội mưa lớn chiều nay";
constexpr char kArticleFirst[] =
    "Chiều nay một cơn mưa lớn kéo dài hai giờ làm nhiều tuyến phố ngập sâu.";
constexpr char kArticleSecond[] =
    "Các trường học cho học sinh về sớm, xe buýt chạy chậm hơn thường lệ.";

std::string Vietnamese(int message_id) {
  return l10n_util::GetStringUTF8(message_id);
}

std::string Vietnamese(int message_id, const std::string& one) {
  return l10n_util::GetStringFUTF8(message_id, base::UTF8ToUTF16(one));
}

// A request one of the fake sites received.
struct SiteRequest {
  std::string host;
  std::string path;
  // The prompt of a prompt address ("q"), decoded; empty otherwise.
  std::string prompt;
  // The body of an upload.
  std::string body;
};

// Waits a moment, for requests that should not come.
void RunFor(base::TimeDelta delay) {
  base::RunLoop run_loop;
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, run_loop.QuitClosure(), delay);
  run_loop.Run();
}

class NoAccelerators : public ui::AcceleratorProvider {
 public:
  bool GetAcceleratorForCommandId(int command_id,
                                  ui::Accelerator* accelerator) const override {
    return false;
  }
};

template <typename T>
T* FindView(views::View* root) {
  if (T* view = views::AsViewClass<T>(root)) {
    return view;
  }
  for (views::View* child : root->children()) {
    if (T* found = FindView<T>(child)) {
      return found;
    }
  }
  return nullptr;
}

// The controls of `root` that can take the focus but have no name for a
// screen reader. The provider's page is the provider's: it is left out.
std::vector<std::string> Unnamed(views::View* root) {
  std::vector<std::string> unnamed;
  std::vector<views::View*> views = {root};
  while (!views.empty()) {
    views::View* view = views.back();
    views.pop_back();
    if (!view->GetVisible() || views::IsViewClass<views::WebView>(view)) {
      continue;
    }
    for (views::View* child : view->children()) {
      views.push_back(child);
    }
    if (view != root &&
        view->GetFocusBehavior() != views::View::FocusBehavior::NEVER &&
        view->GetViewAccessibility().GetCachedName().empty()) {
      unnamed.push_back(std::string(view->GetClassName()));
    }
  }
  return unnamed;
}

class AiPanelTest : public InProcessBrowserTest {
 protected:
  // The interface language: Vietnamese, the language of the spec's
  // scenarios, unless a test asks for another.
  explicit AiPanelTest(std::string_view language = "vi")
      : language_(language),
        system_languages_(language),
        sites_(net::EmbeddedTestServer::TYPE_HTTPS) {}

  // Whether the test replaces the built-in provider list with the fake one.
  virtual bool UseFakeProviders() { return true; }

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    ASSERT_EQ(language_, g_browser_process->GetApplicationLocale());
    host_resolver()->AddRule("*", "127.0.0.1");
    net::EmbeddedTestServer::ServerCertificateConfig certificate;
    certificate.dns_names = {kClaudeHost,     kChatHost,   kGeminiHost,
                             kPerplexityHost, kSignInHost, kNewsHost,
                             kBankHost};
    sites_.SetSSLConfig(certificate);
    sites_.RegisterRequestHandler(
        base::BindRepeating(&AiPanelTest::HandleSite, base::Unretained(this)));
    ASSERT_TRUE(sites_.Start());
    if (UseFakeProviders()) {
      providers_.emplace(FakeProviders());
    }
    GiveWindowASize(browser());
  }

  void TearDownOnMainThread() override {
    ASSERT_TRUE(sites_.ShutdownAndWaitUntilComplete());
    InProcessBrowserTest::TearDownOnMainThread();
  }

  // Under the headless platform a test window is 500 dip wide and only as
  // tall as its toolbar: each window first gets the captures' size.
  void GiveWindowASize(BrowserWindowInterface* window) {
    window->GetWindow()->SetBounds(gfx::Rect(0, 0, 1400, 900));
    views::test::RunScheduledLayout(
        BrowserView::GetBrowserViewForBrowser(window));
  }

  // The fake sites.

  GURL SiteUrl(std::string_view host, std::string_view path) {
    return sites_.GetURL(host, path);
  }

  Provider FakeProvider(std::string id,
                        std::string name,
                        std::string company,
                        const char* host,
                        std::string prompt_path) {
    Provider provider;
    provider.id = std::move(id);
    provider.name = std::move(name);
    provider.company = std::move(company);
    provider.line_vi = base::StrCat({"Trợ lý ", provider.name});
    provider.line_en = base::StrCat({provider.name, " assistant"});
    provider.home = SiteUrl(host, "/home");
    provider.hosts = {host};
    provider.sign_in_hosts = {kSignInHost};
    if (!prompt_path.empty()) {
      provider.prompt_url = SiteUrl(host, prompt_path).spec() + "?q={prompt}";
    }
    provider.max_prompt_url_bytes = 8000;
    return provider;
  }

  // The fake list, in the built-in list's order; Gemini has no prompt
  // address, as in the built-in list.
  std::vector<Provider> FakeProviders() {
    std::vector<Provider> providers;
    providers.push_back(
        FakeProvider("claude", "Claude", "Anthropic", kClaudeHost, "/new"));
    providers.push_back(
        FakeProvider("chatgpt", "ChatGPT", "OpenAI", kChatHost, "/"));
    providers.push_back(
        FakeProvider("gemini", "Gemini", "Google", kGeminiHost, ""));
    providers.push_back(FakeProvider("perplexity", "Perplexity",
                                     "Perplexity AI", kPerplexityHost,
                                     "/search"));
    return providers;
  }

  static int ProviderIndex(std::string_view id) {
    const std::vector<Provider>& providers = Providers();
    for (size_t i = 0; i < providers.size(); ++i) {
      if (providers[i].id == id) {
        return static_cast<int>(i);
      }
    }
    return -1;
  }

  std::vector<SiteRequest> Requests() {
    base::AutoLock lock(lock_);
    return requests_;
  }

  std::vector<SiteRequest> RequestsTo(std::string_view host,
                                      std::string_view path) {
    std::vector<SiteRequest> found;
    for (const SiteRequest& request : Requests()) {
      if (request.host == host && request.path == path) {
        found.push_back(request);
      }
    }
    return found;
  }

  // The prompts a provider received through its prompt address.
  std::vector<std::string> PromptsTo(std::string_view host) {
    std::vector<std::string> prompts;
    for (const SiteRequest& request : Requests()) {
      if (request.host == host && !request.prompt.empty()) {
        prompts.push_back(request.prompt);
      }
    }
    return prompts;
  }

  // A long article: `paragraphs` paragraphs after the two of the short one.
  void SetArticleLength(int paragraphs) {
    base::AutoLock lock(lock_);
    extra_paragraphs_ = paragraphs;
  }

  std::unique_ptr<HttpResponse> HandleSite(const HttpRequest& request) {
    const GURL url = request.GetURL();
    std::string host;
    if (auto it = request.headers.find("Host"); it != request.headers.end()) {
      host = std::string(base::SplitStringPiece(it->second, ":",
                                                base::TRIM_WHITESPACE,
                                                base::SPLIT_WANT_ALL)
                             .front());
    }
    SiteRequest record;
    record.host = host;
    record.path = url.path();
    net::GetValueForKeyInQuery(url, "q", &record.prompt);
    record.body = request.content;
    int extra_paragraphs = 0;
    {
      base::AutoLock lock(lock_);
      requests_.push_back(record);
      extra_paragraphs = extra_paragraphs_;
    }

    auto response = std::make_unique<BasicHttpResponse>();
    response->set_content_type("text/html; charset=utf-8");
    const bool signed_in =
        request.headers.contains("Cookie") &&
        request.headers.at("Cookie").find("session=1") != std::string::npos;

    if (host == kNewsHost) {
      std::string article = base::StrCat(
          {"<!doctype html><meta charset=utf-8><title>", kArticleTitle,
           "</title><article><h1>", kArticleTitle, "</h1><p id=first>",
           kArticleFirst, "</p><p id=second>", kArticleSecond, "</p>"});
      for (int i = 0; i < extra_paragraphs; ++i) {
        base::StrAppend(&article,
                        {"<p>Đoạn ", base::NumberToString(i),
                         ": người dân được khuyên ở trong nhà, tránh các "
                         "tuyến đường thấp và theo dõi tin thời tiết.</p>"});
      }
      article += "</article>";
      response->set_content(article);
      return response;
    }
    if (host == kBankHost) {
      response->set_content(
          "<!doctype html><meta charset=utf-8><title>Đăng nhập</title>"
          "<p id=first>Đăng nhập vào ngân hàng điện tử.</p><form>"
          "<input name=user autocomplete=username>"
          "<input type=password name=pass autocomplete=current-password>"
          "<button>Đăng nhập</button></form>");
      return response;
    }
    if (host == kSignInHost) {
      // Another company's sign-in, in a pop-up of the provider's page: it
      // tells the page and closes.
      response->set_content(
          "<!doctype html><meta charset=utf-8><title>Đăng nhập</title>"
          "<button id=continue onclick=\"window.opener.postMessage("
          "'signed-in', '*'); window.close();\">Tiếp tục</button>");
      return response;
    }
    // A provider.
    if (url.path() == "/login" || url.path() == "/logout") {
      response->set_code(net::HTTP_FOUND);
      response->AddCustomHeader("Location", "/home");
      response->AddCustomHeader("Set-Cookie",
                                url.path() == "/login"
                                    ? "session=1; Path=/; Secure; SameSite=Lax"
                                    : "session=0; Path=/; Secure; Max-Age=0");
      return response;
    }
    if (url.path() == "/redirect") {
      std::string to;
      net::GetValueForKeyInQuery(url, "to", &to);
      response->set_code(net::HTTP_FOUND);
      response->AddCustomHeader("Location", to);
      return response;
    }
    if (url.path() == "/download") {
      response->set_content_type("application/octet-stream");
      response->AddCustomHeader("Content-Disposition",
                                "attachment; filename=ghi-chu.txt");
      response->set_content("ghi chú");
      return response;
    }
    const std::string news = sites_.GetURL(kNewsHost, "/bai.html").spec();
    response->set_content(base::StrCat(
        {"<!doctype html><meta charset=utf-8><title>",
         host,
         "</title><p id=state>",
         signed_in ? "signed in" : "signed out",
         "</p><a id=out href='",
         news,
         "?link'>tin</a>",
         "<a id=out-blank target=_blank href='",
         news,
         "?blank'>tin</a>",
         "<a id=download href=/download>tải</a>",
         "<button id=signin onclick=\"window.open('",
         sites_.GetURL(kSignInHost, "/popup").spec(),
         "', 'signin', 'popup,width=400,height=500')\">Google</button>",
         "<input type=file id=file>",
         "<script>",
         "addEventListener('message', e => {",
         "  if (e.data === 'signed-in') location.href = '/login'; });",
         "document.getElementById('file').onchange = async e => {",
         "  const file = e.target.files[0];",
         "  await fetch('/upload', {method: 'POST', body: await file.text()});",
         "  document.title = 'uploaded'; };",
         "</script>"}));
    return response;
  }

  // The browser's parts.

  BrowserView* browser_view(BrowserWindowInterface* window = nullptr) {
    return BrowserView::GetBrowserViewForBrowser(window ? window : browser());
  }
  PinnedToolbarActionsModel* model() {
    return PinnedToolbarActionsModel::Get(browser()->GetProfile());
  }
  PinnedToolbarActionsContainer* pinned(
      BrowserWindowInterface* window = nullptr) {
    return static_cast<PinnedToolbarActionsContainer*>(
        browser_view(window)
            ->toolbar_button_provider()
            ->GetPinnedToolbarActions());
  }
  // The AI button while it is shown and laid out.
  PinnedActionToolbarButton* button() {
    PinnedActionToolbarButton* button =
        pinned()->GetButtonFor(kActionShowVietBrowserAiPanel);
    return button && button->GetVisible() && !button->size().IsEmpty()
               ? button
               : nullptr;
  }
  bool ButtonSettled() {
    return button() && !pinned()->GetAnimatingLayoutManager()->is_animating();
  }
  AiPanelController* controller() { return AiPanelController::From(browser()); }
  AiPanelView* panel_view() { return FindView<AiPanelView>(browser_view()); }
  bool PanelShown() {
    return SidePanelUI::From(browser())->IsSidePanelEntryShowing(
               SidePanelEntryKey(SidePanelEntryId::kVietBrowserAiPanel)) &&
           panel_view() && panel_view()->GetVisible();
  }
  content::WebContents* provider_page() {
    return controller()->provider_contents();
  }
  content::WebContents* tab() {
    return browser()->GetTabStripModel()->GetActiveWebContents();
  }

  static void Click(views::Button* button) {
    views::test::ButtonTestApi(button).NotifyClick(
        ui::MouseEvent(ui::EventType::kMousePressed, gfx::Point(), gfx::Point(),
                       ui::EventTimeForNow(), ui::EF_LEFT_MOUSE_BUTTON,
                       ui::EF_LEFT_MOUSE_BUTTON));
  }

  // Opens the panel with the app menu's command, and waits for it.
  void OpenPanel() {
    chrome::ExecuteCommand(browser(), IDC_VIETBROWSER_AI_PANEL);
    ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }))
        << "the AI panel did not open";
  }

  // Waits for the panel's page to show `path` on `host`, loaded.
  [[nodiscard]] bool WaitForProviderPage(std::string_view host,
                                         std::string_view path) {
    return base::test::RunUntil([&] {
      content::WebContents* page = provider_page();
      return page && !page->IsLoading() &&
             page->GetLastCommittedURL().host() == host &&
             page->GetLastCommittedURL().path() == path;
    });
  }

  // Opens the panel and chooses the provider `id` in its list.
  void OpenWith(std::string_view id) {
    OpenPanel();
    ASSERT_TRUE(panel_view()->chooser()->GetVisible());
    const int index = ProviderIndex(id);
    ASSERT_GE(index, 0);
    Click(panel_view()->chooser_buttons()[index]);
    ASSERT_TRUE(WaitForProviderPage(FindProvider(id)->home.host(), "/home"));
  }

  // The panel page's sign-in state, as the fake provider shows it.
  std::string PageState(content::WebContents* page) {
    return content::EvalJs(page, "document.getElementById('state').textContent")
        .ExtractString();
  }

  // Whether the app menu of `window` has the AI item.
  static bool AppMenuOffers(BrowserWindowInterface* window, int command) {
    NoAccelerators accelerators;
    AppMenuModel model(&accelerators, window);
    model.Init();
    return model.GetIndexOfCommandId(command).has_value();
  }

  // The context menu of text selected on `contents`.
  static std::unique_ptr<TestRenderViewContextMenu> SelectionMenu(
      content::WebContents* contents,
      const std::u16string& selection) {
    content::ContextMenuParams params;
    params.page_url = contents->GetLastCommittedURL();
    params.frame_url = params.page_url;
    params.selection_text = selection;
    auto menu = std::make_unique<TestRenderViewContextMenu>(
        *contents->GetPrimaryMainFrame(), params);
    menu->Init();
    return menu;
  }

  // "Hỏi Tiện ích AI" on `text`, selected on the current tab, as the
  // selection's context menu runs it (SelectionSent checks the menu itself).
  void AskAbout(std::string_view text) {
    AskAboutSelection(tab(), base::UTF8ToUTF16(text));
  }

  // The buttons of the panel's header: only "Mở trong tab" since task 3.6.
  std::vector<std::u16string> HeaderButtons() {
    std::vector<std::u16string> names;
    std::vector<views::View*> pending = {panel_view()->header()};
    while (!pending.empty()) {
      views::View* view = pending.back();
      pending.pop_back();
      if (views::Button::AsButton(view) && view->GetVisible()) {
        names.push_back(view->GetViewAccessibility().GetCachedName());
      }
      // The provider menu is one control; the arrow it draws inside is not
      // a button of its own (it never takes focus).
      if (views::IsViewClass<views::Combobox>(view)) {
        continue;
      }
      for (views::View* child : view->children()) {
        pending.push_back(child);
      }
    }
    return names;
  }

  // Every control of the button and of the panel, in each of its states
  // (the chooser, the header with a provider, the consent request), has a
  // name for a screen reader, in the interface's language (task 5.1).
  void ExpectEveryControlNamed() {
    ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
    // The button's name, which Chromium follows with "pinned".
    const std::u16string button_name =
        button()->GetViewAccessibility().GetCachedName();
    EXPECT_TRUE(button_name.starts_with(AiPanelTitle())) << button_name;
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                             SiteUrl(kNewsHost, "/bai.html")));
    OpenPanel();
    ASSERT_TRUE(panel_view()->chooser()->GetVisible());
    EXPECT_EQ(Unnamed(panel_view()), std::vector<std::string>())
        << "the chooser";
    const std::u16string claude = panel_view()
                                      ->chooser_buttons()[0]
                                      ->GetViewAccessibility()
                                      .GetCachedName();
    EXPECT_NE(claude.find(base::UTF8ToUTF16(Providers()[0].name)),
              std::u16string::npos)
        << claude;

    Click(panel_view()->chooser_buttons()[0]);
    ASSERT_TRUE(WaitForProviderPage(kClaudeHost, "/home"));
    ASSERT_TRUE(panel_view()->header()->GetVisible());
    EXPECT_EQ(Unnamed(panel_view()), std::vector<std::string>())
        << "the header";
    EXPECT_EQ(
        panel_view()->provider_menu()->GetViewAccessibility().GetCachedName(),
        l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_PROVIDER_MENU));
    EXPECT_EQ(
        panel_view()->open_in_tab()->GetViewAccessibility().GetCachedName(),
        l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_OPEN_IN_TAB));

    AskAbout(kArticleSecond);
    ASSERT_TRUE(base::test::RunUntil(
        [&] { return panel_view()->consent()->GetVisible(); }));
    EXPECT_EQ(Unnamed(panel_view()), std::vector<std::string>())
        << "the consent request";
    EXPECT_EQ(
        panel_view()->consent_agree()->GetViewAccessibility().GetCachedName(),
        l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_CONSENT_AGREE));
    EXPECT_FALSE(panel_view()
                     ->consent_remember()
                     ->GetViewAccessibility()
                     .GetCachedName()
                     .empty());
  }

  static std::u16string LabelText(views::Label* label) {
    return label && label->GetVisible() ? std::u16string(label->GetText())
                                        : std::u16string();
  }

  const std::string language_;
  ScopedSystemUiLanguages system_languages_;
  net::EmbeddedTestServer sites_;
  std::optional<ScopedProvidersForTesting> providers_;

 private:
  base::Lock lock_;
  std::vector<SiteRequest> requests_ GUARDED_BY(lock_);
  int extra_paragraphs_ GUARDED_BY(lock_) = 0;
};

// The button (task 1.2).

// covers: ai-side-panel/ai-button-on-the-toolbar#opening-from-the-toolbar
IN_PROC_BROWSER_TEST_F(AiPanelTest, OpeningFromTheToolbar) {
  // A new profile has the button pinned, after the Health button.
  EXPECT_TRUE(model()->Contains(kActionShowVietBrowserAiPanel));
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }))
      << "the AI button is not shown";
  PinnedActionToolbarButton* ai = button();
  EXPECT_EQ(ai->GetTooltipText(), AiPanelTitle());
  EXPECT_EQ(base::UTF16ToUTF8(AiPanelTitle()),
            Vietnamese(IDS_VIETBROWSER_AI_PANEL_TITLE));
  const std::optional<ui::ImageModel>& image =
      ai->GetImageModel(views::Button::STATE_NORMAL);
  ASSERT_TRUE(image.has_value() && image->IsVectorIcon());
  EXPECT_EQ(image->GetVectorIcon().vector_icon(),
            &kVietbrowserFrameAiPanelIcon);
  views::View* health = pinned()->GetButtonFor(kActionShowVietBrowserHealth);
  ASSERT_TRUE(health);
  EXPECT_LT(health->GetBoundsInScreen().x(), ai->GetBoundsInScreen().x());
  EXPECT_FALSE(ai->IsActive());

  Click(ai);
  ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }))
      << "the AI panel did not open";
  // On the window's side, with the button shown as pressed.
  EXPECT_TRUE(base::test::RunUntil([&] { return ai->IsActive(); }))
      << "the AI button is not shown as pressed";
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return !panel_view()->GetBoundsInScreen().IsEmpty(); }));
  EXPECT_FALSE(browser_view()
                   ->GetActiveContentsWebView()
                   ->GetBoundsInScreen()
                   .Intersects(panel_view()->GetBoundsInScreen()));

  // Pressing it again closes the panel.
  Click(ai);
  EXPECT_TRUE(base::test::RunUntil([&] { return !PanelShown(); }))
      << "the AI panel did not close";
}

// covers: ai-side-panel/ai-button-on-the-toolbar#unpinned-button
IN_PROC_BROWSER_TEST_F(AiPanelTest, UnpinnedButton) {
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  model()->UpdatePinnedState(kActionShowVietBrowserAiPanel, false);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return !button() && !pinned()->GetAnimatingLayoutManager()->is_animating();
  })) << "the AI button is still shown after unpinning";

  // The app menu's item, with the button's name and icon.
  NoAccelerators accelerators;
  AppMenuModel menu(&accelerators, browser());
  menu.Init();
  const std::optional<size_t> index =
      menu.GetIndexOfCommandId(IDC_VIETBROWSER_AI_PANEL);
  ASSERT_TRUE(index.has_value()) << "no AI item in the app menu";
  EXPECT_EQ(menu.GetLabelAt(*index), AiPanelTitle());
  EXPECT_TRUE(menu.IsEnabledAt(*index));
  const ui::ImageModel icon = menu.GetIconAt(*index);
  ASSERT_TRUE(icon.IsVectorIcon());
  EXPECT_EQ(icon.GetVectorIcon().vector_icon(), &kVietbrowserFrameAiPanelIcon);
  // Under "In" ("Print").
  const std::optional<size_t> print = menu.GetIndexOfCommandId(IDC_PRINT);
  ASSERT_TRUE(print.has_value());
  EXPECT_EQ(*print + 1, *index);

  menu.ExecuteCommand(IDC_VIETBROWSER_AI_PANEL, 0);
  ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }))
      << "the AI panel did not open from the app menu";
  // The button shows while the panel is open.
  EXPECT_TRUE(base::test::RunUntil([&] { return button() != nullptr; }))
      << "the unpinned AI button is not shown while the panel is open";
  EXPECT_FALSE(model()->Contains(kActionShowVietBrowserAiPanel));

  chrome::ExecuteCommand(browser(), IDC_VIETBROWSER_AI_PANEL);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return !PanelShown() && !button() &&
           !pinned()->GetAnimatingLayoutManager()->is_animating();
  })) << "the unpinned AI button stayed after the panel closed";
}

// covers: ai-side-panel/not-offered-where-pages-may-be-private#incognito-window
IN_PROC_BROWSER_TEST_F(AiPanelTest, IncognitoWindow) {
  BrowserWindowInterface* incognito = CreateIncognitoBrowser();
  GiveWindowASize(incognito);
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(incognito, SiteUrl(kNewsHost, "/bai.html")));
  EXPECT_FALSE(AiPanelController::From(incognito));
  EXPECT_FALSE(IsOfferedInWindow(incognito));
  EXPECT_FALSE(pinned(incognito)->GetButtonFor(kActionShowVietBrowserAiPanel));
  EXPECT_FALSE(AppMenuOffers(incognito, IDC_VIETBROWSER_AI_PANEL));
  // The selection's item is not offered either (task 3.3).
  EXPECT_FALSE(
      SelectionMenu(incognito->GetTabStripModel()->GetActiveWebContents(),
                    base::UTF8ToUTF16(std::string(kArticleFirst)))
          ->IsItemPresent(IDC_VIETBROWSER_AI_ASK_SELECTION));
  // The command does nothing there.
  chrome::ExecuteCommand(incognito, IDC_VIETBROWSER_AI_PANEL);
  RunFor(base::Milliseconds(300));
  EXPECT_FALSE(SidePanelUI::From(incognito)->IsSidePanelEntryShowing(
      SidePanelEntryKey(SidePanelEntryId::kVietBrowserAiPanel)));

  // The normal window still has both.
  EXPECT_TRUE(IsOfferedInWindow(browser()));
  EXPECT_TRUE(AppMenuOffers(browser(), IDC_VIETBROWSER_AI_PANEL));
}

// covers: ai-side-panel/not-offered-where-pages-may-be-private#incognito-window
// (the same in a guest window)
IN_PROC_BROWSER_TEST_F(AiPanelTest, GuestWindow) {
  BrowserWindowInterface* guest = CreateGuestBrowser();
  GiveWindowASize(guest);
  EXPECT_FALSE(AiPanelController::From(guest));
  EXPECT_FALSE(IsOfferedInWindow(guest));
  EXPECT_FALSE(pinned(guest)->GetButtonFor(kActionShowVietBrowserAiPanel));
  EXPECT_FALSE(AppMenuOffers(guest, IDC_VIETBROWSER_AI_PANEL));
}

// The provider list and the choice (task 2.1).

class AiPanelBuiltInListTest : public AiPanelTest {
 protected:
  bool UseFakeProviders() override { return false; }
};

// covers: ai-side-panel/choosing-a-provider#first-opening
IN_PROC_BROWSER_TEST_F(AiPanelBuiltInListTest, FirstOpening) {
  OpenPanel();
  AiPanelView* view = panel_view();
  EXPECT_TRUE(view->chooser()->GetVisible());
  EXPECT_FALSE(view->header()->GetVisible());
  // The four providers, in order, each with its name and its line.
  const std::vector<std::string> names = {"Claude", "ChatGPT", "Gemini",
                                          "Perplexity"};
  ASSERT_EQ(view->chooser_buttons().size(), names.size());
  for (size_t i = 0; i < names.size(); ++i) {
    EXPECT_EQ(base::UTF16ToUTF8(view->chooser_buttons()[i]->GetText()),
              names[i]);
    const std::string accessible = base::UTF16ToUTF8(
        view->chooser_buttons()[i]->GetViewAccessibility().GetCachedName());
    EXPECT_NE(accessible.find(names[i]), std::string::npos) << accessible;
    EXPECT_NE(accessible.find(Providers()[i].line_vi), std::string::npos)
        << accessible;
  }
  // No provider page is loaded.
  EXPECT_FALSE(controller()->provider_contents());
  EXPECT_FALSE(controller()->GetProvider());
}

// covers: ai-side-panel/providers-come-with-the-build#no-list-from-the-network
IN_PROC_BROWSER_TEST_F(AiPanelBuiltInListTest, NoListFromTheNetwork) {
  std::vector<GURL> requested;
  content::URLLoaderInterceptor watcher(base::BindLambdaForTesting(
      [&](content::URLLoaderInterceptor::RequestParams* params) {
        requested.push_back(params->url_request.url);
        return false;
      }));
  OpenPanel();
  ASSERT_EQ(panel_view()->chooser_buttons().size(), 4u);
  for (const raw_ptr<views::MdTextButton>& button :
       panel_view()->chooser_buttons()) {
    EXPECT_FALSE(button->GetText().empty());
  }
  RunFor(base::Seconds(1));
  // Nothing was fetched, from the providers or from anywhere else.
  for (const GURL& url : requested) {
    EXPECT_FALSE(url.SchemeIsHTTPOrHTTPS()) << url;
  }
  EXPECT_TRUE(Requests().empty());
}

// The choice is kept by the profile, across a restart.
IN_PROC_BROWSER_TEST_F(AiPanelTest, PRE_ChoiceRemembered) {
  OpenWith("perplexity");
  EXPECT_EQ(GetChosenProvider(*browser()->GetProfile()->GetPrefs()),
            "perplexity");
}

// covers: ai-side-panel/choosing-a-provider#choice-remembered
IN_PROC_BROWSER_TEST_F(AiPanelTest, ChoiceRemembered) {
  // Nothing is loaded before the panel opens.
  EXPECT_FALSE(controller()->provider_contents());
  OpenPanel();
  EXPECT_FALSE(panel_view()->chooser()->GetVisible());
  EXPECT_TRUE(panel_view()->header()->GetVisible());
  ASSERT_TRUE(WaitForProviderPage(kPerplexityHost, "/home"));
  EXPECT_EQ(panel_view()->provider_menu()->GetSelectedIndex(),
            static_cast<size_t>(ProviderIndex("perplexity")));
  EXPECT_EQ(LabelText(panel_view()->host()),
            base::UTF8ToUTF16(std::string(kPerplexityHost)));
}

// covers: ai-side-panel/choosing-a-provider#changing-provider
IN_PROC_BROWSER_TEST_F(AiPanelTest, ChangingProvider) {
  OpenWith("claude");
  views::test::ComboboxTestApi(panel_view()->provider_menu())
      .PerformActionAt(ProviderIndex("gemini"));
  ASSERT_TRUE(WaitForProviderPage(kGeminiHost, "/home"));
  EXPECT_EQ(GetChosenProvider(*browser()->GetProfile()->GetPrefs()), "gemini");
  EXPECT_EQ(panel_view()->web_view()->web_contents(), provider_page());
  EXPECT_EQ(LabelText(panel_view()->host()),
            base::UTF8ToUTF16(std::string(kGeminiHost)));
}

// The provider's website in the panel (task 2.2).

// covers: ai-side-panel/one-panel-for-the-window#switching-tabs
IN_PROC_BROWSER_TEST_F(AiPanelTest, SwitchingTabs) {
  OpenWith("claude");
  ASSERT_TRUE(content::ExecJs(provider_page(), "location.href = '/chat/1'"));
  ASSERT_TRUE(WaitForProviderPage(kClaudeHost, "/chat/1"));
  content::WebContents* const page = provider_page();

  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), SiteUrl(kNewsHost, "/bai.html"),
      WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  browser()->GetTabStripModel()->ActivateTabAt(0);
  browser()->GetTabStripModel()->ActivateTabAt(1);
  RunFor(base::Milliseconds(300));

  EXPECT_TRUE(PanelShown());
  EXPECT_EQ(provider_page(), page);
  EXPECT_EQ(panel_view()->web_view()->web_contents(), page);
  EXPECT_EQ(page->GetLastCommittedURL().path(), "/chat/1");
  EXPECT_EQ(RequestsTo(kClaudeHost, "/chat/1").size(), 1u);
}

// covers: ai-side-panel/one-panel-for-the-window#closed-and-reopened
IN_PROC_BROWSER_TEST_F(AiPanelTest, ClosedAndReopened) {
  OpenWith("chatgpt");
  ASSERT_TRUE(content::ExecJs(provider_page(), "location.href = '/c/7'"));
  ASSERT_TRUE(WaitForProviderPage(kChatHost, "/c/7"));
  content::WebContents* const page = provider_page();

  chrome::ExecuteCommand(browser(), IDC_VIETBROWSER_AI_PANEL);
  ASSERT_TRUE(base::test::RunUntil([&] { return !PanelShown(); }));
  OpenPanel();
  EXPECT_EQ(provider_page(), page);
  EXPECT_EQ(panel_view()->web_view()->web_contents(), page);
  EXPECT_EQ(page->GetLastCommittedURL().path(), "/c/7");
  RunFor(base::Milliseconds(300));
  // Neither page was loaded again.
  EXPECT_EQ(RequestsTo(kChatHost, "/home").size(), 1u);
  EXPECT_EQ(RequestsTo(kChatHost, "/c/7").size(), 1u);
}

// covers:
// ai-side-panel/the-real-provider-website-and-account#already-signed-in-on-a-tab
IN_PROC_BROWSER_TEST_F(AiPanelTest, AlreadySignedInOnATab) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kChatHost, "/login")));
  ASSERT_EQ(PageState(tab()), "signed in");
  OpenWith("chatgpt");
  EXPECT_EQ(PageState(provider_page()), "signed in");
}

// covers:
// ai-side-panel/the-real-provider-website-and-account#signed-out-in-the-panel
IN_PROC_BROWSER_TEST_F(AiPanelTest, SignedOutInThePanel) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kClaudeHost, "/login")));
  OpenWith("claude");
  ASSERT_EQ(PageState(provider_page()), "signed in");
  ASSERT_TRUE(content::ExecJs(provider_page(), "location.href = '/logout'"));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return !provider_page()->IsLoading() &&
           PageState(provider_page()) == "signed out";
  }));

  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kClaudeHost, "/home")));
  EXPECT_EQ(PageState(tab()), "signed out");
}

// covers: ai-side-panel/sign-in-through-another-company#sign-in-with-google
IN_PROC_BROWSER_TEST_F(AiPanelTest, SignInWithGoogle) {
  OpenWith("perplexity");
  ASSERT_EQ(PageState(provider_page()), "signed out");

  // "Continue with Google" opens the sign-in host in a pop-up window.
  ui_test_utils::BrowserCreatedObserver created;
  ASSERT_TRUE(content::ExecJs(provider_page(),
                              "document.getElementById('signin').click()"));
  BrowserWindowInterface* popup = created.Wait();
  ASSERT_TRUE(popup);
  EXPECT_EQ(popup->GetType(), BrowserWindowInterface::TYPE_POPUP);
  content::WebContents* sign_in =
      popup->GetTabStripModel()->GetActiveWebContents();
  ASSERT_TRUE(content::WaitForLoadStop(sign_in));
  EXPECT_EQ(sign_in->GetLastCommittedURL().host(), kSignInHost);

  // Completing the sign-in there signs the panel's page in.
  ASSERT_TRUE(
      content::ExecJs(sign_in, "document.getElementById('continue').click()"));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return !provider_page()->IsLoading() &&
           provider_page()->GetLastCommittedURL().path() == "/home" &&
           PageState(provider_page()) == "signed in";
  })) << "the panel did not come back signed in";
  EXPECT_EQ(provider_page()->GetLastCommittedURL().host(), kPerplexityHost);
  EXPECT_EQ(panel_view()->web_view()->web_contents(), provider_page());
}

// covers: ai-side-panel/other-sites-open-in-a-tab#link-in-an-answer
IN_PROC_BROWSER_TEST_F(AiPanelTest, LinkInAnAnswer) {
  OpenWith("perplexity");
  TabStripModel* tabs = browser()->GetTabStripModel();
  ASSERT_EQ(tabs->count(), 1);
  const GURL news = SiteUrl(kNewsHost, "/bai.html");

  struct Way {
    std::string script;
    std::string query;
  };
  const std::vector<Way> ways = {
      // A link, as in an answer.
      {"document.getElementById('out').click()", "link"},
      // A link that opens a new tab of its own.
      {"document.getElementById('out-blank').click()", "blank"},
      // A redirect from the provider's own address.
      {base::StrCat({"location.href = '/redirect?to=",
                     base::EscapeQueryParamValue(news.spec() + "?redirect",
                                                 /*use_plus=*/false),
                     "'"}),
       "redirect"},
      // A script navigation.
      {base::StrCat({"location.href = '", news.spec(), "?script'"}), "script"},
  };
  for (const Way& way : ways) {
    SCOPED_TRACE(way.query);
    const int before = tabs->count();
    ASSERT_TRUE(content::ExecJs(provider_page(), way.script));
    ASSERT_TRUE(base::test::RunUntil([&] {
      return tabs->count() == before + 1 &&
             !tabs->GetActiveWebContents()->IsLoading();
    })) << "no new tab";
    content::WebContents* opened = tabs->GetActiveWebContents();
    EXPECT_EQ(opened->GetLastCommittedURL().host(), kNewsHost);
    EXPECT_EQ(opened->GetLastCommittedURL().query(), way.query);
    // The panel still shows Perplexity.
    ASSERT_TRUE(WaitForProviderPage(kPerplexityHost, "/home"));
    EXPECT_EQ(panel_view()->web_view()->web_contents(), provider_page());
  }
}

// covers: ai-side-panel/open-in-a-tab#moving-a-conversation-to-a-tab
IN_PROC_BROWSER_TEST_F(AiPanelTest, MovingAConversationToATab) {
  OpenWith("claude");
  ASSERT_TRUE(content::ExecJs(provider_page(), "location.href = '/chat/42'"));
  ASSERT_TRUE(WaitForProviderPage(kClaudeHost, "/chat/42"));
  EXPECT_EQ(base::UTF16ToUTF8(panel_view()->open_in_tab()->GetText()),
            Vietnamese(IDS_VIETBROWSER_AI_PANEL_OPEN_IN_TAB));

  TabStripModel* tabs = browser()->GetTabStripModel();
  Click(panel_view()->open_in_tab());
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tabs->count() == 2 && !tabs->GetActiveWebContents()->IsLoading();
  }));
  EXPECT_EQ(tabs->GetActiveWebContents()->GetLastCommittedURL(),
            SiteUrl(kClaudeHost, "/chat/42"));
  EXPECT_EQ(provider_page()->GetLastCommittedURL().path(), "/chat/42");
}

// What the panel allows (task 2.3).

// covers: ai-side-panel/what-the-panel-allows#uploading-a-file
IN_PROC_BROWSER_TEST_F(AiPanelTest, UploadingAFile) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  base::ScopedTempDir dir;
  ASSERT_TRUE(dir.CreateUniqueTempDir());
  const base::FilePath file = dir.GetPath().AppendASCII("ghi-chu.txt");
  ASSERT_TRUE(base::WriteFile(file, "nội dung tệp"));

  ui::FakeSelectFileDialog::Factory* factory =
      ui::FakeSelectFileDialog::RegisterFactory();
  OpenWith("chatgpt");
  base::RunLoop opened;
  factory->SetOpenCallback(opened.QuitClosure());
  ASSERT_TRUE(content::ExecJs(provider_page(),
                              "document.getElementById('file').click()"));
  opened.Run();
  ASSERT_TRUE(factory->GetLastDialog());
  factory->GetLastDialog()->CallMultiFilesSelected({file});
  ASSERT_TRUE(base::test::RunUntil([&] {
    return provider_page()->GetTitle() == u"uploaded";
  })) << "the file was not uploaded";
  const std::vector<SiteRequest> uploads = RequestsTo(kChatHost, "/upload");
  ASSERT_EQ(uploads.size(), 1u);
  EXPECT_EQ(uploads[0].body, "nội dung tệp");
}

// covers: ai-side-panel/what-the-panel-allows#microphone-asked-for
IN_PROC_BROWSER_TEST_F(AiPanelTest, MicrophoneAskedFor) {
  OpenWith("gemini");
  EXPECT_EQ(content::EvalJs(provider_page(),
                            "navigator.mediaDevices.getUserMedia({audio: true})"
                            "  .then(() => 'granted', e => e.name)"),
            "NotAllowedError");
  ASSERT_TRUE(base::test::RunUntil([&] {
    return controller()->notice() == AiPanelController::Notice::kDeviceRefused;
  }));
  EXPECT_EQ(base::UTF16ToUTF8(LabelText(panel_view()->notice())),
            Vietnamese(IDS_VIETBROWSER_AI_PANEL_NOTICE_DEVICE));
  // No prompt: the browser shows no dialog and the tab is as it was.
  EXPECT_FALSE(javascript_dialogs::AppModalDialogQueue::GetInstance()
                   ->HasActiveDialog());
  EXPECT_EQ(browser()->GetTabStripModel()->count(), 1);
}

// A download from the provider's page reaches the browser's downloads.
IN_PROC_BROWSER_TEST_F(AiPanelTest, DownloadFromTheProvider) {
  OpenWith("claude");
  content::DownloadManager* downloads =
      browser()->GetProfile()->GetDownloadManager();
  ASSERT_TRUE(content::ExecJs(provider_page(),
                              "document.getElementById('download').click()"));
  ASSERT_TRUE(base::test::RunUntil([&] {
    content::DownloadManager::DownloadVector items;
    downloads->GetAllDownloads(&items);
    return items.size() == 1 &&
           items[0]->GetState() == download::DownloadItem::COMPLETE;
  })) << "the download did not complete";
  content::DownloadManager::DownloadVector items;
  downloads->GetAllDownloads(&items);
  EXPECT_EQ(items[0]->GetURL(), SiteUrl(kClaudeHost, "/download"));
  // The panel still shows the provider.
  EXPECT_EQ(provider_page()->GetLastCommittedURL().path(), "/home");
}

// An alert() from the provider's page is shown and can be closed.
IN_PROC_BROWSER_TEST_F(AiPanelTest, AlertShownAndClosed) {
  OpenWith("claude");
  content::ExecuteScriptAsync(provider_page(),
                              "alert('xin chào'); document.title = 'closed';");
  javascript_dialogs::AppModalDialogController* dialog =
      ui_test_utils::WaitForAppModalDialog();
  ASSERT_TRUE(dialog);
  EXPECT_EQ(dialog->message_text(), u"xin chào");
  dialog->view()->AcceptAppModalDialog();
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return provider_page()->GetTitle() == u"closed"; }));
}

// "Hỏi Tiện ích AI" (tasks 3.3, 3.4, 3.6).

// The prompt holds the selection, the page's title and its address without
// query or fragment.
// covers: ai-side-panel/ask-about-the-selected-text#address-with-a-query
IN_PROC_BROWSER_TEST_F(AiPanelTest, AddressWithAQuery) {
  RememberConsent(*browser()->GetProfile()->GetPrefs(), "claude");
  const GURL article = SiteUrl(kNewsHost, "/bai.html?id=5&token=abc#doan-2");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), article));
  OpenWith("claude");
  AskAbout(kArticleSecond);
  ASSERT_TRUE(WaitForProviderPage(kClaudeHost, "/new"));
  const std::vector<std::string> prompts = PromptsTo(kClaudeHost);
  ASSERT_EQ(prompts.size(), 1u);
  const std::string& prompt = prompts[0];
  EXPECT_TRUE(base::StartsWith(
      prompt, Vietnamese(IDS_VIETBROWSER_AI_PANEL_PROMPT_SELECTION)))
      << prompt;
  EXPECT_NE(prompt.find(kArticleTitle), std::string::npos) << prompt;
  EXPECT_NE(prompt.find(kArticleSecond), std::string::npos) << prompt;
  EXPECT_NE(prompt.find(SiteUrl(kNewsHost, "/bai.html").spec()),
            std::string::npos)
      << prompt;
  EXPECT_EQ(prompt.find("token=abc"), std::string::npos) << prompt;
  EXPECT_EQ(prompt.find("doan-2"), std::string::npos) << prompt;
  EXPECT_EQ(controller()->notice(), AiPanelController::Notice::kNone);
  EXPECT_FALSE(panel_view()->consent()->GetVisible());
}

// With every provider, the header has "Mở trong tab" and no button that
// sends the page, and no line about where one would be unavailable.
// covers: ai-side-panel/no-page-button-in-the-panel#any-provider
IN_PROC_BROWSER_TEST_F(AiPanelTest, NoPageButtonInThePanel) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  const std::vector<std::u16string> expected = {
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_OPEN_IN_TAB)};
  OpenWith(Providers().front().id);
  for (const Provider& provider : Providers()) {
    SCOPED_TRACE(provider.id);
    if (panel_view()->provider_menu()->GetSelectedIndex() !=
        static_cast<size_t>(ProviderIndex(provider.id))) {
      views::test::ComboboxTestApi(panel_view()->provider_menu())
          .PerformActionAt(ProviderIndex(provider.id));
      ASSERT_TRUE(WaitForProviderPage(provider.home.host(), "/home"));
    }
    EXPECT_EQ(HeaderButtons(), expected);
    // Nor on a page where sending would not be allowed.
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                             GURL("chrome://version")));
    ASSERT_TRUE(base::test::RunUntil([&] {
      return controller()->GetQuickActions() ==
             AiPanelController::QuickActions::kNotWebPage;
    }));
    EXPECT_EQ(HeaderButtons(), expected);
    EXPECT_FALSE(panel_view()->notice()->GetVisible());
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                             SiteUrl(kNewsHost, "/bai.html")));
  }
}

// The same with the interface in English: the English template, and the
// provider list's English lines.
class AiPanelEnglishTest : public AiPanelTest {
 protected:
  AiPanelEnglishTest() : AiPanelTest("en-US") {}
};

IN_PROC_BROWSER_TEST_F(AiPanelEnglishTest, EnglishInterface) {
  RememberConsent(*browser()->GetProfile()->GetPrefs(), "claude");
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  OpenPanel();
  for (size_t i = 0; i < Providers().size(); ++i) {
    const std::string accessible =
        base::UTF16ToUTF8(panel_view()
                              ->chooser_buttons()[i]
                              ->GetViewAccessibility()
                              .GetCachedName());
    EXPECT_NE(accessible.find(Providers()[i].line_en), std::string::npos)
        << accessible;
  }
  Click(panel_view()->chooser_buttons()[ProviderIndex("claude")]);
  ASSERT_TRUE(WaitForProviderPage(kClaudeHost, "/home"));
  EXPECT_EQ(base::UTF16ToUTF8(panel_view()->open_in_tab()->GetText()),
            "Open in a tab");
  AskAbout(kArticleSecond);
  ASSERT_TRUE(WaitForProviderPage(kClaudeHost, "/new"));
  ASSERT_EQ(PromptsTo(kClaudeHost).size(), 1u);
  const std::string prompt = PromptsTo(kClaudeHost)[0];
  EXPECT_TRUE(base::StartsWith(
      prompt, Vietnamese(IDS_VIETBROWSER_AI_PANEL_PROMPT_SELECTION)))
      << prompt;
  EXPECT_TRUE(base::StartsWith(prompt, "Explain")) << prompt;
  EXPECT_NE(prompt.find("Title: "), std::string::npos) << prompt;
  EXPECT_NE(prompt.find(kArticleSecond), std::string::npos) << prompt;
}

// covers: ai-side-panel/ask-about-the-selected-text#long-selection
IN_PROC_BROWSER_TEST_F(AiPanelTest, LongSelection) {
  RememberConsent(*browser()->GetProfile()->GetPrefs(), "claude");
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  OpenWith("claude");
  std::string selection = kArticleSecond;
  for (int i = 0; i < 300; ++i) {
    selection += base::StringPrintf(" Đoạn %d.", i);
  }
  AskAbout(selection);
  ASSERT_TRUE(WaitForProviderPage(kClaudeHost, "/new"));
  const std::vector<std::string> prompts = PromptsTo(kClaudeHost);
  ASSERT_EQ(prompts.size(), 1u);
  // Only the beginning was sent, and it fits the provider's limit.
  EXPECT_NE(prompts[0].find(kArticleSecond), std::string::npos);
  EXPECT_EQ(prompts[0].find("Đoạn 299"), std::string::npos);
  EXPECT_TRUE(base::EndsWith(prompts[0], "…")) << prompts[0];
  EXPECT_LE(provider_page()->GetLastCommittedURL().spec().size(), 8000u);
  EXPECT_EQ(controller()->notice(), AiPanelController::Notice::kTextCut);
  EXPECT_EQ(base::UTF16ToUTF8(LabelText(panel_view()->notice())),
            Vietnamese(IDS_VIETBROWSER_AI_PANEL_NOTICE_CUT));
}

// covers: ai-side-panel/ask-about-the-selected-text#selection-sent
IN_PROC_BROWSER_TEST_F(AiPanelTest, SelectionSent) {
  RememberConsent(*browser()->GetProfile()->GetPrefs(), "chatgpt");
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  OpenWith("chatgpt");
  chrome::ExecuteCommand(browser(), IDC_VIETBROWSER_AI_PANEL);
  ASSERT_TRUE(base::test::RunUntil([&] { return !PanelShown(); }));

  std::unique_ptr<TestRenderViewContextMenu> menu =
      SelectionMenu(tab(), base::UTF8ToUTF16(std::string(kArticleSecond)));
  ASSERT_TRUE(menu->IsItemPresent(IDC_VIETBROWSER_AI_ASK_SELECTION));
  const std::optional<size_t> index =
      menu->menu_model().GetIndexOfCommandId(IDC_VIETBROWSER_AI_ASK_SELECTION);
  ASSERT_TRUE(index.has_value());
  EXPECT_EQ(menu->menu_model().GetLabelAt(*index), AskAboutSelectionLabel());
  menu->ExecuteCommand(IDC_VIETBROWSER_AI_ASK_SELECTION, 0);

  // The panel opens and ChatGPT receives the paragraph.
  ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return PromptsTo(kChatHost).size() == 1;
  })) << "ChatGPT received no prompt";
  const std::string prompt = PromptsTo(kChatHost)[0];
  EXPECT_TRUE(base::StartsWith(
      prompt, Vietnamese(IDS_VIETBROWSER_AI_PANEL_PROMPT_SELECTION)))
      << prompt;
  EXPECT_NE(prompt.find(kArticleSecond), std::string::npos) << prompt;
  EXPECT_NE(prompt.find(kArticleTitle), std::string::npos) << prompt;
  // Only the selection: not the rest of the page.
  EXPECT_EQ(prompt.find(kArticleFirst), std::string::npos) << prompt;
}

// covers: ai-side-panel/provider-without-a-prompt-address#copy-instead-of-send
IN_PROC_BROWSER_TEST_F(AiPanelTest, CopyInsteadOfSend) {
  RememberConsent(*browser()->GetProfile()->GetPrefs(), "gemini");
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  OpenWith("gemini");
  const size_t requests_before = Requests().size();
  AskAbout(kArticleSecond);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return controller()->notice() == AiPanelController::Notice::kCopied;
  }));
  base::test::TestFuture<std::u16string> copied;
  ui::Clipboard::GetForCurrentThread()->ReadText(
      ui::ClipboardBuffer::kCopyPaste, /*data_dst=*/std::nullopt,
      copied.GetCallback());
  const std::string text = base::UTF16ToUTF8(copied.Get());
  EXPECT_NE(text.find(kArticleTitle), std::string::npos) << text;
  EXPECT_NE(text.find(kArticleSecond), std::string::npos) << text;
  EXPECT_EQ(base::UTF16ToUTF8(LabelText(panel_view()->notice())),
            Vietnamese(IDS_VIETBROWSER_AI_PANEL_NOTICE_COPIED, "Gemini"));
  RunFor(base::Milliseconds(500));
  // Nothing was sent: no request after the click, and the panel is where
  // it was.
  EXPECT_EQ(Requests().size(), requests_before);
  EXPECT_EQ(provider_page()->GetLastCommittedURL().path(), "/home");
}

// Where "Hỏi Tiện ích AI" is unavailable (tasks 3.2, 3.6).

// covers: ai-side-panel/not-offered-where-pages-may-be-private#sign-in-page
IN_PROC_BROWSER_TEST_F(AiPanelTest, SignInPage) {
  RememberConsent(*browser()->GetProfile()->GetPrefs(), "claude");
  OpenWith("claude");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), SiteUrl(kBankHost, "/dang-nhap.html")));
  // The panel knows once the password manager has seen the field.
  ASSERT_TRUE(base::test::RunUntil([&] {
    return controller()->GetQuickActions() ==
           AiPanelController::QuickActions::kPasswordField;
  })) << "still available on a sign-in page";
  EXPECT_FALSE(IsAskAboutSelectionOfferedFor(tab()));
  EXPECT_FALSE(SelectionMenu(tab(), u"Đăng nhập vào ngân hàng điện tử.")
                   ->IsItemPresent(IDC_VIETBROWSER_AI_ASK_SELECTION));
  // Even a request made another way sends nothing.
  AskAbout("Đăng nhập vào ngân hàng điện tử.");
  RunFor(base::Milliseconds(500));
  EXPECT_TRUE(PromptsTo(kClaudeHost).empty());
}

// The same on the browser's own pages, local pages, an error page and a
// security warning page.
IN_PROC_BROWSER_TEST_F(AiPanelTest, PagesWithoutQuickActions) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  base::ScopedTempDir dir;
  ASSERT_TRUE(dir.CreateUniqueTempDir());
  const base::FilePath file = dir.GetPath().AppendASCII("trang.html");
  ASSERT_TRUE(base::WriteFile(file, "<p>Trang trên máy.</p>"));

  OpenWith("claude");
  struct Case {
    GURL url;
    AiPanelController::QuickActions expected;
  };
  const std::vector<Case> cases = {
      {GURL("chrome://version"), AiPanelController::QuickActions::kNotWebPage},
      {net::FilePathToFileURL(file),
       AiPanelController::QuickActions::kNotWebPage},
      {GURL("data:text/html,<p>Trang dữ liệu.</p>"),
       AiPanelController::QuickActions::kNotWebPage},
      // Nothing listens on port 1: a network error page.
      {GURL("https://khong-co.test:1/"),
       AiPanelController::QuickActions::kErrorOrWarningPage},
      // A name the server's certificate does not hold: a warning page.
      {sites_.GetURL("sai-ten.test", "/bai.html"),
       AiPanelController::QuickActions::kErrorOrWarningPage},
  };
  for (const Case& c : cases) {
    SCOPED_TRACE(c.url.spec());
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), c.url));
    ASSERT_TRUE(base::test::RunUntil(
        [&] { return controller()->GetQuickActions() == c.expected; }));
    // The context menu does not offer it, and a request sends nothing.
    EXPECT_FALSE(IsAskAboutSelectionOfferedFor(tab()));
    EXPECT_FALSE(SelectionMenu(tab(), u"Trang dữ liệu.")
                     ->IsItemPresent(IDC_VIETBROWSER_AI_ASK_SELECTION));
    AskAbout("Trang dữ liệu.");
    RunFor(base::Milliseconds(200));
    EXPECT_TRUE(PromptsTo(kClaudeHost).empty());
  }
  // Back on an article, it is offered again.
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  EXPECT_TRUE(base::test::RunUntil([&] {
    return controller()->GetQuickActions() ==
           AiPanelController::QuickActions::kAvailable;
  }));
  EXPECT_TRUE(IsAskAboutSelectionOfferedFor(tab()));
}

// The consent (task 3.5).

// covers:
// ai-side-panel/consent-before-page-content-goes-to-a-provider#first-quick-action-with-a-provider
IN_PROC_BROWSER_TEST_F(AiPanelTest, FirstQuickActionWithAProvider) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), SiteUrl(kNewsHost, "/bai.html?id=5&token=abc")));
  OpenWith("perplexity");
  AskAbout(kArticleSecond);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return panel_view()->consent()->GetVisible();
  })) << "no consent request";
  const std::string title =
      base::UTF16ToUTF8(LabelText(panel_view()->consent_title()));
  const std::string body =
      base::UTF16ToUTF8(LabelText(panel_view()->consent_body()));
  EXPECT_NE(title.find("Perplexity"), std::string::npos) << title;
  EXPECT_NE(body.find("Perplexity AI"), std::string::npos) << body;
  EXPECT_EQ(body, l10n_util::GetStringFUTF8(
                      IDS_VIETBROWSER_AI_PANEL_CONSENT_BODY_SELECTION,
                      u"Perplexity", u"Perplexity AI"));
  // Nothing is sent before the answer.
  RunFor(base::Milliseconds(300));
  EXPECT_TRUE(PromptsTo(kPerplexityHost).empty());
  // The focus is on "Đồng ý".
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return panel_view()->consent_agree()->HasFocus(); }));

  panel_view()->consent_remember()->SetChecked(true);
  Click(panel_view()->consent_agree());
  ASSERT_TRUE(WaitForProviderPage(kPerplexityHost, "/search"));
  ASSERT_EQ(PromptsTo(kPerplexityHost).size(), 1u);
  EXPECT_NE(PromptsTo(kPerplexityHost)[0].find(kArticleSecond),
            std::string::npos);
  EXPECT_EQ(PromptsTo(kPerplexityHost)[0].find("token=abc"), std::string::npos);
  EXPECT_FALSE(panel_view()->consent()->GetVisible());
  EXPECT_TRUE(
      HasRememberedConsent(*browser()->GetProfile()->GetPrefs(), "perplexity"));
  // Remembered: the next request sends at once.
  AskAbout(kArticleSecond);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return PromptsTo(kPerplexityHost).size() == 2; }));
  EXPECT_FALSE(panel_view()->consent()->GetVisible());
}

// covers: ai-side-panel/consent-before-page-content-goes-to-a-provider#declined
IN_PROC_BROWSER_TEST_F(AiPanelTest, Declined) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  OpenWith("perplexity");
  AskAbout(kArticleSecond);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return panel_view()->consent()->GetVisible(); }));
  Click(panel_view()->consent_decline());
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return !panel_view()->consent()->GetVisible(); }));
  RunFor(base::Milliseconds(500));
  EXPECT_TRUE(PromptsTo(kPerplexityHost).empty());
  EXPECT_EQ(provider_page()->GetLastCommittedURL().path(), "/home");
  EXPECT_FALSE(
      HasRememberedConsent(*browser()->GetProfile()->GetPrefs(), "perplexity"));
}

// Consent given once, without "remember", is asked again next time.
IN_PROC_BROWSER_TEST_F(AiPanelTest, ConsentNotRemembered) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  OpenWith("claude");
  AskAbout(kArticleSecond);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return panel_view()->consent()->GetVisible(); }));
  EXPECT_FALSE(panel_view()->consent_remember()->GetChecked());
  Click(panel_view()->consent_agree());
  ASSERT_TRUE(
      base::test::RunUntil([&] { return PromptsTo(kClaudeHost).size() == 1; }));
  EXPECT_FALSE(
      HasRememberedConsent(*browser()->GetProfile()->GetPrefs(), "claude"));
  AskAbout(kArticleSecond);
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return panel_view()->consent()->GetVisible(); }));
}

// The AI page of settings lists Claude with the button that forgets the
// answer (task 3.5, design D7); after it, the next "Hỏi Tiện ích AI" with
// Claude asks again.
// covers:
// ai-side-panel/consent-before-page-content-goes-to-a-provider#cleared-in-settings
IN_PROC_BROWSER_TEST_F(AiPanelTest, ClearedInSettings) {
  PrefService& prefs = *browser()->GetProfile()->GetPrefs();
  RememberConsent(prefs, "claude");
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://settings/ai")));
  // The page's elements are in shadow roots.
  constexpr char kForget[] = R"((async () => {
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
    const part = selector => {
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
    const forget = await waitFor(() => part('#providers cr-button'));
    if (!forget) {
      return 'no provider listed';
    }
    const shown = [
      part('#aiPanel').getAttribute('page-title'),
      part('#provider0').textContent.trim(),
      forget.getAttribute('aria-label'),
      forget.textContent.trim(),
    ].join('|');
    forget.click();
    const none = await waitFor(() => part('#noProviders'));
    return none ? shown + '|' + none.textContent.trim() : 'still listed';
  })())";
  EXPECT_EQ(
      base::StrCat(
          {Vietnamese(IDS_VIETBROWSER_AI_PANEL_TITLE), "|",
           "Claude (Anthropic)", "|",
           Vietnamese(IDS_VIETBROWSER_AI_PANEL_SETTINGS_FORGET_PROVIDER,
                      "Claude (Anthropic)"),
           "|", Vietnamese(IDS_VIETBROWSER_AI_SUMMARY_SETTINGS_REMOVE), "|",
           Vietnamese(IDS_VIETBROWSER_AI_PANEL_SETTINGS_NO_PROVIDERS)}),
      content::EvalJs(tab(), kForget));
  EXPECT_FALSE(HasRememberedConsent(prefs, "claude"));

  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  OpenWith("claude");
  AskAbout(kArticleSecond);
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return panel_view()->consent()->GetVisible(); }));
  EXPECT_TRUE(PromptsTo(kClaudeHost).empty());
}

// Keyboard and screen reader (task 5.1).

// A key as the keyboard sends it to `page`, the panel's provider page: down,
// its character for Enter, and up, to the page's own widget (as
// health_center_browsertest's PressKey: content's SimulateKeyPress does not
// reach a side panel's page).
void PressKeyIn(content::WebContents* page,
                ui::DomKey key,
                ui::DomCode code,
                ui::KeyboardCode key_code,
                int modifiers = blink::WebInputEvent::kNoModifiers) {
  using Type = blink::WebInputEvent::Type;
  content::RenderWidgetHost* widget =
      page->GetRenderWidgetHostView()->GetRenderWidgetHost();
  for (const Type type : {Type::kRawKeyDown, Type::kChar, Type::kKeyUp}) {
    if (type == Type::kChar && key_code != ui::VKEY_RETURN) {
      continue;
    }
    input::NativeWebKeyboardEvent event(type, modifiers,
                                        base::TimeTicks::Now());
    event.dom_key = key;
    event.dom_code = static_cast<int>(code);
    event.native_key_code = ui::KeycodeConverter::DomCodeToNativeKeycode(code);
    event.windows_key_code = key_code;
    if (type != Type::kKeyUp) {
      event.text[0] = key.IsCharacter() ? key.ToCharacter() : key_code;
      event.unmodified_text[0] = event.text[0];
    }
    widget->ForwardKeyboardEvent(event);
  }
}

// What has the keyboard focus in the window, for messages.
std::string Focused(views::FocusManager* focus) {
  views::View* view = focus->GetFocusedView();
  if (!view) {
    return "nothing";
  }
  const std::u16string name = view->GetViewAccessibility().GetCachedName();
  return base::StrCat({view->GetClassName(), name.empty() ? "" : " \"",
                       base::UTF16ToUTF8(name), name.empty() ? "" : "\""});
}

// The keys go where a keyboard sends them: Tab, Shift+Tab and F6 to the
// window's focus manager, which moves the focus or runs the browser's
// command for them; Enter to the focused button; and keys in the provider
// page to the page.
// covers: ai-side-panel/keyboard-and-screen-reader#keyboard-only
IN_PROC_BROWSER_TEST_F(AiPanelTest, KeyboardOnly) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  views::FocusManager* focus = browser_view()->GetFocusManager();
  auto press = [&](ui::KeyboardCode key, int flags = ui::EF_NONE) {
    focus->OnKeyEvent(ui::KeyEvent(ui::EventType::kKeyPressed, key, flags));
  };
  auto enter = [&] {
    views::View* view = focus->GetFocusedView();
    ASSERT_TRUE(view);
    view->OnKeyPressed(
        ui::KeyEvent(ui::EventType::kKeyPressed, ui::VKEY_RETURN, ui::EF_NONE));
  };
  auto in_panel = [&] {
    views::View* view = focus->GetFocusedView();
    return view && panel_view() && panel_view()->Contains(view);
  };
  auto in_page = [&] {
    views::View* view = focus->GetFocusedView();
    return view && view == panel_view()->web_view() && provider_page() &&
           provider_page()->GetRenderWidgetHostView()->HasFocus();
  };

  // The button, through the toolbar (Alt+Shift+T, then the arrow keys).
  PinnedActionToolbarButton* ai = button();
  ASSERT_TRUE(browser_view()->toolbar()->SetPaneFocus(ai));
  ASSERT_TRUE(base::test::RunUntil([&] { return ai->HasFocus(); }));
  enter();
  ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }))
      << "the panel did not open from the keyboard";

  // Into the panel: F6 moves between the window's parts, Tab within one.
  std::vector<std::string> path;
  for (int key = 0; key < 8 && !in_panel(); ++key) {
    press(ui::VKEY_F6);
    path.push_back(Focused(focus));
  }
  views::View* claude = panel_view()->chooser_buttons()[0];
  for (int key = 0; key < 12 && in_panel() && !claude->HasFocus(); ++key) {
    press(ui::VKEY_TAB);
    path.push_back(Focused(focus));
  }
  ASSERT_TRUE(claude->HasFocus()) << "Claude's button not reached; focus went: "
                                  << base::JoinString(path, " > ");
  LOG(INFO) << "to Claude's button: " << base::JoinString(path, " > ");

  // Enter chooses Claude, and the focus moves into its page once loaded.
  enter();
  ASSERT_TRUE(WaitForProviderPage(kClaudeHost, "/home"));
  EXPECT_TRUE(base::test::RunUntil(in_page))
      << "the focus did not move into the provider page: " << Focused(focus);

  // Shift+Tab, from the page's first control back to the panel's header:
  // "Mở trong tab".
  path.clear();
  views::View* open_in_tab = panel_view()->open_in_tab();
  for (int key = 0; key < 15 && !open_in_tab->HasFocus(); ++key) {
    if (in_page()) {
      PressKeyIn(provider_page(), ui::DomKey::TAB, ui::DomCode::TAB,
                 ui::VKEY_TAB, blink::WebInputEvent::kShiftKey);
      RunFor(base::Milliseconds(100));
    } else {
      press(ui::VKEY_TAB, ui::EF_SHIFT_DOWN);
    }
    path.push_back(Focused(focus));
  }
  ASSERT_TRUE(open_in_tab->HasFocus())
      << "'Mở trong tab' not reached; focus went: "
      << base::JoinString(path, " > ");

  // "Hỏi Tiện ích AI" from the selection's context menu (a Chromium menu,
  // which the keyboard opens with Shift+F10) asks for consent, with the
  // focus on "Đồng ý"; Enter there sends the selection, and the focus moves
  // into the provider page again.
  SelectionMenu(tab(), base::UTF8ToUTF16(std::string(kArticleSecond)))
      ->ExecuteCommand(IDC_VIETBROWSER_AI_ASK_SELECTION, 0);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return panel_view()->consent()->GetVisible(); }));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return panel_view()->consent_agree()->HasFocus();
  })) << Focused(focus);
  enter();
  ASSERT_TRUE(
      base::test::RunUntil([&] { return PromptsTo(kClaudeHost).size() == 1; }));
  EXPECT_TRUE(base::test::RunUntil(in_page))
      << "the focus did not move into the provider page: " << Focused(focus);
}

// covers: ai-side-panel/keyboard-and-screen-reader (names, in Vietnamese)
IN_PROC_BROWSER_TEST_F(AiPanelTest, ControlsNamed) {
  ExpectEveryControlNamed();
}

// covers: ai-side-panel/keyboard-and-screen-reader (names, in English)
IN_PROC_BROWSER_TEST_F(AiPanelEnglishTest, ControlsNamed) {
  ExpectEveryControlNamed();
}

// The Tiện ích AI button and the panel's chooser as drawn, in light and dark
// mode (task 1.3), at twice the pixel density, as the frame's review
// captures. The test checks that the button's icon is drawn and that the
// toolbar follows the mode. With --vb-capture-dir=<folder> it also saves the
// captures there for review: ai-panel-toolbar-<mode>.png (the toolbar),
// ai-panel-button-<mode>.png (its right end) and ai-panel-window-<mode>.png
// (the window with the chooser open, the build's own provider list).
template <class Base>
class Drawn : public Base, public testing::WithParamInterface<bool> {
 protected:
  static constexpr float kScale = 2.0f;

  void SetUp() override {
    this->EnablePixelOutput(kScale);
    Base::SetUp();
  }
  void SetUpCommandLine(base::CommandLine* command_line) override {
    Base::SetUpCommandLine(command_line);
    if (dark()) {
      command_line->AppendSwitch(switches::kForceDarkMode);
    }
  }

  bool dark() const { return this->GetParam(); }
  const char* mode() const { return dark() ? "dark" : "light"; }

  // The pixels of `view`, once the compositor has drawn them.
  SkBitmap Capture(views::View* view) {
    views::test::RunScheduledLayout(this->browser_view());
    return vietbrowser::test::CaptureView(*this->browser_view(), *view);
  }

  // Where `view`'s rectangle `rect` is in a capture of `captured`, in pixels.
  SkIRect PixelsOf(views::View* view, gfx::Rect rect, views::View* captured) {
    gfx::Point origin = rect.origin();
    views::View::ConvertPointToTarget(view, captured, &origin);
    return SkIRect::MakeXYWH(static_cast<int>(origin.x() * kScale),
                             static_cast<int>(origin.y() * kScale),
                             static_cast<int>(rect.width() * kScale),
                             static_cast<int>(rect.height() * kScale));
  }

  static int Brightness(SkColor colour) {
    return (SkColorGetR(colour) + SkColorGetG(colour) + SkColorGetB(colour)) /
           3;
  }

  // Saves `pixels` as <name>-<mode>.png when the test was given a folder.
  void Save(const SkBitmap& pixels, const std::string& name) {
    vietbrowser::test::SaveCapture(pixels, base::StrCat({name, "-", mode()}));
  }

  // The visible text of `root` that is drawn below `minimum` against its
  // background in `pixels`, a capture of the window (see view_capture.h).
  std::vector<std::string> LowContrastText(const SkBitmap& pixels,
                                           views::View* root,
                                           double minimum) {
    return vietbrowser::test::LowContrastText(pixels, *this->browser_view(),
                                              *root, kScale, minimum);
  }

  // Captures the window until `root`'s text is drawn at `minimum` or more,
  // for up to 3 seconds; returns the text below it in the last capture.
  std::vector<std::string> CaptureText(views::View* root,
                                       double minimum,
                                       SkBitmap* window) {
    std::vector<std::string> low;
    for (int attempt = 0; attempt < 30; ++attempt) {
      *window = Capture(this->browser_view());
      low = LowContrastText(*window, root, minimum);
      if (low.empty()) {
        break;
      }
      RunFor(base::Milliseconds(100));
    }
    return low;
  }
};

class AiPanelCaptureTest : public Drawn<AiPanelBuiltInListTest> {};

IN_PROC_BROWSER_TEST_P(AiPanelCaptureTest, ToolbarAndChooser) {
  ASSERT_TRUE(base::test::RunUntil([&] { return button() != nullptr; }));
  views::View* toolbar = browser_view()->toolbar();
  const SkIRect area = PixelsOf(button(), button()->GetLocalBounds(), toolbar);
  const gfx::Rect middle(
      button()->GetLocalBounds().CenterPoint() - gfx::Vector2d(10, 10),
      gfx::Size(20, 20));
  const SkIRect icon = PixelsOf(button(), middle, toolbar);
  // The pixels in the middle of the button that stand out from its corner.
  auto icon_pixels = [&](const SkBitmap& pixels) {
    const int background =
        Brightness(pixels.getColor(area.x() + 2, area.y() + 2));
    int drawn = 0;
    for (int y = icon.top(); y < icon.bottom(); ++y) {
      for (int x = icon.left(); x < icon.right(); ++x) {
        if (std::abs(Brightness(pixels.getColor(x, y)) - background) > 60) {
          ++drawn;
        }
      }
    }
    return drawn;
  };
  // The button's icon may be drawn a little after the toolbar.
  SkBitmap pixels;
  for (int attempt = 0; attempt < 30; ++attempt) {
    pixels = Capture(toolbar);
    ASSERT_FALSE(pixels.drawsNothing()) << "no pixels from the compositor";
    if (icon_pixels(pixels) > 40) {
      break;
    }
    RunFor(base::Milliseconds(100));
  }
  Save(pixels, "ai-panel-toolbar");

  // The toolbar is light in light mode and dark in dark mode, at the
  // button's corner, and the icon is drawn on it.
  const SkColor background = pixels.getColor(area.x() + 2, area.y() + 2);
  if (dark()) {
    EXPECT_LT(Brightness(background), 96) << mode();
  } else {
    EXPECT_GT(Brightness(background), 192) << mode();
  }
  EXPECT_GT(icon_pixels(pixels), 40) << mode() << ": the icon is not drawn";

  const int end_width =
      std::min(pixels.width(), static_cast<int>(420 * kScale));
  SkBitmap end;
  ASSERT_TRUE(pixels.extractSubset(
      &end, SkIRect::MakeXYWH(pixels.width() - end_width, 0, end_width,
                              pixels.height())));
  Save(end, "ai-panel-button");

  // The window with the chooser, once the panel has opened and its first
  // provider's button (name and line) is drawn.
  OpenPanel();
  ASSERT_TRUE(panel_view()->chooser()->GetVisible());
  ASSERT_FALSE(panel_view()->chooser_buttons().empty());
  views::View* first = panel_view()->chooser_buttons()[0];
  // The panel slides in: wait until the button has stopped moving, inside
  // the window and beside the page. Under load the slide can stall for a
  // few samples halfway, so a still button that is not yet in its place is
  // not the end of it.
  auto in_place = [&](const gfx::Rect& bounds) {
    return browser_view()->GetBoundsInScreen().Contains(bounds) &&
           !bounds.Intersects(
               browser_view()->GetActiveContentsWebView()->GetBoundsInScreen());
  };
  gfx::Rect last;
  for (int still = 0, attempt = 0; still < 3 && attempt < 200; ++attempt) {
    RunFor(base::Milliseconds(50));
    views::test::RunScheduledLayout(browser_view());
    const gfx::Rect now = first->GetBoundsInScreen();
    still = !now.IsEmpty() && now == last && in_place(now) ? still + 1 : 0;
    last = now;
  }
  ASSERT_TRUE(browser_view()->GetBoundsInScreen().Contains(last))
      << last.ToString() << " in "
      << browser_view()->GetBoundsInScreen().ToString();
  ASSERT_FALSE(last.Intersects(
      browser_view()->GetActiveContentsWebView()->GetBoundsInScreen()));
  auto first_drawn = [&](const SkBitmap& pixels) {
    views::test::RunScheduledLayout(browser_view());
    const SkIRect area =
        PixelsOf(first, first->GetLocalBounds(), browser_view());
    if (area.right() > pixels.width() || area.bottom() > pixels.height()) {
      return 0;
    }
    const int background =
        Brightness(pixels.getColor(area.x() + 4, area.y() + 4));
    int drawn = 0;
    for (int y = area.top() + 4; y < area.bottom() - 4; ++y) {
      for (int x = area.left() + 4; x < area.right() - 4; ++x) {
        if (std::abs(Brightness(pixels.getColor(x, y)) - background) > 60) {
          ++drawn;
        }
      }
    }
    return drawn;
  };
  SkBitmap window;
  for (int attempt = 0; attempt < 30; ++attempt) {
    window = Capture(browser_view());
    ASSERT_FALSE(window.drawsNothing());
    if (first_drawn(window) > 40) {
      break;
    }
    RunFor(base::Milliseconds(100));
  }
  Save(window, "ai-panel-window");
  EXPECT_GT(first_drawn(window), 40) << mode() << ": the chooser is not drawn";
}

INSTANTIATE_TEST_SUITE_P(,
                         AiPanelCaptureTest,
                         testing::Bool(),
                         [](const testing::TestParamInfo<bool>& info) {
                           return info.param ? "Dark" : "Light";
                         });

// The panel's text as drawn, in light and dark mode (task 5.1): in the
// chooser, the header with a provider, and the consent request, each label,
// button and menu has its text at 4.5:1 or more against its background. The
// header is native views: its colours come from the browser's colour
// pipeline (the VietSoft colour and greys of patch 0023), not from
// tokens.json, so they are measured on the drawn pixels here rather than by
// test_brand.py. With --vb-capture-dir it also saves
// ai-panel-header-<mode>.png and ai-panel-consent-<mode>.png.
class AiPanelColourTest : public Drawn<AiPanelTest> {
 protected:
  // The window with `root`'s text checked, the focus ring cleared away.
  void ExpectReadable(views::View* root, const std::string& state) {
    browser_view()->GetFocusManager()->ClearFocus();
    SkBitmap window;
    const std::vector<std::string> low = CaptureText(root, 4.5, &window);
    EXPECT_EQ(low, std::vector<std::string>()) << mode() << ", " << state;
    if (!state.empty()) {
      Save(window, "ai-panel-" + state);
    }
  }
};

IN_PROC_BROWSER_TEST_P(AiPanelColourTest, TextContrast) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), SiteUrl(kNewsHost, "/bai.html")));
  OpenPanel();
  ASSERT_TRUE(panel_view()->chooser()->GetVisible());
  ExpectReadable(panel_view()->chooser(), "");

  Click(panel_view()->chooser_buttons()[0]);
  ASSERT_TRUE(WaitForProviderPage(kClaudeHost, "/home"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return !LabelText(panel_view()->host()).empty(); }));
  ExpectReadable(panel_view()->header(), "header");

  AskAbout(kArticleSecond);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return panel_view()->consent()->GetVisible(); }));
  ExpectReadable(panel_view()->consent(), "consent");
}

INSTANTIATE_TEST_SUITE_P(,
                         AiPanelColourTest,
                         testing::Bool(),
                         [](const testing::TestParamInfo<bool>& info) {
                           return info.param ? "Dark" : "Light";
                         });

}  // namespace
}  // namespace vietbrowser::ai_panel

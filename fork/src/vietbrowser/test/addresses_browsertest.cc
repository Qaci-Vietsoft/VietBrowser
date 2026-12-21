// Browser tests of VietBrowser addresses for built-in pages (change
// rebrand-addresses-and-program-name, spec builtin-page-addresses).
//
// The pages keep their chrome:// addresses inside the browser. The address
// bar takes, shows, copies and suggests vietbrowser:// addresses
// (fork/patches/0045-identity-vietbrowser-addresses.patch, design D3).

#include <algorithm>
#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/test/run_until.h"
#include "base/test/test_future.h"
#include "base/threading/thread_restrictions.h"
#include "base/values.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/autocomplete/autocomplete_classifier_factory.h"
#include "chrome/browser/autocomplete/chrome_autocomplete_scheme_classifier.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/extensions/chrome_test_extension_loader.h"
#include "chrome/browser/external_protocol/external_protocol_handler.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/shell_integration.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/location_bar/location_icon_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/search_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/omnibox/browser/autocomplete_classifier.h"
#include "components/omnibox/browser/autocomplete_controller.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_match_classification.h"
#include "components/omnibox/browser/autocomplete_match_type.h"
#include "components/omnibox/browser/autocomplete_result.h"
#include "components/omnibox/browser/location_bar_model.h"
#include "components/omnibox/browser/omnibox_popup_selection.h"
#include "components/policy/core/browser/browser_policy_connector.h"
#include "components/policy/core/common/mock_configuration_policy_provider.h"
#include "components/policy/core/common/policy_map.h"
#include "components/policy/core/common/policy_types.h"
#include "components/policy/policy_constants.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_service.h"
#include "components/url_formatter/url_formatter.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/content_mock_cert_verifier.h"
#include "content/public/test/test_navigation_observer.h"
#include "content/public/test/test_utils.h"
#include "extensions/common/extension.h"
#include "extensions/test/test_extension_dir.h"
#include "ui/base/page_transition_types.h"
#include "url/origin.h"
#include "net/base/filename_util.h"
#include "net/base/net_errors.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/metrics_proto/omnibox_event.pb.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/accessibility/ax_node_data.h"
#include "ui/base/clipboard/clipboard.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/base/window_open_disposition.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/strings/grit/ui_strings.h"
#include "ui/touch_selection/touch_editing_controller.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"
#include "url/third_party/mozilla/url_parse.h"
#include "vietbrowser/browser/ai_summary/config.h"
#include "vietbrowser/common/addresses.h"

namespace vietbrowser {
namespace {

// What a navigation from the address bar gave.
struct Opened {
  GURL url;
  net::Error error = net::OK;
  bool error_page = false;
  std::string text;  // the page's visible text
};

// A shell worker that reports another program as the scheme's handler, so
// that a scheme the browser does not block goes on to the dialog.
class OtherProgramWorker : public shell_integration::DefaultSchemeClientWorker {
 public:
  explicit OtherProgramWorker(const GURL& url)
      : shell_integration::DefaultSchemeClientWorker(url) {}

 private:
  ~OtherProgramWorker() override = default;
  shell_integration::DefaultWebClientState CheckIsDefaultImpl() override {
    return shell_integration::NOT_DEFAULT;
  }
  std::u16string GetDefaultClientNameImpl() override {
    return u"Ứng dụng khác";
  }
  void SetAsDefaultImpl(base::OnceClosure on_finished_callback) override {
    std::move(on_finished_callback).Run();
  }
};

// Records what the external protocol handler does with a page's request. Its
// decision whether to block is the browser's own.
class ProtocolRecorder : public ExternalProtocolHandler::Delegate {
 public:
  ProtocolRecorder() { ExternalProtocolHandler::SetDelegateForTesting(this); }
  ~ProtocolRecorder() override {
    ExternalProtocolHandler::SetDelegateForTesting(nullptr);
  }

  scoped_refptr<shell_integration::DefaultSchemeClientWorker> CreateShellWorker(
      const GURL& url) override {
    return base::MakeRefCounted<OtherProgramWorker>(url);
  }
  ExternalProtocolHandler::BlockState GetBlockState(const std::string& scheme,
                                                    Profile* profile) override {
    return ExternalProtocolHandler::GetBlockState(scheme, nullptr, profile);
  }
  void BlockRequest() override { ++blocked; }
  void RunExternalProtocolDialog(
      const GURL& url,
      content::WebContents* web_contents,
      ui::PageTransition page_transition,
      bool has_user_gesture,
      const std::optional<url::Origin>& initiating_origin,
      const std::u16string& program_name) override {
    dialogs.push_back(url);
  }
  void LaunchUrlWithoutSecurityCheck(
      const GURL& url,
      content::WebContents* web_contents) override {
    launched.push_back(url);
  }
  void FinishedProcessingCheck() override {}

  int blocked = 0;
  std::vector<GURL> dialogs;
  std::vector<GURL> launched;
};

class AddressesTest : public InProcessBrowserTest {
 protected:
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
    InProcessBrowserTest::SetUpOnMainThread();
    host_resolver()->AddRule("*", "127.0.0.1");
    mock_cert_verifier_.mock_cert_verifier()->set_default_result(net::OK);
    embedded_test_server()->RegisterRequestMonitor(base::BindRepeating(
        &AddressesTest::OnRequest, base::Unretained(this)));
    ASSERT_TRUE(embedded_test_server()->Start());
    // Websites: any name, any path, one small page.
    https_server_.RegisterRequestHandler(base::BindRepeating(
        [](const net::test_server::HttpRequest&)
            -> std::unique_ptr<net::test_server::HttpResponse> {
          auto response =
              std::make_unique<net::test_server::BasicHttpResponse>();
          response->set_content_type("text/html");
          response->set_content("<title>Tin tức</title><p>Trang thử</p>");
          return response;
        }));
    ASSERT_TRUE(https_server_.Start());

    // A search engine on the test server, so that a search for typed text
    // reaches it and is counted.
    TemplateURLService* engines =
        TemplateURLServiceFactory::GetForProfile(browser()->GetProfile());
    search_test_utils::WaitForTemplateURLServiceToLoad(engines);
    TemplateURLData data;
    data.SetShortName(u"Test search");
    data.SetKeyword(u"search.test");
    data.SetURL(base::StrCat(
        {"http://search.test:",
         base::NumberToString(embedded_test_server()->port()),
         "/search?q={searchTerms}"}));
    TemplateURL* engine = engines->Add(std::make_unique<TemplateURL>(data));
    ASSERT_TRUE(engine);
    engines->SetUserSelectedDefaultSearchProvider(engine);
  }

  void OnRequest(const net::test_server::HttpRequest& request) {
    if (request.relative_url.starts_with("/search")) {
      ++searches_;
    }
  }

  content::WebContents* contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }
  BrowserView* browser_view() {
    return BrowserView::GetBrowserViewForBrowser(browser());
  }
  LocationBarView* location_bar() {
    return browser_view()->GetLocationBarView();
  }
  OmniboxViewViews* omnibox() { return location_bar()->omnibox_view(); }

  // The address bar's text, as shown.
  std::u16string Shown() { return std::u16string(omnibox()->GetText()); }

  // The address bar's value, as a screen reader is given it.
  std::u16string AccessibleValue() {
    ui::AXNodeData data;
    omnibox()->GetViewAccessibility().GetAccessibleNodeData(&data);
    return data.GetString16Attribute(ax::mojom::StringAttribute::kValue);
  }

  std::u16string Clipboard() {
    base::test::TestFuture<std::u16string> text;
    ui::Clipboard::GetForCurrentThread()->ReadText(
        ui::ClipboardBuffer::kCopyPaste, /*data_dst=*/std::nullopt,
        text.GetCallback());
    return text.Get();
  }

  // Copy or paste, as from the address bar's menu.
  void MenuCommand(ui::TouchEditable::MenuCommands command) {
    omnibox()->ExecuteCommand(std::to_underlying(command), ui::EF_NONE);
  }

  void PressEnter() {
    ui::KeyEvent down(ui::EventType::kKeyPressed, ui::VKEY_RETURN,
                      ui::EF_NONE);
    browser_view()->GetWidget()->OnKeyEvent(&down);
    ui::KeyEvent up(ui::EventType::kKeyReleased, ui::VKEY_RETURN, ui::EF_NONE);
    browser_view()->GetWidget()->OnKeyEvent(&up);
  }

  // The suggestions for `text`, typed in the address bar.
  const AutocompleteResult& Suggest(std::u16string_view text) {
    chrome::FocusLocationBar(browser());
    omnibox()->SetUserText(std::u16string(text), /*update_popup=*/true);
    ui_test_utils::WaitForAutocompleteDone(browser());
    return location_bar()
        ->GetOmniboxController()
        ->autocomplete_controller()
        ->result();
  }

  // The index of the suggestion that reads `contents`, if any.
  std::optional<size_t> Find(const AutocompleteResult& result,
                             std::u16string_view contents) {
    for (size_t i = 0; i < result.size(); ++i) {
      if (result.match_at(i).contents == contents) {
        return i;
      }
    }
    return std::nullopt;
  }

  // No suggested address reads, or would put in the address bar, a
  // chrome:// address. A search for the typed text repeats the user's own
  // words, which may be "chrome://sett".
  void ExpectNoChromeAddress(const AutocompleteResult& result) {
    for (const AutocompleteMatch& match : result) {
      LOG(INFO) << "suggestion " << match.contents << " (" << match.description
                << ") opens " << match.destination_url;
      if (AutocompleteMatch::IsSearchType(match.type)) {
        continue;
      }
      for (const std::u16string* text :
           {&match.contents, &match.description, &match.fill_into_edit}) {
        EXPECT_FALSE(base::StartsWith(*text, u"chrome://",
                                      base::CompareCase::INSENSITIVE_ASCII))
            << *text;
      }
    }
  }

  // Opens a new tab with a blank page, in front.
  void NewBlankTab() {
    ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
        browser(), GURL("about:blank"),
        WindowOpenDisposition::NEW_FOREGROUND_TAB,
        ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  }

  // The address bar's choice for `text`, as Enter would take it.
  AutocompleteMatch Classify(std::u16string_view text) {
    AutocompleteMatch match;
    AutocompleteClassifierFactory::GetForProfile(browser()->GetProfile())
        ->Classify(std::u16string(text), false, false,
                   metrics::OmniboxEventProto::OTHER, &match, nullptr);
    return match;
  }

  // Types `text` in the address bar, presses Enter and waits for the page.
  Opened Type(std::string_view text) {
    content::TestNavigationObserver observer(contents(), 1);
    ui_test_utils::SendToOmniboxAndSubmit(browser(), std::string(text));
    observer.Wait();
    Opened opened;
    opened.url = observer.last_navigation_url();
    opened.error = observer.last_net_error_code();
    opened.error_page =
        contents()->GetController().GetLastCommittedEntry()->GetPageType() ==
        content::PAGE_TYPE_ERROR;
    opened.text =
        content::EvalJs(contents(), "document.body.innerText").ExtractString();
    return opened;
  }

  std::atomic<int> searches_{0};
  net::EmbeddedTestServer https_server_{net::EmbeddedTestServer::TYPE_HTTPS};
  content::ContentMockCertVerifier mock_cert_verifier_;
};

// covers: builtin-page-addresses/typing-a-vietbrowser-address#typed-address
IN_PROC_BROWSER_TEST_F(AddressesTest, TypedAddress) {
  const AutocompleteMatch match = Classify(u"vietbrowser://extensions");
  EXPECT_EQ(omnibox::AutocompleteMatchType::kUrlWhatYouTyped, match.type);
  EXPECT_EQ(GURL("chrome://extensions/"), match.destination_url);

  const Opened opened = Type("vietbrowser://extensions");
  EXPECT_EQ(GURL("chrome://extensions/"), opened.url);
  EXPECT_EQ(net::OK, opened.error);
  EXPECT_FALSE(opened.error_page);
  EXPECT_EQ(GURL("chrome://extensions/"), contents()->GetLastCommittedURL());
  EXPECT_EQ(u"vietbrowser://extensions", Shown());

  // Other ways of typing it: capitals, no slashes, a path.
  EXPECT_EQ(GURL("chrome://extensions/"), Type("VietBrowser://Extensions").url);
  EXPECT_EQ(GURL("chrome://settings/"), Type("vietbrowser:settings").url);
  EXPECT_EQ(GURL("chrome://settings/privacy"),
            Type("vietbrowser://settings/privacy").url);
  EXPECT_EQ(0, searches_);
}

// covers: builtin-page-addresses/typing-a-vietbrowser-address#older-forms
IN_PROC_BROWSER_TEST_F(AddressesTest, OlderForms) {
  for (const char* typed : {"chrome://history", "about:history"}) {
    SCOPED_TRACE(typed);
    const Opened opened = Type(typed);
    EXPECT_EQ(GURL("chrome://history/"), opened.url);
    EXPECT_FALSE(opened.error_page);
    EXPECT_EQ(u"vietbrowser://history", Shown());
  }
  EXPECT_EQ(0, searches_);
}

// covers: builtin-page-addresses/typing-a-vietbrowser-address#unknown-page
IN_PROC_BROWSER_TEST_F(AddressesTest, UnknownPage) {
  // The test's search engine counts searches: typed words reach it.
  ASSERT_TRUE(
      AutocompleteMatch::IsSearchType(Classify(u"vietbrowser tin tức").type));
  Type("vietbrowser tin tức");
  ASSERT_EQ(1, searches_);

  const Opened chromium = Type("chrome://no-such-page");
  const AutocompleteMatch match = Classify(u"vietbrowser://no-such-page");
  EXPECT_FALSE(AutocompleteMatch::IsSearchType(match.type));
  EXPECT_EQ(GURL("chrome://no-such-page/"), match.destination_url);
  const Opened opened = Type("vietbrowser://no-such-page");

  EXPECT_EQ(GURL("chrome://no-such-page/"), opened.url);
  EXPECT_EQ(chromium.url, opened.url);
  EXPECT_EQ(chromium.error, opened.error);
  EXPECT_EQ(chromium.error_page, opened.error_page);
  EXPECT_FALSE(opened.text.empty());
  EXPECT_EQ(chromium.text, opened.text);
  LOG(INFO) << "chrome://no-such-page: error " << chromium.error
            << ", error page " << chromium.error_page;
  // Nothing more was sent to the search engine.
  EXPECT_EQ(1, searches_);
}

// covers: builtin-page-addresses/vietbrowser-address-in-the-address-bar#settings
IN_PROC_BROWSER_TEST_F(AddressesTest, Settings) {
  // As the menu's Settings item does.
  chrome::ExecuteCommand(browser(), IDC_OPTIONS);
  ASSERT_TRUE(content::WaitForLoadStop(contents()));
  EXPECT_EQ(GURL("chrome://settings/"), contents()->GetLastCommittedURL());
  contents()->Focus();
  EXPECT_EQ(u"vietbrowser://settings", Shown());
  EXPECT_EQ(u"vietbrowser://settings",
            location_bar()->GetLocationBarModel()->GetFormattedFullURL());
  // The security chip still names the browser: it reads the page's own
  // address, chrome://settings.
  EXPECT_EQ(u"VietBrowser", location_bar()->location_icon_view()->GetText());

  chrome::ShowSettingsSubPage(browser(), chrome::kPrivacySubPage);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return contents()->GetLastCommittedURL() ==
           GURL("chrome://settings/privacy");
  }));
  EXPECT_EQ(u"vietbrowser://settings/privacy", Shown());

  // The address bar marks out the page's name as it does in
  // chrome://settings/privacy: the host is "settings".
  for (std::u16string_view text :
       {u"vietbrowser://settings/privacy", u"chrome://settings/privacy"}) {
    url::Component scheme;
    url::Component host;
    AutocompleteInput::ParseForEmphasizeComponents(
        std::u16string(text),
        ChromeAutocompleteSchemeClassifier(browser()->GetProfile()), &scheme,
        &host);
    EXPECT_EQ(u"settings", text.substr(host.begin, host.len)) << text;
  }
}

// covers: builtin-page-addresses/vietbrowser-address-in-the-address-bar#what-a-screen-reader-is-given
IN_PROC_BROWSER_TEST_F(AddressesTest, WhatAScreenReaderIsGiven) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://extensions/")));
  contents()->Focus();
  EXPECT_EQ(u"vietbrowser://extensions", AccessibleValue());
  // And while the address bar has the focus.
  chrome::FocusLocationBar(browser());
  EXPECT_EQ(u"vietbrowser://extensions", AccessibleValue());
}

// covers: builtin-page-addresses/vietbrowser-address-in-the-address-bar#other-pages
IN_PROC_BROWSER_TEST_F(AddressesTest, OtherPages) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  base::ScopedTempDir folder;
  ASSERT_TRUE(folder.CreateUniqueTempDir());
  const base::FilePath file = folder.GetPath().AppendASCII("trang.html");
  ASSERT_TRUE(base::WriteFile(file, "<title>Trang</title>"));

  for (const GURL& url : {https_server_.GetURL("vnexpress.net", "/"),
                          net::FilePathToFileURL(file), GURL("about:blank")}) {
    SCOPED_TRACE(url.spec());
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), url));
    contents()->Focus();
    // Chromium's own text for the address, without the change.
    const std::u16string chromium =
        AutocompleteInput::FormattedStringWithEquivalentMeaning(
            url,
            url_formatter::FormatUrl(url, url_formatter::kFormatUrlOmitDefaults,
                                     base::UnescapeRule::NORMAL, nullptr,
                                     nullptr, nullptr),
            ChromeAutocompleteSchemeClassifier(browser()->GetProfile()),
            nullptr);
    EXPECT_EQ(chromium,
              location_bar()->GetLocationBarModel()->GetFormattedFullURL());
    EXPECT_EQ(std::u16string::npos, Shown().find(u"vietbrowser")) << Shown();
    EXPECT_EQ(Shown(), AccessibleValue());
    LOG(INFO) << url.spec() << " is shown as " << Shown();
  }
}

// covers: builtin-page-addresses/copying-a-vietbrowser-address#copy-and-paste
IN_PROC_BROWSER_TEST_F(AddressesTest, CopyAndPaste) {
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://settings/")));
  chrome::FocusLocationBar(browser());
  omnibox()->SelectAll(false);
  ASSERT_TRUE(omnibox()->IsSelectAll());
  MenuCommand(ui::TouchEditable::MenuCommands::kCopy);
  // The whole address, with its "/", as Chromium copies https://vnexpress.net/.
  EXPECT_EQ(u"vietbrowser://settings/", Clipboard());

  // Pasted into the address bar of a new tab, then Enter. The address bar
  // reads the clipboard asynchronously (OnOmniboxPaste); on Windows the text
  // arrives after the command returns.
  NewBlankTab();
  chrome::FocusLocationBar(browser());
  MenuCommand(ui::TouchEditable::MenuCommands::kPaste);
  EXPECT_TRUE(base::test::RunUntil([&] { return Shown() != u"about:blank"; }));
  EXPECT_EQ(u"vietbrowser://settings/", Shown());
  {
    content::TestNavigationObserver observer(contents(), 1);
    PressEnter();
    observer.Wait();
  }
  EXPECT_EQ(GURL("chrome://settings/"), contents()->GetLastCommittedURL());
  EXPECT_EQ(u"vietbrowser://settings", Shown());

  // "Paste and go" from the address bar's menu.
  NewBlankTab();
  OmniboxEditModel* model =
      location_bar()->GetOmniboxController()->edit_model();
  ASSERT_TRUE(model->CanPasteAndGo(u"vietbrowser://history"));
  {
    content::TestNavigationObserver observer(contents(), 1);
    model->PasteAndGo(u"vietbrowser://history");
    observer.Wait();
  }
  EXPECT_EQ(GURL("chrome://history/"), contents()->GetLastCommittedURL());
  EXPECT_EQ(u"vietbrowser://history", Shown());

  // A web page's address is copied as before.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), https_server_.GetURL("vnexpress.net", "/")));
  chrome::FocusLocationBar(browser());
  omnibox()->SelectAll(false);
  MenuCommand(ui::TouchEditable::MenuCommands::kCopy);
  EXPECT_EQ(base::UTF8ToUTF16(https_server_.GetURL("vnexpress.net", "/").spec()),
            Clipboard());
}

// covers: builtin-page-addresses/suggestions-with-vietbrowser-addresses#partial-address
IN_PROC_BROWSER_TEST_F(AddressesTest, PartialAddress) {
  const AutocompleteResult& result = Suggest(u"vietbrowser://sett");
  ExpectNoChromeAddress(result);
  const std::optional<size_t> settings = Find(result, u"vietbrowser://settings");
  ASSERT_TRUE(settings);
  const AutocompleteMatch& match = result.match_at(*settings);
  EXPECT_EQ(GURL("chrome://settings"), match.destination_url);
  EXPECT_EQ(u"vietbrowser://settings", match.fill_into_edit);
  // The typed letters are marked: "vietbrowser://sett", then "ings".
  ASSERT_EQ(2u, match.contents_class.size());
  EXPECT_EQ(0u, match.contents_class[0].offset);
  EXPECT_TRUE(match.contents_class[0].style & ACMatchClassification::MATCH);
  EXPECT_EQ(18u, match.contents_class[1].offset);
  EXPECT_FALSE(match.contents_class[1].style & ACMatchClassification::MATCH);
}

// Built-in suggestions for the older form: typed chrome://sett, they read
// vietbrowser://settings, and the one chosen opens Settings.
IN_PROC_BROWSER_TEST_F(AddressesTest, OlderFormSuggestions) {
  const AutocompleteResult& result = Suggest(u"chrome://sett");
  ExpectNoChromeAddress(result);
  const std::optional<size_t> settings = Find(result, u"vietbrowser://settings");
  ASSERT_TRUE(settings);
  // The letters of "chrome://" have no counterpart in "vietbrowser://": the
  // host's typed letters are marked.
  const AutocompleteMatch& match = result.match_at(*settings);
  ASSERT_FALSE(match.contents_class.empty());
  EXPECT_EQ(0u, match.contents_class[0].offset);

  content::TestNavigationObserver observer(contents(), 1);
  location_bar()->GetOmniboxController()->edit_model()->OpenSelection(
      OmniboxPopupSelection(*settings));
  observer.Wait();
  EXPECT_EQ(GURL("chrome://settings/"), contents()->GetLastCommittedURL());
  EXPECT_EQ(u"vietbrowser://settings", Shown());
}

// covers: builtin-page-addresses/short-names-for-vietbrowsers-own-pages#typed-short-name
// Typed, shown, suggested and copied as other built-in addresses are.
IN_PROC_BROWSER_TEST_F(AddressesTest, TypedShortName) {
  const Opened opened = Type("vietbrowser://health");
  EXPECT_EQ(GURL("chrome://vietbrowser-health/"), opened.url);
  EXPECT_FALSE(opened.error_page);
  EXPECT_EQ(u"vietbrowser://health", Shown());

  // Copied.
  chrome::FocusLocationBar(browser());
  omnibox()->SelectAll(false);
  MenuCommand(ui::TouchEditable::MenuCommands::kCopy);
  EXPECT_EQ(u"vietbrowser://health/", Clipboard());

  // Suggested, and the suggestion opens the page.
  NewBlankTab();
  const AutocompleteResult& result = Suggest(u"vietbrowser://heal");
  ExpectNoChromeAddress(result);
  const std::optional<size_t> health = Find(result, u"vietbrowser://health");
  ASSERT_TRUE(health);
  EXPECT_EQ(GURL("chrome://vietbrowser-health/"),
            result.match_at(*health).destination_url);
  content::TestNavigationObserver observer(contents(), 1);
  location_bar()->GetOmniboxController()->edit_model()->OpenSelection(
      OmniboxPopupSelection(*health));
  observer.Wait();
  EXPECT_EQ(GURL("chrome://vietbrowser-health/"),
            contents()->GetLastCommittedURL());
  EXPECT_EQ(u"vietbrowser://health", Shown());
}

// The page summary has the other short name. Its page is enabled only with a
// gateway address; opening the page sends nothing to it.
class AddressesSummaryTest : public AddressesTest {
 protected:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    AddressesTest::SetUpCommandLine(command_line);
    command_line->AppendSwitchASCII(ai_summary::switches::kAiGatewayUrl,
                                    "http://gateway.test/");
  }
};

IN_PROC_BROWSER_TEST_F(AddressesSummaryTest, SummaryShortName) {
  const Opened summary = Type("vietbrowser://summary");
  EXPECT_EQ(GURL("chrome://vietbrowser-summary/"), summary.url);
  EXPECT_FALSE(summary.error_page);
  EXPECT_EQ(u"vietbrowser://summary", Shown());
  // Opened by its Chromium address, it is shown with the short one.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL("chrome://vietbrowser-summary/")));
  EXPECT_NE(content::PAGE_TYPE_ERROR,
            contents()->GetController().GetLastCommittedEntry()->GetPageType());
  EXPECT_EQ(u"vietbrowser://summary", Shown());
}

// covers: builtin-page-addresses/short-names-for-vietbrowsers-own-pages#chromium-address-of-an-own-page
IN_PROC_BROWSER_TEST_F(AddressesTest, ChromiumAddressOfAnOwnPage) {
  const Opened opened = Type("chrome://vietbrowser-health");
  EXPECT_EQ(GURL("chrome://vietbrowser-health/"), opened.url);
  EXPECT_FALSE(opened.error_page);
  EXPECT_EQ(u"vietbrowser://health", Shown());
}

// The short names are not hosts Chromium uses, so a Chromium update that adds
// chrome://health or chrome://summary fails here (design D8).
IN_PROC_BROWSER_TEST_F(AddressesTest, ShortNamesAreNotChromiumHosts) {
  const base::span<const base::cstring_view> hosts = chrome::ChromeURLHosts();
  auto chromium_has = [&](std::string_view host) {
    return std::ranges::find(hosts, host) != hosts.end();
  };
  ASSERT_TRUE(chromium_has("settings"));
  for (const addresses::OwnPage& page : addresses::OwnPages()) {
    EXPECT_FALSE(chromium_has(page.short_name)) << page.short_name;
  }
}

// A website asks for vietbrowser://settings. `request` is the script that
// asks; the test checks the request reached the external protocol handler,
// which blocked it, and that no tab opened Settings.
class AddressesFromWebsiteTest : public AddressesTest {
 protected:
  void SetUpOnMainThread() override {
    AddressesTest::SetUpOnMainThread();
    page_ = https_server_.GetURL("vnexpress.net", "/tin-tuc");
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), page_));
    website_ = contents();
  }

  // Runs `script` in the website, with a user gesture, and waits for the
  // handler's answer.
  void Ask(const std::string& script) {
    ExternalProtocolHandler::PermitLaunchUrl();  // not the anti-flood guard
    const size_t before = Answers();
    ASSERT_TRUE(content::ExecJs(website_, script));
    ASSERT_TRUE(base::test::RunUntil([&] { return Answers() > before; }));
    content::RunAllTasksUntilIdle();
  }
  size_t Answers() {
    return recorder_.blocked + recorder_.dialogs.size() +
           recorder_.launched.size();
  }

  void ExpectNothingOpened() {
    EXPECT_EQ(page_, website_->GetLastCommittedURL());
    for (int i = 0; i < browser()->tab_strip_model()->count(); ++i) {
      const GURL url =
          browser()->tab_strip_model()->GetWebContentsAt(i)->GetVisibleURL();
      EXPECT_FALSE(url.SchemeIs("chrome")) << url;
    }
    EXPECT_TRUE(recorder_.dialogs.empty());
    EXPECT_TRUE(recorder_.launched.empty());
  }

  // Control: a scheme the browser does not block reaches the dialog, so a
  // request that never got that far would not pass the checks above.
  void ExpectControlReachesTheDialog() {
    Ask("location.href = 'vbthu://x'");
    ASSERT_EQ(1u, recorder_.dialogs.size());
    EXPECT_EQ("vbthu", recorder_.dialogs[0].scheme());
  }

  ProtocolRecorder recorder_;
  GURL page_;
  raw_ptr<content::WebContents> website_ = nullptr;
};

// covers: builtin-page-addresses/not-opened-from-websites#link-on-a-website
IN_PROC_BROWSER_TEST_F(AddressesFromWebsiteTest, LinkOnAWebsite) {
  Ask(R"js(
      const a = document.createElement('a');
      a.href = 'vietbrowser://settings';
      a.textContent = 'Cài đặt';
      document.body.appendChild(a);
      a.click();
  )js");
  EXPECT_EQ(1, recorder_.blocked);
  ExpectNothingOpened();
  ExpectControlReachesTheDialog();
}

// covers: builtin-page-addresses/not-opened-from-websites#script-on-a-website
IN_PROC_BROWSER_TEST_F(AddressesFromWebsiteTest, ScriptOnAWebsite) {
  Ask("location.href = 'vietbrowser://settings'");
  EXPECT_EQ(1, recorder_.blocked);
  ExpectNothingOpened();

  Ask("window.open('vietbrowser://settings')");
  EXPECT_EQ(2, recorder_.blocked);
  ExpectNothingOpened();
  ExpectControlReachesTheDialog();
}

// covers: builtin-page-addresses/built-in-pages-keep-their-addresses-inside-the-browser#extension-reads-the-address
IN_PROC_BROWSER_TEST_F(AddressesTest, ExtensionReadsTheAddress) {
  ASSERT_EQ(GURL("chrome://settings/"), Type("vietbrowser://settings").url);
  ASSERT_EQ(u"vietbrowser://settings", Shown());

  extensions::TestExtensionDir folder;
  folder.WriteManifest(R"({
      "name": "Đọc địa chỉ thẻ",
      "version": "1",
      "manifest_version": 3,
      "permissions": ["tabs"]
  })");
  folder.WriteFile(FILE_PATH_LITERAL("page.html"),
                   "<!doctype html><title>Đọc địa chỉ</title>");
  extensions::ChromeTestExtensionLoader loader(browser()->GetProfile());
  const scoped_refptr<const extensions::Extension> extension =
      loader.LoadExtension(folder.UnpackedPath());
  ASSERT_TRUE(extension);

  // The extension's page, in a tab of its own, reads every tab's address.
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), extension->ResolveExtensionURL("page.html"),
      WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  const std::string addresses =
      content::EvalJs(contents(),
                      "chrome.tabs.query({}).then("
                      "    tabs => tabs.map(t => t.url).join(' '))")
          .ExtractString();
  LOG(INFO) << "the extension reads: " << addresses;
  EXPECT_NE(std::string::npos, addresses.find("chrome://settings/"))
      << addresses;
  EXPECT_EQ(std::string::npos, addresses.find("vietbrowser")) << addresses;
}

// Settings is blocked by policy, written as administrators write it.
class AddressesPolicyTest : public AddressesTest {
 protected:
  void SetUpInProcessBrowserTestFixture() override {
    AddressesTest::SetUpInProcessBrowserTestFixture();
    provider_.SetDefaultReturns(
        /*is_initialization_complete_return=*/true,
        /*is_first_policy_load_complete_return=*/true);
    base::ListValue blocklist;
    blocklist.Append("chrome://settings");
    policy::PolicyMap policies;
    policies.Set(policy::key::kURLBlocklist, policy::POLICY_LEVEL_MANDATORY,
                 policy::POLICY_SCOPE_USER, policy::POLICY_SOURCE_CLOUD,
                 base::Value(std::move(blocklist)), nullptr);
    provider_.UpdateChromePolicy(policies);
    policy::BrowserPolicyConnector::SetPolicyProviderForTesting(&provider_);
  }

  testing::NiceMock<policy::MockConfigurationPolicyProvider> provider_;
};

// covers: builtin-page-addresses/built-in-pages-keep-their-addresses-inside-the-browser#policy-that-blocks-a-page
IN_PROC_BROWSER_TEST_F(AddressesPolicyTest, PolicyThatBlocksAPage) {
  const Opened chromium = Type("chrome://settings");
  ASSERT_EQ(net::ERR_BLOCKED_BY_ADMINISTRATOR, chromium.error);
  const Opened opened = Type("vietbrowser://settings");
  EXPECT_EQ(GURL("chrome://settings/"), opened.url);
  EXPECT_EQ(chromium.error, opened.error);
  EXPECT_TRUE(opened.error_page);
  EXPECT_FALSE(opened.text.empty());
  EXPECT_EQ(chromium.text, opened.text);
  // The policy blocks that page only.
  EXPECT_FALSE(Type("vietbrowser://history").error_page);
}

// Text that names a built-in page's address (task 3.1, design D4).

// covers: builtin-page-addresses/vietbrowser-addresses-in-the-interface-text#text-naming-an-address
IN_PROC_BROWSER_TEST_F(AddressesTest, TextNamingAnAddress) {
  // The step that tells the user to open the Extensions page, from the page
  // shown when an organization requires an extension in Incognito.
  const std::u16string english =
      l10n_util::GetStringUTF16(IDS_INCOGNITO_NAVIGATION_INSTRUCTIONS_STEP_1);
  EXPECT_EQ(u"Type <b>vietbrowser://extensions</b> into your browser", english);

  ui::ResourceBundle& bundle = ui::ResourceBundle::GetSharedInstance();
  const std::string locale = g_browser_process->GetApplicationLocale();
  std::string loaded;
  std::u16string vietnamese;
  {
    base::ScopedAllowBlockingForTesting allow_blocking;
    loaded = bundle.ReloadLocaleResources("vi");
    vietnamese =
        l10n_util::GetStringUTF16(IDS_INCOGNITO_NAVIGATION_INSTRUCTIONS_STEP_1);
    bundle.ReloadLocaleResources(locale);
  }
  EXPECT_EQ("vi", loaded);
  EXPECT_NE(english, vietnamese);
  EXPECT_NE(std::u16string::npos,
            vietnamese.find(u"<b>vietbrowser://extensions</b>"))
      << vietnamese;
  EXPECT_EQ(std::u16string::npos, vietnamese.find(u"chrome://")) << vietnamese;
}

// covers: builtin-page-addresses/vietbrowser-addresses-in-the-interface-text#link-inside-a-text
// covers: builtin-page-addresses/vietbrowser-addresses-in-the-interface-text#text-naming-an-address
IN_PROC_BROWSER_TEST_F(AddressesTest, LinkInsideAText) {
  // Debug pages are off, so opening one shows a page that says where to turn
  // them on, with a link to that page inside its text.
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://discards")));
  // The tab keeps chrome://discards as its address; the frame holds the page.
  EXPECT_EQ(chrome::kChromeUIInternalDebugPagesDisabledHost,
            contents()->GetPrimaryMainFrame()->GetLastCommittedURL().host());
  const std::string text =
      content::EvalJs(contents(), "document.body.innerText").ExtractString();
  EXPECT_THAT(text, testing::HasSubstr("vietbrowser://chrome-urls"));
  EXPECT_THAT(text, testing::Not(testing::HasSubstr("chrome://")));
  // The link itself still goes to Chromium's address.
  EXPECT_TRUE(base::StartsWith(
      content::EvalJs(contents(), "document.querySelector('p a').href")
          .ExtractString(),
      "chrome://chrome-urls/"));

  content::TestNavigationObserver followed(contents());
  ASSERT_TRUE(
      content::ExecJs(contents(), "document.querySelector('p a').click()"));
  followed.Wait();
  EXPECT_TRUE(followed.last_navigation_succeeded());
  EXPECT_EQ(chrome::kChromeUIChromeURLsHost,
            contents()->GetPrimaryMainFrame()->GetLastCommittedURL().host());
  contents()->Focus();
  EXPECT_TRUE(base::StartsWith(Shown(), u"vietbrowser://chrome-urls"))
      << Shown();
}

}  // namespace
}  // namespace vietbrowser

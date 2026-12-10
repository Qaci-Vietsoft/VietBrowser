#include "vietbrowser/browser/new_tab/new_tab_page_ui.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/prefs/incognito_mode_prefs.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/common/webui_url_constants.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "components/strings/grit/components_strings.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "content/public/common/url_constants.h"
#include "services/network/public/cpp/resource_request_body.h"
#include "services/network/public/mojom/content_security_policy.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/new_tab/grit/vietbrowser_new_tab_resources.h"
#include "vietbrowser/browser/new_tab/grit/vietbrowser_new_tab_resources_map.h"
#include "vietbrowser/browser/new_tab/vietsoft_apps.h"
#include "vietbrowser/common/new_tab_page.h"

namespace vietbrowser {

namespace {

// The incognito shortcut, as the platform writes it. Not translated: the key
// names are the same in Vietnamese.
#if BUILDFLAG(IS_MAC)
constexpr char kIncognitoShortcut[] = "⌘ ⇧ N";
#else
constexpr char kIncognitoShortcut[] = "Ctrl + Shift + N";
#endif

const TemplateURL* DefaultSearchEngine(Profile* profile) {
  TemplateURLService* service =
      TemplateURLServiceFactory::GetForProfile(profile);
  return service ? service->GetDefaultSearchProvider() : nullptr;
}

base::ListValue AppList() {
  base::ListValue apps;
  for (const VietSoftApp& app : VietSoftApps()) {
    base::DictValue entry;
    entry.Set("id", app.id);
    entry.Set("name", app.name);
    entry.Set("logo", app.logo);
    // The page makes a tile a link only when it has an address; anything but
    // an HTTPS address counts as none.
    entry.Set("url", IsUsableAppAddress(app.address) ? std::string(app.address)
                                                     : std::string());
    apps.Append(std::move(entry));
  }
  return apps;
}

// The page's two actions (design D2).
class NewTabPageHandler : public content::WebUIMessageHandler {
 public:
  NewTabPageHandler() = default;
  NewTabPageHandler(const NewTabPageHandler&) = delete;
  NewTabPageHandler& operator=(const NewTabPageHandler&) = delete;
  ~NewTabPageHandler() override = default;

  // content::WebUIMessageHandler:
  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "search", base::BindRepeating(&NewTabPageHandler::HandleSearch,
                                      base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "openIncognitoWindow",
        base::BindRepeating(&NewTabPageHandler::HandleOpenIncognitoWindow,
                            base::Unretained(this)));
  }

 private:
  // Opens the default search engine's results for the text, in this tab, as
  // a search typed into the address bar does.
  void HandleSearch(const base::ListValue& args) {
    if (args.size() != 1 || !args[0].is_string()) {
      return;
    }
    const std::u16string text = base::UTF8ToUTF16(
        base::TrimWhitespaceASCII(args[0].GetString(), base::TRIM_ALL));
    if (text.empty()) {
      return;
    }
    Profile* profile = Profile::FromWebUI(web_ui());
    TemplateURLService* service =
        TemplateURLServiceFactory::GetForProfile(profile);
    const TemplateURL* engine = DefaultSearchEngine(profile);
    if (!service || !engine) {
      return;  // Search is off (policy); the page shows no search box.
    }
    TemplateURLRef::PostContent post_content;
    const GURL url(engine->url_ref().ReplaceSearchTerms(
        TemplateURLRef::SearchTermsArgs(text), service->search_terms_data(),
        &post_content));
    if (!url.is_valid()) {
      return;
    }
    content::OpenURLParams params(url, content::Referrer(),
                                  WindowOpenDisposition::CURRENT_TAB,
                                  ui::PAGE_TRANSITION_GENERATED,
                                  /*is_renderer_initiated=*/false);
    if (!post_content.first.empty()) {
      params.post_data = network::ResourceRequestBody::CreateFromCopyOfBytes(
          base::as_byte_span(post_content.second));
      params.extra_headers = "Content-Type: " + post_content.first + "\r\n";
    }
    web_ui()->GetWebContents()->OpenURL(params,
                                        /*navigation_handle_callback=*/{});
  }

  // Opens a new tab in an incognito window, the way "Open link in incognito
  // window" does: the browser finds or creates the incognito window.
  void HandleOpenIncognitoWindow(const base::ListValue& args) {
    if (!IncognitoModePrefs::IsIncognitoAllowed(
            Profile::FromWebUI(web_ui()))) {
      return;
    }
    web_ui()->GetWebContents()->OpenURL(
        content::OpenURLParams(GURL(chrome::kChromeUINewTabURL),
                               content::Referrer(),
                               WindowOpenDisposition::OFF_THE_RECORD,
                               ui::PAGE_TRANSITION_AUTO_TOPLEVEL,
                               /*is_renderer_initiated=*/false),
        /*navigation_handle_callback=*/{});
  }
};

}  // namespace

NewTabPageUIConfig::NewTabPageUIConfig()
    : DefaultWebUIConfig(content::kChromeUIScheme, kNewTabPageHost) {}

bool NewTabPageUIConfig::IsWebUIEnabled(
    content::BrowserContext* browser_context) {
  return UseVietBrowserNewTabPage();
}

NewTabPageUI::NewTabPageUI(content::WebUI* web_ui)
    : content::WebUIController(web_ui) {
  Profile* profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* source =
      content::WebUIDataSource::CreateAndAdd(profile, kNewTabPageHost);
  source->AddResourcePaths(kVietbrowserNewTabResources);
  source->SetDefaultResource(IDR_VIETBROWSER_NEW_TAB_NEW_TAB_PAGE_HTML);
  source->UseStringsJs();

  // Design D3: everything from the page itself, scripts also from Chromium's
  // shared resources (load_time_data.js); no connections, no form
  // submission. Chromium keeps object-src 'none', frame-ancestors 'none' and
  // the Trusted Types requirement.
  using network::mojom::CSPDirectiveName;
  source->OverrideContentSecurityPolicy(CSPDirectiveName::DefaultSrc,
                                        "default-src 'none';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::ScriptSrc,
                                        "script-src 'self' chrome://resources;");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::StyleSrc,
                                        "style-src 'self';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::FontSrc,
                                        "font-src 'self';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::ImgSrc,
                                        "img-src 'self';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::ConnectSrc,
                                        "connect-src 'none';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::FormAction,
                                        "form-action 'none';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::BaseURI,
                                        "base-uri 'none';");

  source->AddLocalizedString("title", IDS_NEW_TAB_TITLE);
  source->AddLocalizedString("searchPlaceholder",
                             IDS_VIETBROWSER_NEW_TAB_SEARCH_PLACEHOLDER);
  source->AddLocalizedString("searchButton",
                             IDS_VIETBROWSER_NEW_TAB_SEARCH_BUTTON);
  source->AddLocalizedString("appsHeading",
                             IDS_VIETBROWSER_NEW_TAB_APPS_HEADING);
  source->AddLocalizedString("comingSoon", IDS_VIETBROWSER_NEW_TAB_COMING_SOON);
  source->AddLocalizedString("incognitoTitle",
                             IDS_VIETBROWSER_NEW_TAB_INCOGNITO_TITLE);
  source->AddString("incognitoShortcut", kIncognitoShortcut);
  source->AddLocalizedString("deviceDataTitle",
                             IDS_VIETBROWSER_NEW_TAB_DEVICE_DATA_TITLE);
  // The same words settings use for why sync is unavailable (design D6).
  source->AddLocalizedString("deviceDataText",
                             IDS_VIETBROWSER_SYNC_UNAVAILABLE_REASON);

  source->AddBoolean("searchEnabled", DefaultSearchEngine(profile) != nullptr);
  source->AddBoolean("incognitoAvailable",
                     IncognitoModePrefs::IsIncognitoAllowed(profile));
  base::DictValue lists;
  lists.Set("apps", AppList());
  source->AddLocalizedStrings(lists);

  web_ui->AddMessageHandler(std::make_unique<NewTabPageHandler>());
}

NewTabPageUI::~NewTabPageUI() = default;

WEB_UI_CONTROLLER_TYPE_IMPL(NewTabPageUI)

}  // namespace vietbrowser

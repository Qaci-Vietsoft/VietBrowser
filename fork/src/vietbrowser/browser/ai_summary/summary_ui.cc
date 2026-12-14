// The page summary panel's page (add-ai-page-summary, design D9). See
// summary_ui.h.

#include "vietbrowser/browser/ai_summary/summary_ui.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/time_formatting.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "components/url_formatter/url_formatter.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "content/public/common/url_constants.h"
#include "services/network/public/mojom/content_security_policy.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_summary/availability.h"
#include "vietbrowser/browser/ai_summary/grit/vietbrowser_ai_summary_resources.h"
#include "vietbrowser/browser/ai_summary/grit/vietbrowser_ai_summary_resources_map.h"
#include "vietbrowser/browser/ai_summary/summary_controller.h"

namespace vietbrowser::ai_summary {

namespace {

using Step = SummaryController::Step;
using Failure = SummaryController::Failure;

std::u16string UnavailableText(Availability reason) {
  switch (reason) {
    case Availability::kNoGateway:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_NO_SERVICE);
    case Availability::kNotRegularProfile:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_PROFILE);
    case Availability::kNotWebPage:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_NOT_WEB_PAGE);
    case Availability::kErrorOrWarningPage:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_ERROR_PAGE);
    case Availability::kPasswordField:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_PASSWORD);
    case Availability::kAvailable:
      break;
  }
  return std::u16string();
}

std::u16string FailureText(const SummaryController::State& state) {
  switch (state.failure) {
    case Failure::kReadPage:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_ERROR_READ_PAGE);
    case Failure::kUnreachable:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_ERROR_UNREACHABLE);
    case Failure::kRateLimited:
      return l10n_util::GetStringFUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_ERROR_RATE_LIMITED,
          base::TimeFormatTimeOfDay(state.retry_at));
    case Failure::kTooLarge:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_ERROR_TOO_LARGE);
    case Failure::kRefused:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_ERROR_REFUSED);
    case Failure::kService:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_ERROR_SERVICE);
    case Failure::kNoSources:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_SUMMARY_ERROR_NO_SOURCES);
  }
  return std::u16string();
}

// What the page shows, with every text ready to set with textContent. Model
// text and the provider's name are plain strings here.
base::DictValue StateValue(const SummaryController::State& state) {
  base::DictValue value;
  switch (state.step) {
    case Step::kIdle:
      value.Set("step", "idle");
      break;
    case Step::kPreparing:
    case Step::kWorking:
      value.Set("step", "working");
      break;
    case Step::kUnavailable:
      value.Set("step", "unavailable");
      value.Set("message", UnavailableText(state.unavailable));
      break;
    case Step::kConsent: {
      const std::u16string provider = base::UTF8ToUTF16(state.provider);
      const std::u16string site = url_formatter::IDNToUnicode(state.site);
      value.Set("step", "consent");
      value.Set("title",
                l10n_util::GetStringFUTF16(
                    IDS_VIETBROWSER_AI_SUMMARY_CONSENT_TITLE, provider));
      value.Set("text",
                l10n_util::GetStringFUTF16(
                    IDS_VIETBROWSER_AI_SUMMARY_CONSENT_TEXT, site, provider));
      value.Set("remember",
                l10n_util::GetStringFUTF16(
                    IDS_VIETBROWSER_AI_SUMMARY_CONSENT_REMEMBER, site));
      break;
    }
    case Step::kDeclined:
      value.Set("step", "declined");
      break;
    case Step::kDone: {
      base::ListValue points;
      for (const SummaryPoint& point : state.summary.points) {
        base::ListValue sources;
        for (const std::string& passage : point.sources) {
          sources.Append(
              base::DictValue()
                  .Set("text", passage)
                  .Set("label", l10n_util::GetStringFUTF16(
                                    IDS_VIETBROWSER_AI_SUMMARY_GO_TO_SOURCE,
                                    base::UTF8ToUTF16(passage))));
        }
        points.Append(base::DictValue()
                          .Set("text", point.text)
                          .Set("sources", std::move(sources)));
      }
      value.Set("step", "done");
      value.Set("points", std::move(points));
      value.Set("truncated", state.truncated);
      value.Set("madeBy",
                l10n_util::GetStringFUTF16(IDS_VIETBROWSER_AI_SUMMARY_MADE_BY,
                                           base::UTF8ToUTF16(state.provider)));
      break;
    }
    case Step::kFailed:
      value.Set("step", "failed");
      value.Set("message", FailureText(state));
      break;
  }
  return value;
}

// The page's messages. Every message acts on the tab the panel belongs to;
// a page with no tab (opened by its address) shows nothing and does nothing.
class SummaryPageHandler : public content::WebUIMessageHandler,
                           public SummaryController::Observer {
 public:
  explicit SummaryPageHandler(SummaryController* controller)
      : controller_(controller) {}
  SummaryPageHandler(const SummaryPageHandler&) = delete;
  SummaryPageHandler& operator=(const SummaryPageHandler&) = delete;

  ~SummaryPageHandler() override {
    if (controller_) {
      controller_->RemoveObserver(this);
      controller_->PanelClosed();
    }
  }

  // content::WebUIMessageHandler:
  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "ready", base::BindRepeating(&SummaryPageHandler::HandleReady,
                                     base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "summarize", base::BindRepeating(&SummaryPageHandler::HandleSummarize,
                                         base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "agree", base::BindRepeating(&SummaryPageHandler::HandleAgree,
                                     base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "decline", base::BindRepeating(&SummaryPageHandler::HandleDecline,
                                       base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "openSource", base::BindRepeating(&SummaryPageHandler::HandleOpenSource,
                                          base::Unretained(this)));
  }

  void OnJavascriptAllowed() override {
    if (controller_ && !observing_) {
      controller_->AddObserver(this);
      observing_ = true;
    }
  }

  void OnJavascriptDisallowed() override {
    if (controller_ && observing_) {
      controller_->RemoveObserver(this);
      observing_ = false;
    }
  }

  // SummaryController::Observer:
  void OnSummaryStateChanged() override { SendState(); }

  void OnSummaryControllerGone() override {
    controller_ = nullptr;
    observing_ = false;
  }

 private:
  void HandleReady(const base::ListValue& args) {
    AllowJavascript();
    SendState();
  }

  void HandleSummarize(const base::ListValue& args) {
    if (controller_) {
      controller_->RequestSummary();
    }
  }

  void HandleAgree(const base::ListValue& args) {
    if (controller_ && args.size() == 1 && args[0].is_bool()) {
      controller_->Agree(/*remember=*/args[0].GetBool());
    }
  }

  void HandleDecline(const base::ListValue& args) {
    if (controller_) {
      controller_->Decline();
    }
  }

  void HandleOpenSource(const base::ListValue& args) {
    if (!controller_ || args.size() != 2 || !args[0].is_int() ||
        !args[1].is_int() || args[0].GetInt() < 0 || args[1].GetInt() < 0) {
      return;
    }
    controller_->OpenSource(static_cast<size_t>(args[0].GetInt()),
                            static_cast<size_t>(args[1].GetInt()));
  }

  void SendState() {
    if (!IsJavascriptAllowed() || !controller_) {
      return;
    }
    FireWebUIListener("state-changed", StateValue(controller_->state()));
  }

  raw_ptr<SummaryController> controller_;
  bool observing_ = false;
};

}  // namespace

SummaryUIConfig::SummaryUIConfig()
    : DefaultWebUIConfig(content::kChromeUIScheme, kSummaryHost) {}

bool SummaryUIConfig::IsWebUIEnabled(content::BrowserContext* browser_context) {
  return AvailabilityForProfile(*Profile::FromBrowserContext(
             browser_context)) == Availability::kAvailable;
}

SummaryUI::SummaryUI(content::WebUI* web_ui)
    : content::WebUIController(web_ui) {
  Profile* profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* source =
      content::WebUIDataSource::CreateAndAdd(profile, kSummaryHost);
  source->AddResourcePaths(kVietbrowserAiSummaryResources);
  source->SetDefaultResource(
      IDR_VIETBROWSER_AI_SUMMARY_AI_SUMMARY_RESOURCES_SUMMARY_HTML);
  source->UseStringsJs();

  // Design D9: scripts only from the page and Chromium's shared resources;
  // the brand fonts from the page; no images, connections or forms.
  // Chromium keeps object-src 'none', frame-ancestors 'none' and the Trusted
  // Types requirement, so nothing in the page can run model text as script.
  using network::mojom::CSPDirectiveName;
  source->OverrideContentSecurityPolicy(CSPDirectiveName::DefaultSrc,
                                        "default-src 'none';");
  source->OverrideContentSecurityPolicy(
      CSPDirectiveName::ScriptSrc, "script-src 'self' chrome://resources;");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::StyleSrc,
                                        "style-src 'self';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::FontSrc,
                                        "font-src 'self';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::ImgSrc,
                                        "img-src 'none';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::ConnectSrc,
                                        "connect-src 'none';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::FormAction,
                                        "form-action 'none';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::BaseURI,
                                        "base-uri 'none';");

  source->AddLocalizedString("title", IDS_VIETBROWSER_AI_SUMMARY_PANEL_TITLE);
  source->AddLocalizedString("summarize", IDS_VIETBROWSER_AI_SUMMARY_MENU);
  source->AddLocalizedString("working", IDS_VIETBROWSER_AI_SUMMARY_WORKING);
  source->AddLocalizedString("unavailableTitle",
                             IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_TITLE);
  source->AddLocalizedString("send", IDS_VIETBROWSER_AI_SUMMARY_CONSENT_SEND);
  source->AddLocalizedString("decline",
                             IDS_VIETBROWSER_AI_SUMMARY_CONSENT_DECLINE);
  source->AddLocalizedString("declined", IDS_VIETBROWSER_AI_SUMMARY_DECLINED);
  source->AddLocalizedString("sources", IDS_VIETBROWSER_AI_SUMMARY_SOURCES);
  source->AddLocalizedString("truncated", IDS_VIETBROWSER_AI_SUMMARY_TRUNCATED);
  source->AddLocalizedString("failedTitle",
                             IDS_VIETBROWSER_AI_SUMMARY_FAILED_TITLE);
  source->AddLocalizedString("tryAgain", IDS_VIETBROWSER_AI_SUMMARY_TRY_AGAIN);

  web_ui->AddMessageHandler(std::make_unique<SummaryPageHandler>(
      SummaryController::ForPanel(web_ui->GetWebContents())));
}

SummaryUI::~SummaryUI() = default;

WEB_UI_CONTROLLER_TYPE_IMPL(SummaryUI)

}  // namespace vietbrowser::ai_summary

// One tab's page summary (add-ai-page-summary, design D7 to D9). See
// summary_controller.h.

#include "vietbrowser/browser/ai_summary/summary_controller.h"

#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/strings/string_util.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/service_manager/public/cpp/interface_provider.h"
#include "ui/base/page_transition_types.h"
#include "vietbrowser/browser/ai_summary/config.h"
#include "vietbrowser/browser/ai_summary/consent_store.h"
#include "vietbrowser/browser/ai_summary/source_link.h"

namespace vietbrowser::ai_summary {

namespace {

// Ties a summary panel's WebContents to the tab it summarizes.
class PanelTab : public content::WebContentsUserData<PanelTab> {
 public:
  ~PanelTab() override = default;

  content::WebContents* tab() const { return tab_.get(); }

 private:
  friend class content::WebContentsUserData<PanelTab>;
  PanelTab(content::WebContents* panel, content::WebContents& tab)
      : content::WebContentsUserData<PanelTab>(*panel),
        tab_(tab.GetWeakPtr()) {}

  const base::WeakPtr<content::WebContents> tab_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(PanelTab);

// The site as the user knows it: "tin-tuc.test" for
// "https://www.tin-tuc.test/bai-viet".
std::string SiteName(const GURL& url) {
  return std::string(GURL(ConsentStore::SiteKey(url)).host());
}

}  // namespace

SummaryController::State::State() = default;
SummaryController::State::State(const State&) = default;
SummaryController::State& SummaryController::State::operator=(const State&) =
    default;
SummaryController::State::~State() = default;

SummaryController::SummaryController(content::WebContents* tab)
    : content::WebContentsObserver(tab),
      content::WebContentsUserData<SummaryController>(*tab) {}

SummaryController::~SummaryController() {
  for (Observer& observer : observers_) {
    observer.OnSummaryControllerGone();
  }
}

// static
SummaryController* SummaryController::ForPanel(content::WebContents* panel) {
  if (!panel) {
    return nullptr;
  }
  PanelTab* panel_tab = PanelTab::FromWebContents(panel);
  if (!panel_tab || !panel_tab->tab()) {
    return nullptr;
  }
  return SummaryController::GetOrCreateForWebContents(panel_tab->tab());
}

// static
void SummaryController::AttachPanel(content::WebContents& panel,
                                    content::WebContents& tab) {
  PanelTab::CreateForWebContents(&panel, tab);
}

void SummaryController::RequestSummary() {
  CancelRun();
  const Availability availability = AvailabilityForPage(*web_contents());
  if (availability != Availability::kAvailable) {
    SetUnavailable(availability);
    return;
  }
  page_url_ = web_contents()->GetLastCommittedURL();
  SetStep(Step::kPreparing);
  // Local only: the text stays in the browser until the site's consent.
  ExtractPageText(*web_contents(),
                  base::BindOnce(&SummaryController::OnPageText,
                                 run_weak_factory_.GetWeakPtr()));
}

void SummaryController::OnPageText(std::optional<PageText> page_text) {
  if (!page_text ||
      base::TrimWhitespaceASCII(page_text->text, base::TRIM_ALL).empty()) {
    Fail(Failure::kReadPage);
    return;
  }
  if (page_text->has_password_field) {
    SetUnavailable(Availability::kPasswordField);
    return;
  }
  page_text_ = std::move(page_text);

  // design D10: the gateway is asked for its provider only now, after the
  // user asked; nothing of the page goes with this request.
  client_ = std::make_unique<GatewayClient>(
      GatewayUrl(), web_contents()
                        ->GetBrowserContext()
                        ->GetDefaultStoragePartition()
                        ->GetURLLoaderFactoryForBrowserProcess());
  client_->GetInfo(base::BindOnce(&SummaryController::OnInfo,
                                  run_weak_factory_.GetWeakPtr()));
}

void SummaryController::OnInfo(GatewayResult<GatewayInfo> info) {
  if (!info.has_value()) {
    FailFromGateway(info.error());
    return;
  }
  state_.provider = info->provider;
  max_text_chars_ = info->max_text_chars;

  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  const bool remembered =
      ConsentStore(*profile->GetPrefs()).IsRemembered(page_url_);
  if (remembered || (!consent_for_panel_.empty() &&
                     consent_for_panel_ == ConsentStore::SiteKey(page_url_))) {
    Send();
    return;
  }
  state_.site = SiteName(page_url_);
  SetStep(Step::kConsent);
}

void SummaryController::Agree(bool remember) {
  if (state_.step != Step::kConsent) {
    return;
  }
  if (remember) {
    Profile* profile =
        Profile::FromBrowserContext(web_contents()->GetBrowserContext());
    ConsentStore(*profile->GetPrefs()).Remember(page_url_);
  } else {
    consent_for_panel_ = ConsentStore::SiteKey(page_url_);
  }
  Send();
}

void SummaryController::Decline() {
  if (state_.step != Step::kConsent) {
    return;
  }
  CancelRun();
  SetStep(Step::kDeclined);
}

void SummaryController::PanelClosed() {
  consent_for_panel_.clear();
  if (state_.step == Step::kConsent) {
    Decline();
  }
}

void SummaryController::Send() {
  CHECK(page_text_);
  CHECK(client_);
  CutTextResult cut = CutText(page_text_->text, max_text_chars_);
  state_.truncated = cut.truncated;
  sent_size_ = cut.text.size();
  SetStep(Step::kWorking);
  client_->Summarize(SummaryRequest{.title = page_text_->title,
                                    .text = std::move(cut.text),
                                    .truncated = cut.truncated},
                     base::BindOnce(&SummaryController::OnSummary,
                                    run_weak_factory_.GetWeakPtr()));
}

void SummaryController::OnSummary(GatewayResult<Summary> summary) {
  if (!summary.has_value()) {
    FailFromGateway(summary.error());
    return;
  }
  state_.summary = std::move(summary.value());
  // The links to the sources are made now, with the text that was sent
  // (design D7); the text is not kept.
  const SourceFinder finder(
      std::string_view(page_text_->text).substr(0, sent_size_));
  source_directives_.clear();
  for (const SummaryPoint& point : state_.summary.points) {
    std::vector<std::string>& directives = source_directives_.emplace_back();
    for (const std::string& passage : point.sources) {
      directives.push_back(finder.TextDirective(passage));
    }
  }
  client_.reset();
  page_text_.reset();
  SetStep(Step::kDone);
}

void SummaryController::OpenSource(size_t point, size_t source) {
  if (state_.step != Step::kDone || point >= source_directives_.size() ||
      source >= source_directives_[point].size()) {
    return;
  }
  const GURL target = SourceLink(web_contents()->GetLastCommittedURL(),
                                 source_directives_[point][source]);
  if (!target.is_valid()) {
    return;
  }
  // Chromium keeps the highlights of earlier text directives on a
  // same-document navigation, so after a few choices the page would show
  // several passages highlighted. They are removed first (found in the
  // manual run of task 5.2).
  fragments_.reset();
  web_contents()->GetPrimaryMainFrame()->GetRemoteInterfaces()->GetInterface(
      fragments_.BindNewPipeAndPassReceiver());
  // If the page cannot answer, the source is shown all the same.
  fragments_.set_disconnect_handler(base::BindOnce(
      &SummaryController::GoToSource, run_weak_factory_.GetWeakPtr(), target));
  fragments_->ExtractTextFragmentsMatches(
      base::BindOnce(&SummaryController::OnHighlights,
                     run_weak_factory_.GetWeakPtr(), target));
}

void SummaryController::OnHighlights(
    const GURL& target,
    const std::vector<std::string>& highlights) {
  if (highlights.empty()) {
    // Nothing to remove. Removing would also rewrite the page's address and
    // fire a popstate event at the page, so it is done only when needed.
    GoToSource(target);
    return;
  }
  // The page handles one pipe's messages in order: when it answers again,
  // the highlights are gone.
  fragments_->RemoveFragments();
  fragments_->ExtractTextFragmentsMatches(
      base::IgnoreArgs<const std::vector<std::string>&>(
          base::BindOnce(&SummaryController::GoToSource,
                         run_weak_factory_.GetWeakPtr(), target)));
}

void SummaryController::GoToSource(const GURL& target) {
  fragments_.reset();
  content::NavigationController::LoadURLParams params(target);
  params.transition_type = ui::PAGE_TRANSITION_LINK;
  web_contents()->GetController().LoadURLWithParams(params);
}

void SummaryController::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void SummaryController::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

void SummaryController::PrimaryPageChanged(content::Page& page) {
  // A summary is of one page: another page starts over. (Choosing a source
  // is a same-document navigation, which keeps the summary.)
  CancelRun();
  SetStep(Step::kIdle);
}

void SummaryController::CancelRun() {
  run_weak_factory_.InvalidateWeakPtrs();
  fragments_.reset();
  client_.reset();
  page_text_.reset();
  max_text_chars_ = 0;
  sent_size_ = 0;
  source_directives_.clear();
}

void SummaryController::SetStep(Step step) {
  if (step != Step::kUnavailable) {
    state_.unavailable = Availability::kAvailable;
  }
  if (step != Step::kConsent) {
    state_.site.clear();
  }
  if (step != Step::kDone) {
    state_.summary = Summary();
  }
  if (step == Step::kIdle || step == Step::kPreparing ||
      step == Step::kUnavailable) {
    state_.provider.clear();
    state_.truncated = false;
  }
  state_.step = step;
  for (Observer& observer : observers_) {
    observer.OnSummaryStateChanged();
  }
}

void SummaryController::SetUnavailable(Availability reason) {
  CancelRun();
  state_.unavailable = reason;
  SetStep(Step::kUnavailable);
}

void SummaryController::Fail(Failure failure) {
  CancelRun();
  state_.failure = failure;
  SetStep(Step::kFailed);
}

void SummaryController::FailFromGateway(const GatewayFailure& failure) {
  switch (failure.error) {
    case GatewayError::kUnreachable:
      Fail(Failure::kUnreachable);
      return;
    case GatewayError::kRateLimited:
      state_.retry_at = base::Time::Now() + failure.retry_after;
      Fail(Failure::kRateLimited);
      return;
    case GatewayError::kTooLarge:
      Fail(Failure::kTooLarge);
      return;
    case GatewayError::kProviderRefused:
      Fail(Failure::kRefused);
      return;
    case GatewayError::kNoSummary:
      Fail(Failure::kNoSources);
      return;
    case GatewayError::kBadAnswer:
    case GatewayError::kProviderAuth:
    case GatewayError::kProviderUnavailable:
    case GatewayError::kBadRequest:
      Fail(Failure::kService);
      return;
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(SummaryController);

}  // namespace vietbrowser::ai_summary

// One tab's page summary, from the request to the answer (add-ai-page-summary,
// design D8 and D9).

#ifndef VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_CONTROLLER_H_
#define VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_CONTROLLER_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/weak_ptr.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/time/time.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "third_party/blink/public/mojom/link_to_text/link_to_text.mojom.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_summary/availability.h"
#include "vietbrowser/browser/ai_summary/gateway_client.h"
#include "vietbrowser/browser/ai_summary/page_text.h"

namespace vietbrowser::ai_summary {

// One tab's page summary (change add-ai-page-summary, design D8 and D9): the
// steps from the user's request to the summary, and the state the panel
// shows. It lives with the tab, so the panel's page only shows it, and a
// panel that is closed and opened again shows the same state without sending
// anything. A new page in the tab starts it over.
//
// Nothing leaves the device before the user asks (RequestSummary()), and the
// page's text leaves it only after the site's consent (Agree(), or a site
// remembered in ConsentStore).
class SummaryController
    : public content::WebContentsObserver,
      public content::WebContentsUserData<SummaryController> {
 public:
  enum class Step {
    // Nothing asked on this page.
    kIdle,
    // Reading the page and asking the gateway which provider it uses.
    kPreparing,
    // Not offered for this page; State::unavailable says why.
    kUnavailable,
    // Waiting for the user's consent for State::site and State::provider.
    kConsent,
    // The user declined: nothing was sent.
    kDeclined,
    // The page's text was sent; waiting for the summary.
    kWorking,
    // State::summary holds the summary.
    kDone,
    // No summary; State::failure says why.
    kFailed,
  };

  // Why no summary was made, in the words the panel uses.
  enum class Failure {
    kReadPage,
    kUnreachable,
    kRateLimited,
    kTooLarge,
    kRefused,
    kService,
    kNoSources,
  };

  struct State {
    State();
    State(const State&);
    State& operator=(const State&);
    ~State();

    Step step = Step::kIdle;
    Availability unavailable = Availability::kAvailable;
    Failure failure = Failure::kService;
    // kRateLimited: when to try again.
    base::Time retry_at;
    // kConsent: the site, as the user knows it ("tin-tuc.test").
    std::string site;
    // kConsent, kWorking and kDone: the provider the gateway reported.
    std::string provider;
    // kDone.
    Summary summary;
    bool truncated = false;
  };

  class Observer : public base::CheckedObserver {
   public:
    virtual void OnSummaryStateChanged() = 0;
    // The tab is going away: the observer must not use the controller again.
    virtual void OnSummaryControllerGone() = 0;
  };

  SummaryController(const SummaryController&) = delete;
  SummaryController& operator=(const SummaryController&) = delete;
  ~SummaryController() override;

  // The tab a summary panel's page shows, or null. `panel` is the page's
  // WebContents, which AttachPanel() tied to a tab.
  static SummaryController* ForPanel(content::WebContents* panel);

  // Ties the panel's WebContents to `tab`, before it loads its page.
  static void AttachPanel(content::WebContents& panel,
                          content::WebContents& tab);

  // The user asked for a summary of the current page (the menus, or "Try
  // again" in the panel). Starts over, whatever the current step.
  void RequestSummary();

  // The user's answer to the consent question. Agreeing with `remember`
  // stores the site; otherwise the consent lasts until the panel closes.
  void Agree(bool remember);
  void Decline();

  // The panel's page went away (the panel closed). A consent not given is a
  // consent declined, and a one-time consent ends.
  void PanelClosed();

  // Shows the tab's passage `source` of point `point`: a same-document
  // navigation to the page's address with a text directive (design D7).
  // The page's earlier highlights are removed first, so that only the
  // passage chosen last is highlighted.
  void OpenSource(size_t point, size_t source);

  const State& state() const { return state_; }

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

 private:
  friend class content::WebContentsUserData<SummaryController>;
  explicit SummaryController(content::WebContents* tab);

  // content::WebContentsObserver:
  void PrimaryPageChanged(content::Page& page) override;

  // Drops the request in progress, if any; its answer will be ignored.
  void CancelRun();
  void SetStep(Step step);
  void SetUnavailable(Availability reason);
  void Fail(Failure failure);
  void FailFromGateway(const GatewayFailure& failure);

  void OnPageText(std::optional<PageText> page_text);
  void OnInfo(GatewayResult<GatewayInfo> info);
  void Send();
  void OnSummary(GatewayResult<Summary> summary);

  // The steps of OpenSource(): the page's current highlights, then the
  // navigation to `target`.
  void OnHighlights(const GURL& target,
                    const std::vector<std::string>& highlights);
  void GoToSource(const GURL& target);

  State state_;
  // The run in progress: the page it is for, its text, and the gateway.
  GURL page_url_;
  std::optional<PageText> page_text_;
  size_t max_text_chars_ = 0;
  // The size of the beginning of `page_text_` that was sent.
  size_t sent_size_ = 0;
  std::unique_ptr<GatewayClient> client_;
  // The site of a one-time consent, while the panel is open.
  std::string consent_for_panel_;

  // The text directive of each source of the summary shown, by point
  // (source_link.h), made while the page text was still at hand.
  std::vector<std::vector<std::string>> source_directives_;

  // The page's text fragments, while OpenSource() removes its earlier
  // highlights. A newer choice of source replaces it.
  mojo::Remote<blink::mojom::TextFragmentReceiver> fragments_;

  base::ObserverList<Observer> observers_;
  // Invalidated by CancelRun(), so that a cancelled run's callbacks do
  // nothing.
  base::WeakPtrFactory<SummaryController> run_weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace vietbrowser::ai_summary

#endif  // VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_CONTROLLER_H_

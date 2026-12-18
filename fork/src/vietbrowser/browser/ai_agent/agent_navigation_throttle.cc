// The navigation throttle of agent tabs (add-ai-agent, design D8). See
// agent_navigation_throttle.h.

#include "vietbrowser/browser/ai_agent/agent_navigation_throttle.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/strcat.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_agent/agent_dialogs.h"
#include "vietbrowser/browser/ai_agent/agent_policy.h"
#include "vietbrowser/browser/ai_agent/agent_session.h"

namespace vietbrowser::ai_agent {

namespace {

class AgentNavigationThrottle : public content::NavigationThrottle {
 public:
  explicit AgentNavigationThrottle(
      content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}
  ~AgentNavigationThrottle() override = default;

  // content::NavigationThrottle:
  ThrottleCheckResult WillStartRequest() override {
    return Check(/*at_start=*/true);
  }
  ThrottleCheckResult WillRedirectRequest() override {
    return Check(/*at_start=*/false);
  }
  const char* GetNameForLogging() override {
    return "VietBrowserAiAgentNavigationThrottle";
  }

 private:
  enum class Step { kSite, kForm };

  AgentSession* Session() {
    AgentSession* const session =
        AgentSession::ForTab(navigation_handle()->GetWebContents());
    // Inert while the user has control (design D8).
    return (session && !session->user_has_control()) ? session : nullptr;
  }

  ThrottleCheckResult Check(bool at_start) {
    AgentSession* const session = Session();
    if (!session) {
      return PROCEED;
    }
    const GURL& url = navigation_handle()->GetURL();
    CallFacts facts;
    facts.url = url;
    facts.site_permission = session->PermissionFor(url);
    const Decision decision = CheckCall(facts);
    switch (decision.outcome) {
      case Decision::Outcome::kRefuse:
        Note(*session, base::StrCat({"A navigation was stopped: ",
                                     decision.message}));
        return CANCEL_AND_IGNORE;
      case Decision::Outcome::kAskSite:
        return Ask(*session, Step::kSite, at_start);
      case Decision::Outcome::kAllow:
        break;
    }
    return at_start ? CheckForm(*session) : PROCEED;
  }

  // A form that posts and loads a page, sent from the page (spec:
  // confirmation before consequences).
  ThrottleCheckResult CheckForm(AgentSession& session) {
    if (navigation_handle()->IsPost() &&
        navigation_handle()->IsRendererInitiated()) {
      return Ask(session, Step::kForm, /*at_start=*/true);
    }
    return PROCEED;
  }

  ThrottleCheckResult Ask(AgentSession& session, Step step, bool at_start) {
    content::WebContents* const contents =
        navigation_handle()->GetWebContents();
    const GURL url = navigation_handle()->GetURL();
    auto answer = base::BindOnce(&AgentNavigationThrottle::OnAnswer,
                                 weak_factory_.GetWeakPtr(), step, at_start);
    asking_ = true;
    answered_.reset();
    if (step == Step::kSite) {
      session.AskSite(url, *contents, std::move(answer));
    } else {
      session.Ask(Question::Kind::kForm, url, *contents, std::move(answer));
    }
    asking_ = false;
    if (!answered_) {
      return DEFER;
    }
    // Answered at once (a site already answered, or a test).
    return Decide(step, at_start, *answered_);
  }

  void OnAnswer(Step step, bool at_start, bool allowed) {
    if (asking_) {
      answered_ = allowed;
      return;
    }
    const ThrottleCheckResult result = Decide(step, at_start, allowed);
    if (result.action() == DEFER) {
      return;
    }
    if (result.action() == PROCEED) {
      Resume();
    } else {
      CancelDeferredNavigation(result);
    }
  }

  ThrottleCheckResult Decide(Step step, bool at_start, bool allowed) {
    AgentSession* const session = Session();
    if (!allowed) {
      if (session) {
        const std::optional<Site> site =
            SiteOf(navigation_handle()->GetURL());
        const std::string name = site ? site->domain : std::string();
        Note(*session,
             step == Step::kSite
                 ? base::StrCat({"A navigation was stopped: the user did not "
                                 "allow ",
                                 name, " for this session."})
                 : base::StrCat({"The user did not allow sending the form to ",
                                 name, ": nothing was sent."}));
      }
      return CANCEL_AND_IGNORE;
    }
    if (step == Step::kSite && at_start && session) {
      return CheckForm(*session);
    }
    return PROCEED;
  }

  void Note(AgentSession& session, std::string note) {
    session.AddNote(navigation_handle()->GetWebContents(), std::move(note));
  }

  bool asking_ = false;
  std::optional<bool> answered_;
  base::WeakPtrFactory<AgentNavigationThrottle> weak_factory_{this};
};

}  // namespace

void MaybeCreateAndAddNavigationThrottle(
    content::NavigationThrottleRegistry& registry) {
  content::NavigationHandle& handle = registry.GetNavigationHandle();
  if (!handle.IsInPrimaryMainFrame() ||
      !AgentSession::ForTab(handle.GetWebContents())) {
    return;
  }
  registry.AddThrottle(std::make_unique<AgentNavigationThrottle>(registry));
}

}  // namespace vietbrowser::ai_agent

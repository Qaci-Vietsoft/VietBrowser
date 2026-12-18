// An agent session (add-ai-agent, design D5): one approved connection, its
// tab group "Claude" in one window, the sites the user allowed or denied in
// it, and the hand-over. It runs the rules' steps 1 to 4 before each tool
// (design D7), asks the site questions, and answers for the navigation
// throttle and the downloads (design D8). The service (agent_service.h)
// owns it and ends it.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_AGENT_SESSION_H_
#define VIETBROWSER_BROWSER_AI_AGENT_AGENT_SESSION_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_interface.h"
#include "vietbrowser/browser/ai_agent/agent_dialogs.h"
#include "vietbrowser/browser/ai_agent/agent_policy.h"
#include "vietbrowser/browser/ai_agent/mcp/mcp_server.h"

class BrowserWindowInterface;
class GURL;

namespace content {
class WebContents;
}  // namespace content

namespace vietbrowser::ai_agent {

class AgentTab;

// The name of the agent's tab group.
inline constexpr char16_t kAgentGroupName[] = u"Claude";

// The longest hand-over message shown, in characters.
inline constexpr size_t kMaxHandOverMessageChars = 300;

class AgentSession : public TabStripModelObserver {
 public:
  using Done = base::OnceCallback<void(mcp::ToolResult)>;

  enum class EndReason {
    // "Dừng" in a bar or in the panel.
    kStopped,
    // The setting or the feature turned off: as "Dừng" (spec).
    kSettingOff,
    // The agent's connection closed.
    kDisconnected,
    // The session's window closed.
    kWindowClosed,
    // The profile or the browser is shutting down.
    kShutdown,
  };

  class Delegate {
   public:
    virtual ~Delegate() = default;
    // The session asks to be ended: "Dừng", or its window closed. The
    // service ends it from a task of its own.
    virtual void OnSessionEndRequested(EndReason reason) = 0;
    // The allowed sites, the hand-over or the tabs changed.
    virtual void OnSessionChanged() = 0;
  };

  AgentSession(BrowserWindowInterface& window, Delegate& delegate);
  AgentSession(const AgentSession&) = delete;
  AgentSession& operator=(const AgentSession&) = delete;
  // Removes the bars and detaches from the tabs. The tabs stay open, in
  // their group (design D5).
  ~AgentSession() override;

  // The session whose group holds `contents`, or null.
  static AgentSession* ForTab(content::WebContents* contents);

  // The session's window; null once it closed.
  BrowserWindowInterface* window() { return window_; }
  base::WeakPtr<AgentSession> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }
  bool user_has_control() const { return hand_over_.has_value(); }
  // The sites allowed in this session, as the dialogs name them, in the
  // order the user allowed them.
  std::vector<std::u16string> AllowedSiteLabels() const;
  // The agent's tabs, for tests.
  int TabNumberOf(content::WebContents* contents) const;

  // A tools/call of the session's connection. `done` runs once, unless
  // CancelCall() runs first.
  void HandleToolCall(int call_id,
                      std::string_view tool,
                      const base::DictValue& arguments,
                      Done done);
  // notifications/cancelled.
  void CancelCall(int call_id);

  // Answers every call not answered with the reason's sentence, and closes
  // the questions still open (as a refusal). The service destroys the
  // session next.
  void End(EndReason reason);

  // "Tiếp tục" in a bar.
  void ResumeAfterHandOver();
  // "Dừng" in a bar or the panel.
  void RequestStop();

  // For the tabs, the navigation throttle and the downloads.

  // Steps 1 to 5 for `tab` now, at its current address; a site not asked
  // yet is refused, since the page changed under the call.
  Decision CheckNow(AgentTab& tab, std::optional<InputTarget> target);
  SitePermission PermissionFor(const GURL& url) const;
  // Asks the site question for `url` in `tab`, once for each site: calls
  // waiting for the same site share the answer. `answer` may run at once.
  void AskSite(const GURL& url,
               content::WebContents& tab,
               base::OnceCallback<void(bool allowed)> answer);
  // Asks a form or download question in `tab`. On End() it is answered
  // with a refusal.
  void Ask(Question::Kind kind,
           const GURL& url,
           content::WebContents& tab,
           AnswerCallback answer);
  // A note for the agent's next result in `contents`' tab.
  void AddNote(content::WebContents* contents, std::string note);

  // TabStripModelObserver:
  void OnTabStripModelChanged(TabStripModel* tab_strip_model,
                              const TabStripModelChange& change,
                              const TabStripSelectionChange& selection) override;
  void TabGroupedStateChanged(TabStripModel* tab_strip_model,
                              std::optional<tab_groups::TabGroupId> old_group,
                              std::optional<tab_groups::TabGroupId> new_group,
                              tabs::TabInterface* tab,
                              int index) override;

 private:
  struct SiteQuestion;
  struct HandOver {
    int call_id = 0;
    std::u16string message;
  };

  TabStripModel* tab_strip_model();
  // The agent's tab numbered `number`, while it is in the group.
  AgentTab* FindTab(int number);
  AgentTab* FindTab(content::WebContents* contents);
  // Adds `tab` to the session, with its number, its bar and its CDP
  // session. Does nothing for a tab already in.
  void AddTab(tabs::TabInterface& tab);
  void RemoveTab(tabs::TabInterface* tab);
  bool IsInGroup(tabs::TabInterface& tab);

  CallFacts FactsFor(AgentTab* tab, int number);
  // Runs steps 1 to 4 for `url` in `tab`, asking the site question when
  // needed, then runs `next` or answers `done` with the refusal.
  // `current_page`: `url` is the tab's page, not a destination.
  void CheckAddress(int call_id,
                    int number,
                    const GURL& url,
                    bool current_page,
                    Done done,
                    base::OnceCallback<void(Done)> next);
  void ActivateTab(content::WebContents& contents);
  void RunTool(int call_id,
               std::string tool,
               base::DictValue arguments,
               Done done);
  void TabsList(Done done);
  void TabOpen(int call_id, const base::DictValue& arguments, Done done);
  void TabClose(int number, Done done);
  void HandOverToUser(int call_id,
                      AgentTab& tab,
                      const base::DictValue& arguments,
                      Done done);
  void EndHandOver(std::string answer);
  void UpdateBars();
  void OnSiteAnswered(std::string key, bool allowed);
  void OnBrowserDidClose(BrowserWindowInterface* window);
  // Keeps `done` so that End() can answer it; returns the wrapped callback.
  Done Track(int call_id, Done done);
  void Untrack(int call_id);
  void NotifyChanged();

  raw_ptr<BrowserWindowInterface> window_;
  const raw_ref<Delegate> delegate_;
  bool ended_ = false;

  // The group, once the agent opened its first tab.
  std::optional<tab_groups::TabGroupId> group_;
  // The tabs in the group, by number.
  std::map<int, std::unique_ptr<AgentTab>> tabs_;
  // Every number given in this session, so that a tab that leaves and
  // comes back keeps its number, and numbers are never reused.
  std::map<tabs::TabHandle, int> numbers_;
  int next_number_ = 1;

  // Sites by key ("https://vnexpress.net"): the answers, and the labels of
  // the allowed ones in order.
  std::map<std::string, bool> site_answers_;
  std::vector<std::u16string> allowed_labels_;
  std::map<std::string, std::unique_ptr<SiteQuestion>> site_questions_;
  // Form and download questions.
  std::map<int, std::pair<std::unique_ptr<OpenQuestion>, AnswerCallback>>
      questions_;
  int next_question_id_ = 1;

  std::optional<HandOver> hand_over_;
  // The hand-over call's answer, run by "Tiếp tục".
  Done hand_over_done_;
  // The calls not answered yet, by id, for End().
  std::map<int, Done> calls_;

  base::CallbackListSubscription browser_did_close_subscription_;
  base::WeakPtrFactory<AgentSession> weak_factory_{this};
};

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_AGENT_SESSION_H_

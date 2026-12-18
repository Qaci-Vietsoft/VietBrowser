// One tab of the agent's group, and the tools that act in it (add-ai-agent,
// design D6). Each tab has the browser's own CDP session (cdp_client.h),
// through which the tools send fixed commands only. The session
// (agent_session.h) runs steps 1 to 4 of the rules before a tool starts;
// the tools find their target and ask the session for step 5 just before
// any input reaches the page, so that nothing is sent once the session has
// stopped, the user has control or the tab left the group.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_AGENT_TOOLS_H_
#define VIETBROWSER_BROWSER_AI_AGENT_AGENT_TOOLS_H_

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/gfx/geometry/point_f.h"
#include "vietbrowser/browser/ai_agent/agent_policy.h"
#include "vietbrowser/browser/ai_agent/cdp_client.h"
#include "vietbrowser/browser/ai_agent/key_presses.h"
#include "vietbrowser/browser/ai_agent/mcp/mcp_server.h"

namespace content {
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace vietbrowser::ai_agent {

class AgentSession;

// The most characters `type` sends in one call.
inline constexpr size_t kMaxTypedChars = 10000;
// The most characters page_text returns (design D6).
inline constexpr size_t kMaxPageTextChars = 50000;
// The widest screenshot, in pixels (design D6).
inline constexpr int kMaxScreenshotWidth = 1280;

class AgentTab : public content::WebContentsObserver {
 public:
  using Done = base::OnceCallback<void(mcp::ToolResult)>;

  AgentTab(AgentSession& session, tabs::TabInterface& tab, int number);
  AgentTab(const AgentTab&) = delete;
  AgentTab& operator=(const AgentTab&) = delete;
  // Detaches the CDP session and removes the bar. A call in flight is
  // dropped: the session answers it.
  ~AgentTab() override;

  int number() const { return number_; }
  tabs::TabInterface& tab() { return *tab_; }
  content::WebContents* contents();

  // A call is in flight in this tab (design D4: one per tab).
  bool busy() const { return call_id_.has_value(); }
  std::optional<int> call_id() const { return call_id_; }
  // Drops the call in flight without answering it.
  void CancelCall();

  // The tools, after the session's steps 1 to 4. `done` runs once.
  void Navigate(int call_id, const base::DictValue& args, Done done);
  void Screenshot(int call_id, Done done);
  void ReadPage(int call_id, const base::DictValue& args, Done done);
  void PageText(int call_id, Done done);
  void Find(int call_id, const base::DictValue& args, Done done);
  void Click(int call_id, const base::DictValue& args, Done done);
  void Type(int call_id, const base::DictValue& args, Done done);
  void Key(int call_id, const base::DictValue& args, Done done);
  void Scroll(int call_id, const base::DictValue& args, Done done);
  void SetValue(int call_id, const base::DictValue& args, Done done);
  void Wait(int call_id, const base::DictValue& args, Done done);

  // The bar, usual or with a hand-over message.
  void ShowBar(const std::u16string& hand_over_message);
  // While the user has control, file choosers work for the user (design
  // D8); otherwise the agent's are cancelled.
  void SetUserHasControl(bool user_has_control);

  // Something the agent should be told with the next result of this tab: a
  // navigation or download that was stopped, a file chooser that was
  // cancelled.
  void AddNote(std::string note);

  // content::WebContentsObserver:
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override;
  void DidStopLoading() override;

 private:
  struct Element;

  // Starts a call: false (and `done` answered) when one is in flight.
  bool Begin(int call_id, Done& done);
  // Answers the call in flight, with the notes.
  void Finish(mcp::ToolResult result);
  void Fail(std::string message);
  base::WeakPtr<AgentTab> CallWeakPtr() {
    return call_weak_factory_.GetWeakPtr();
  }

  // The CDP session, attached on first use and after the contents change.
  CdpClient* Cdp();
  // Sends a command for the call in flight. `next` runs with its result;
  // an error ends the call with "<what> failed".
  void Command(std::string_view method,
               base::DictValue params,
               base::OnceCallback<void(base::DictValue)> next);
  void OnCdpEvent(std::string_view method, const base::DictValue& params);
  void OnCdpClosed();
  void OnWillDiscardContents(tabs::TabInterface* tab,
                             content::WebContents* old_contents,
                             content::WebContents* new_contents);

  // The DOM node of reference `ref`, or a stale reference error.
  std::optional<int> NodeOfRef(const base::DictValue& args);
  // Reads the page's private fields, then its accessibility tree.
  void ReadTree(base::OnceCallback<void(base::ListValue nodes,
                                        std::set<int> private_nodes)> next);
  // The target at `point` (CSS pixels of the viewport) and, when given, of
  // the node `ref_node`, for step 5.
  void TargetAt(gfx::PointF point,
                std::optional<int> ref_node,
                base::OnceCallback<void(InputTarget)> next);
  // The target of keys and typing: the focused element.
  void FocusedTarget(base::OnceCallback<void(InputTarget)> next);
  // Merges what DOM.describeNode said of `node` into `target`.
  void AddNodeToTarget(const base::DictValue& node,
                       std::optional<std::string> frame_id,
                       InputTarget& target);
  // The frame whose DevTools id is `frame_id`, in this tab.
  content::RenderFrameHost* FrameOf(std::string_view frame_id);
  // Step 5 and the steps before it again, just before input is sent.
  bool CheckTarget(const InputTarget& target);
  // The point of `ref`, scrolled into view.
  void PointOfNode(int node, base::OnceCallback<void(gfx::PointF)> next);
  // A point given in screenshot pixels, in CSS pixels.
  std::optional<gfx::PointF> PointOfArgs(const base::DictValue& args);
  void ClickAt(gfx::PointF point,
               std::string button,
               int count,
               base::OnceClosure next);
  void SendKeys(std::vector<KeyPress> presses, base::OnceClosure next);
  // After an action: lets a navigation it started begin and finish, then
  // answers with `text`.
  void SettleThenFinish(std::string text);
  void FinishWithPageState(std::string text);
  // Waits until the page stops loading, at most `timeout`.
  void WaitForLoad(base::TimeDelta timeout, base::OnceClosure next);

  const raw_ref<AgentSession> session_;
  const raw_ptr<tabs::TabInterface> tab_;
  const int number_;

  std::unique_ptr<CdpClient> cdp_;
  bool file_chooser_intercepted_ = false;
  bool user_has_control_ = false;

  // References: from `first_valid_ref_` to `next_ref_ - 1`, their DOM nodes.
  int next_ref_ = 1;
  int first_valid_ref_ = 1;
  std::vector<int> ref_nodes_;
  // The last screenshot's pixels per CSS pixel; 1 before any.
  double screenshot_scale_ = 1.0;

  std::optional<int> call_id_;
  Done done_;
  std::vector<std::string> notes_;
  // A navigation the call waits for, by its id; or any navigation.
  std::optional<int64_t> awaited_navigation_;
  bool awaiting_any_navigation_ = false;
  base::OnceCallback<void(content::NavigationHandle&)> on_navigation_finished_;
  base::OnceClosure on_load_stopped_;
  base::OneShotTimer timer_;
  base::ScopedClosureRunner capture_;

  base::CallbackListSubscription discard_subscription_;
  base::WeakPtrFactory<AgentTab> call_weak_factory_{this};
  base::WeakPtrFactory<AgentTab> weak_factory_{this};
};

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_AGENT_TOOLS_H_

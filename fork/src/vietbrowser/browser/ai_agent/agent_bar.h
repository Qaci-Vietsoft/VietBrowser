// The bar of an agent tab (add-ai-agent, design D9; spec "Stop always in
// view"): "Claude đang điều khiển tab này" with "Dừng", or during a
// hand-over the agent's message with "Tiếp tục" and "Dừng". It cannot be
// closed while the session lasts, and survives navigations. F6 reaches it
// with the keyboard, as Chromium's other bars.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_AGENT_BAR_H_
#define VIETBROWSER_BROWSER_AI_AGENT_AGENT_BAR_H_

#include <string>

#include "base/functional/callback.h"

namespace content {
class WebContents;
}  // namespace content

namespace vietbrowser::ai_agent {

struct AgentBarCallbacks {
  AgentBarCallbacks();
  AgentBarCallbacks(const AgentBarCallbacks&);
  AgentBarCallbacks& operator=(const AgentBarCallbacks&);
  ~AgentBarCallbacks();

  // "Dừng". Runs after the button's own task, so that the bar may go away.
  base::RepeatingClosure stop;
  // "Tiếp tục" during a hand-over.
  base::RepeatingClosure resume;
};

// Shows the bar in `tab`, replacing the agent's bar it has. An empty
// `hand_over_message` shows the usual bar.
void ShowAgentBar(content::WebContents& tab,
                  const std::u16string& hand_over_message,
                  const AgentBarCallbacks& callbacks);

// Removes the agent's bar from `tab`, when it has one.
void RemoveAgentBar(content::WebContents& tab);

// Whether `tab` shows the agent's bar, and its message, for tests.
bool HasAgentBar(content::WebContents& tab);
std::u16string AgentBarMessageForTesting(content::WebContents& tab);

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_AGENT_BAR_H_

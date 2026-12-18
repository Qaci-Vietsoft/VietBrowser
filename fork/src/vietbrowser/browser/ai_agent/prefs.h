// The AI agent's setting (add-ai-agent, design D9): "Claude điều khiển trình
// duyệt" ("Let Claude control the browser"), off by default.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_PREFS_H_
#define VIETBROWSER_BROWSER_AI_AGENT_PREFS_H_

class PrefRegistrySimple;

namespace vietbrowser::ai_agent {

inline constexpr char kAiAgentEnabledPref[] = "vietbrowser.ai_agent.enabled";

// Registered with the AI panel's preferences
// (vietbrowser/browser/ai_panel/prefs.cc, which patch 0043 registers), so
// that the agent needs no registration line of its own in Chromium.
void RegisterProfilePrefs(PrefRegistrySimple& registry);

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_PREFS_H_

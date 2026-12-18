// The navigation throttle of agent tabs (add-ai-agent, design D8), which
// Chromium calls through fork/patches/0044-ai-agent-hooks.patch. In a tab of
// an active session's group, while the agent has control, it:
// - cancels navigations to browser pages and blocked sites, at start and on
//   every redirect (spec: blocked sites, not offered where pages may be
//   private);
// - asks the site question before a site not asked yet is loaded, and
//   cancels a site the user denied (spec: permission per site);
// - holds a form that posts and loads a page until the user allows it
//   (spec: confirmation before consequences).
// The agent learns why with the next result of that tab.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_AGENT_NAVIGATION_THROTTLE_H_
#define VIETBROWSER_BROWSER_AI_AGENT_AGENT_NAVIGATION_THROTTLE_H_

namespace content {
class NavigationThrottleRegistry;
}  // namespace content

namespace vietbrowser::ai_agent {

// Adds the throttle to main frame navigations of agent tabs.
void MaybeCreateAndAddNavigationThrottle(
    content::NavigationThrottleRegistry& registry);

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_AGENT_NAVIGATION_THROTTLE_H_

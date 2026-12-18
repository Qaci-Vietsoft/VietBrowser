// Which profiles have the AI agent (add-ai-agent, spec "Off until the user
// turns it on"): its own target, so that the settings page can ask without
// linking the agent itself (ai_agent:agent needs the browser's windows and
// tabs, which unit test binaries do not link).

#ifndef VIETBROWSER_BROWSER_AI_AGENT_OFFERED_H_
#define VIETBROWSER_BROWSER_AI_AGENT_OFFERED_H_

class Profile;

namespace vietbrowser::ai_agent {

// Whether `profile` may have the agent: the feature is on and the profile is
// a regular one (not incognito, not guest).
bool IsAiAgentOfferedFor(const Profile* profile);

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_OFFERED_H_

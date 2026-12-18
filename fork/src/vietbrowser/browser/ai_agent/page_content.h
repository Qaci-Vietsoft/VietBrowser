// How the agent's tool results mark text taken from a page (add-ai-agent,
// design D4; spec ai-agent, "Page content marked as untrusted").

#ifndef VIETBROWSER_BROWSER_AI_AGENT_PAGE_CONTENT_H_
#define VIETBROWSER_BROWSER_AI_AGENT_PAGE_CONTENT_H_

#include <string>
#include <string_view>

namespace vietbrowser::ai_agent {

// Returns
//   <page-content site="vnexpress.net">
//   ...text...
//   </page-content>
// The text cannot end the block early: every "<page-content" and
// "</page-content" in it, in any case, has its "<" written as "&lt;". The
// site has its quotes and angle brackets escaped.
std::string WrapPageContent(std::string_view site, std::string_view text);

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_PAGE_CONTENT_H_

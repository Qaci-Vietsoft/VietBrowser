// The AI agent's feature switch (add-ai-agent, design D10).

#ifndef VIETBROWSER_BROWSER_AI_AGENT_FEATURES_H_
#define VIETBROWSER_BROWSER_AI_AGENT_FEATURES_H_

#include "base/feature_list.h"
#include "vietbrowser/common/buildflags.h"

namespace vietbrowser::ai_agent {

// The feature's default for the build type: on in development builds, off in
// release builds until the owner decides (owner question Q1, design D10) and
// the GN argument vietbrowser_ai_agent_in_release is set. `verify.py agent`
// reads this line and fails a release build with the argument set.
inline constexpr bool kAiAgentEnabledByDefault =
    !BUILDFLAG(VIETBROWSER_RELEASE_BUILD) ||
    BUILDFLAG(VIETBROWSER_AI_AGENT_IN_RELEASE);

// Gates everything the agent adds: the service and its local channel, the
// setting, the AI panel's agent section, and the navigation throttle. With
// the feature on, the setting itself still defaults to off.
// --disable-features=VietBrowserAiAgent is the rollback.
BASE_DECLARE_FEATURE(kVietBrowserAiAgent);

bool IsAiAgentEnabled();

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_FEATURES_H_

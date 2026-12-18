#include "vietbrowser/browser/ai_agent/prefs.h"

#include "components/prefs/pref_registry_simple.h"

namespace vietbrowser::ai_agent {

void RegisterProfilePrefs(PrefRegistrySimple& registry) {
  registry.RegisterBooleanPref(kAiAgentEnabledPref, false);
}

}  // namespace vietbrowser::ai_agent

#include "vietbrowser/browser/ai_agent/features.h"

namespace vietbrowser::ai_agent {

BASE_FEATURE(kVietBrowserAiAgent,
             kAiAgentEnabledByDefault ? base::FEATURE_ENABLED_BY_DEFAULT
                                      : base::FEATURE_DISABLED_BY_DEFAULT);

bool IsAiAgentEnabled() {
  return base::FeatureList::IsEnabled(kVietBrowserAiAgent);
}

}  // namespace vietbrowser::ai_agent

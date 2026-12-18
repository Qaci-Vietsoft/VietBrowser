#include "vietbrowser/browser/ai_agent/offered.h"

#include "chrome/browser/profiles/profile.h"
#include "vietbrowser/browser/ai_agent/features.h"

namespace vietbrowser::ai_agent {

bool IsAiAgentOfferedFor(const Profile* profile) {
  return IsAiAgentEnabled() && profile && profile->IsRegularProfile();
}

}  // namespace vietbrowser::ai_agent

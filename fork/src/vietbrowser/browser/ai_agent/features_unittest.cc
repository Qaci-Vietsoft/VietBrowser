// The AI agent's feature default for each build type (add-ai-agent, design
// D10, task 1.1). Development builds run this with the feature on; a release
// build runs the same test and expects it off.

#include "vietbrowser/browser/ai_agent/features.h"

#include "base/test/scoped_feature_list.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "vietbrowser/common/buildflags.h"

namespace vietbrowser::ai_agent {
namespace {

// covers: ai-agent/development-builds-first#release-build
TEST(AiAgentFeatureTest, DefaultFollowsTheBuildType) {
#if BUILDFLAG(VIETBROWSER_RELEASE_BUILD) && \
    !BUILDFLAG(VIETBROWSER_AI_AGENT_IN_RELEASE)
  EXPECT_FALSE(kAiAgentEnabledByDefault);
  EXPECT_EQ(kVietBrowserAiAgent.default_state,
            base::FEATURE_DISABLED_BY_DEFAULT);
#else
  EXPECT_TRUE(kAiAgentEnabledByDefault);
  EXPECT_EQ(kVietBrowserAiAgent.default_state,
            base::FEATURE_ENABLED_BY_DEFAULT);
#endif
  EXPECT_EQ(std::string_view(kVietBrowserAiAgent.name), "VietBrowserAiAgent");
}

TEST(AiAgentFeatureTest, CanBeTurnedOff) {
  base::test::ScopedFeatureList features;
  features.InitAndDisableFeature(kVietBrowserAiAgent);
  EXPECT_FALSE(IsAiAgentEnabled());
}

}  // namespace
}  // namespace vietbrowser::ai_agent

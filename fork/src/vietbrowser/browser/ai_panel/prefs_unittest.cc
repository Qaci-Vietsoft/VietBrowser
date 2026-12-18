// Unit tests for what the panel remembers (add-ai-side-panel, tasks 2.1 and
// 3.5, design D7 and D8).

#include "vietbrowser/browser/ai_panel/prefs.h"

#include <string>
#include <vector>

#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser::ai_panel {
namespace {

class AiPanelPrefsTest : public testing::Test {
 protected:
  AiPanelPrefsTest() { RegisterProfilePrefs(*prefs_.registry()); }

  TestingPrefServiceSimple prefs_;
};

TEST_F(AiPanelPrefsTest, NoProviderUntilChosen) {
  EXPECT_EQ("", GetChosenProvider(prefs_));
  SetChosenProvider(prefs_, "perplexity");
  EXPECT_EQ("perplexity", GetChosenProvider(prefs_));
}

TEST_F(AiPanelPrefsTest, ConsentPerProvider) {
  EXPECT_FALSE(HasRememberedConsent(prefs_, "claude"));
  RememberConsent(prefs_, "claude");
  RememberConsent(prefs_, "chatgpt");
  EXPECT_TRUE(HasRememberedConsent(prefs_, "claude"));
  EXPECT_FALSE(HasRememberedConsent(prefs_, "perplexity"));
  EXPECT_EQ((std::vector<std::string>{"chatgpt", "claude"}),
            ProvidersWithRememberedConsent(prefs_));
  ForgetConsent(prefs_, "claude");
  EXPECT_FALSE(HasRememberedConsent(prefs_, "claude"));
  EXPECT_EQ((std::vector<std::string>{"chatgpt"}),
            ProvidersWithRememberedConsent(prefs_));
}

}  // namespace
}  // namespace vietbrowser::ai_panel

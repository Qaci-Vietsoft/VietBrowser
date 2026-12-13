// Browser tests of the reviewed security feature list
// (add-scam-and-login-protection, task 2.3; design D6). The release check of
// the built browser itself is verify.py features, which starts it with
// --vietbrowser-dump-security-features; these tests check the same list in
// the test binary, which goes through the same feature overrides.

#include <string>
#include <string_view>

#include "base/base_switches.h"
#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/logging.h"
#include "base/strings/string_split.h"
#include "chrome/browser/navigation_predictor/search_engine_preconnector.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/omnibox/browser/aim_eligibility_service_features.h"
#include "components/search/ntp_features.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "vietbrowser/browser/services/security_features.h"

namespace vietbrowser {
namespace {

using SecurityFeatureListTest = InProcessBrowserTest;

// Whether a --enable-features or --disable-features switch of this process
// names `feature`. Entries can carry a "*" prefix, and a "<trial" or ":params"
// suffix.
bool NamedInFeatureSwitches(std::string_view feature) {
  const base::CommandLine& command_line =
      *base::CommandLine::ForCurrentProcess();
  for (const char* feature_switch :
       {switches::kEnableFeatures, switches::kDisableFeatures}) {
    const std::string value = command_line.GetSwitchValueASCII(feature_switch);
    for (std::string_view entry : base::SplitStringPiece(
             value, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      if (entry.starts_with('*')) {
        entry.remove_prefix(1);
      }
      entry = entry.substr(0, entry.find_first_of("<:"));
      if (entry == feature) {
        return true;
      }
    }
  }
  return false;
}

// covers: security-feature-parity/listed-features-hold-in-the-release-build#matching-build
// Every listed feature that this build has is in the state the list gives,
// with no command-line switch and no field trial behind it. FeatureList's
// IsFeatureOverriddenFromCommandLine cannot tell a switch from the list: it
// is true for every override without a field trial. The switches are read
// instead.
IN_PROC_BROWSER_TEST_F(SecurityFeatureListTest, ListedFeaturesHaveTheirSetting) {
  int checked = 0;
  for (const ListedSecurityFeature& listed : ListedSecurityFeatures()) {
    const std::string name = listed.feature->name;
    EXPECT_FALSE(NamedInFeatureSwitches(name)) << name;
    EXPECT_EQ(base::FeatureList::GetFieldTrial(*listed.feature), nullptr)
        << name;
    ASSERT_TRUE(listed.setting.has_value()) << name;
    EXPECT_EQ(base::FeatureList::IsEnabled(*listed.feature),
              *listed.setting == SecurityFeatureSetting::kOn)
        << name;
    ++checked;
  }
  // The generator puts every listed feature either here or among the
  // features this platform's build does not have.
  EXPECT_GT(checked, 0);
  LOG(INFO) << checked << " listed features checked, "
            << ListedSecurityFeaturesNotInThisBuild().size()
            << " not in this build";
}

// Design D6: a hand-written override cannot disagree with the list. The
// features VietBrowser overrides by hand (google_services.cc) are not in it.
IN_PROC_BROWSER_TEST_F(SecurityFeatureListTest, HandWrittenOverridesAreNotListed) {
  for (std::string_view hand_written :
       {ntp_features::kNtpOneGoogleBar.name, omnibox::kAimEnabled.name,
        features::kPreconnectToSearch.name}) {
    for (const ListedSecurityFeature& listed : ListedSecurityFeatures()) {
      EXPECT_NE(std::string_view(listed.feature->name), hand_written);
    }
  }
}

}  // namespace
}  // namespace vietbrowser

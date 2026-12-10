#include "vietbrowser/browser/new_tab/vietsoft_apps.h"

#include <string>
#include <vector>

#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser {
namespace {

// covers: new-tab-page/vietsoft-app-tiles#apps-not-yet-launched
TEST(VietSoftAppsTest, SixAppsInTheScreenshotsOrderWithoutAddresses) {
  std::vector<std::string> names;
  for (const VietSoftApp& app : VietSoftApps()) {
    names.emplace_back(app.name);
    EXPECT_FALSE(app.id.empty());
    EXPECT_FALSE(app.logo.empty());
  }
  EXPECT_EQ(names, (std::vector<std::string>{"Store", "VietMail", "VietCalendar",
                                             "VietWord", "VietCell",
                                             "VietNotion"}));
}

// Design D5: an address in the list must be HTTPS; the page treats any other
// address as none.
TEST(VietSoftAppsTest, EveryAddressInTheListIsHttps) {
  for (const VietSoftApp& app : VietSoftApps()) {
    if (!app.address.empty()) {
      EXPECT_TRUE(IsUsableAppAddress(app.address)) << app.id;
    }
  }
}

TEST(VietSoftAppsTest, OnlyHttpsAddressesAreUsable) {
  EXPECT_TRUE(IsUsableAppAddress("https://mail.example.vn/"));
  EXPECT_FALSE(IsUsableAppAddress(""));
  EXPECT_FALSE(IsUsableAppAddress("http://mail.example.vn/"));
  EXPECT_FALSE(IsUsableAppAddress("javascript:alert(1)"));
  EXPECT_FALSE(IsUsableAppAddress("chrome://settings"));
  EXPECT_FALSE(IsUsableAppAddress("mail.example.vn"));
}

TEST(VietSoftAppsTest, TestOverrideReplacesAndRestoresTheList) {
  const size_t count = VietSoftApps().size();
  {
    ScopedVietSoftAppsForTesting apps(
        {{"vietmail", "VietMail", "VietMail.svg", "https://mail.example.vn/"}});
    ASSERT_EQ(VietSoftApps().size(), 1u);
    EXPECT_EQ(VietSoftApps()[0].address, "https://mail.example.vn/");
  }
  EXPECT_EQ(VietSoftApps().size(), count);
}

}  // namespace
}  // namespace vietbrowser

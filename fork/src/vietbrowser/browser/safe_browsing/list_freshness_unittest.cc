#include "vietbrowser/browser/safe_browsing/list_freshness.h"

#include "base/time/time.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser {
namespace {

class PhishingListFreshnessTest : public testing::Test {
 protected:
  PhishingListFreshnessTest() {
    RegisterPhishingListPrefs(local_state_.registry());
  }

  void UpdatedAt(base::Time time) {
    local_state_.SetTime(kPhishingListsLastUpdatedPref, time);
  }

  TestingPrefServiceSimple local_state_;
  const base::Time now_ = base::Time::Now();
};

TEST_F(PhishingListFreshnessTest, NeverUpdated) {
  EXPECT_EQ(PhishingListsOutOfDateSince(local_state_, now_), std::nullopt);
}

TEST_F(PhishingListFreshnessTest, UpdatedAnHourAgo) {
  UpdatedAt(now_ - base::Hours(1));
  EXPECT_EQ(PhishingListsOutOfDateSince(local_state_, now_), std::nullopt);
}

TEST_F(PhishingListFreshnessTest, UpdatedExactly24HoursAgo) {
  UpdatedAt(now_ - base::Hours(24));
  EXPECT_EQ(PhishingListsOutOfDateSince(local_state_, now_), std::nullopt);
}

TEST_F(PhishingListFreshnessTest, UpdatedMoreThan24HoursAgo) {
  const base::Time last_update = now_ - base::Hours(24) - base::Minutes(1);
  UpdatedAt(last_update);
  EXPECT_EQ(PhishingListsOutOfDateSince(local_state_, now_), last_update);
}

// A clock set back after an update does not make the lists out of date.
TEST_F(PhishingListFreshnessTest, LastUpdateInTheFuture) {
  UpdatedAt(now_ + base::Hours(30));
  EXPECT_EQ(PhishingListsOutOfDateSince(local_state_, now_), std::nullopt);
}

}  // namespace
}  // namespace vietbrowser

// Tests of the duplicate finder (add-health-center, tasks 3.2 and 3.3, design
// D8), on tab strips written as lists of tabs: identical addresses, "#" part
// included, make a group; the tab that stays is the active tab of the
// window in use, then a pinned tab, then the one used most recently; pinned
// tabs and tabs in use are never closed; the browser's own pages never
// count.

#include "vietbrowser/browser/health/duplicate_tabs.h"

#include <vector>

#include "base/time/time.h"
#include "components/sessions/core/session_id.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace vietbrowser::health {
namespace {

SessionID Id(int id) {
  return SessionID::FromSerializedValue(id);
}

// A tab with `id` showing `url`, last used `minutes_ago`.
TabFacts Tab(int id, const char* url, int minutes_ago) {
  TabFacts tab;
  tab.tab_id = Id(id);
  tab.url = GURL(url);
  tab.last_active = base::TimeTicks() + base::Days(1) - base::Minutes(minutes_ago);
  return tab;
}

TabFacts Active(TabFacts tab) {
  tab.active_in_active_window = true;
  return tab;
}

TabFacts Pinned(TabFacts tab) {
  tab.pinned = true;
  return tab;
}

// covers: resource-optimization/close-duplicate-tabs#same-page-open-three-times
TEST(DuplicateTabsTest, TheSamePageThreeTimesKeepsTheActiveTab) {
  // Two windows: the first with tabs 1 and 2, the second with 3 and 4. Tab
  // 3 is the active tab of the window in use, though not the most recent.
  const std::vector<TabFacts> tabs = {
      Tab(1, "https://vnexpress.net/", 1),
      Tab(2, "https://example.vn/", 2),
      Active(Tab(3, "https://vnexpress.net/", 5)),
      Tab(4, "https://vnexpress.net/", 3),
  };
  const std::vector<DuplicateGroup> groups = FindDuplicates(tabs);
  ASSERT_EQ(groups.size(), 1u);
  EXPECT_EQ(groups[0].keep, Id(3));
  EXPECT_EQ(groups[0].close, (std::vector<SessionID>{Id(1), Id(4)}));
  EXPECT_EQ(TabsToClose(groups), 2);
}

// covers: resource-optimization/close-duplicate-tabs#different-fragments-are-not-duplicates
TEST(DuplicateTabsTest, OnlyIdenticalAddressesIncludingTheFragment) {
  const std::vector<TabFacts> tabs = {
      Tab(1, "https://mail.example.vn/#inbox", 1),
      Tab(2, "https://mail.example.vn/#sent", 2),
      // Another query, another page.
      Tab(3, "https://example.vn/search?q=a", 3),
      Tab(4, "https://example.vn/search?q=b", 4),
      // Another scheme, another page.
      Tab(5, "http://example.vn/", 5),
      Tab(6, "https://example.vn/", 6),
  };
  EXPECT_TRUE(FindDuplicates(tabs).empty());
  EXPECT_EQ(TabsToClose(FindDuplicates(tabs)), 0);

  // The same fragment twice is a duplicate; the address as the browser
  // writes it, so "https://Example.vn" is "https://example.vn/".
  const std::vector<TabFacts> same = {
      Tab(1, "https://mail.example.vn/#inbox", 1),
      Tab(2, "https://mail.example.vn/#inbox", 2),
      Tab(3, "https://Example.vn", 3),
      Tab(4, "https://example.vn/", 4),
  };
  const std::vector<DuplicateGroup> groups = FindDuplicates(same);
  ASSERT_EQ(groups.size(), 2u);
  EXPECT_EQ(groups[0].keep, Id(1));
  EXPECT_EQ(groups[0].close, std::vector<SessionID>{Id(2)});
  EXPECT_EQ(groups[1].keep, Id(3));
  EXPECT_EQ(groups[1].close, std::vector<SessionID>{Id(4)});
}

TEST(DuplicateTabsTest, APinnedTabStaysAndIsNeverClosed) {
  // No active tab in the group: the pinned tab stays, though older.
  const std::vector<TabFacts> tabs = {
      Tab(1, "https://example.vn/", 1),
      Pinned(Tab(2, "https://example.vn/", 9)),
      Tab(3, "https://example.vn/", 2),
  };
  std::vector<DuplicateGroup> groups = FindDuplicates(tabs);
  ASSERT_EQ(groups.size(), 1u);
  EXPECT_EQ(groups[0].keep, Id(2));
  EXPECT_EQ(groups[0].close, (std::vector<SessionID>{Id(1), Id(3)}));

  // The active tab stays; a pinned one is kept too.
  groups = FindDuplicates({Pinned(Tab(1, "https://example.vn/", 9)),
                           Active(Tab(2, "https://example.vn/", 1)),
                           Tab(3, "https://example.vn/", 2)});
  ASSERT_EQ(groups.size(), 1u);
  EXPECT_EQ(groups[0].keep, Id(2));
  EXPECT_EQ(groups[0].close, std::vector<SessionID>{Id(3)});

  // Only pinned tabs besides the one that stays: nothing to close.
  groups = FindDuplicates({Pinned(Tab(1, "https://example.vn/", 9)),
                           Pinned(Tab(2, "https://example.vn/", 1))});
  EXPECT_TRUE(groups.empty());
}

TEST(DuplicateTabsTest, ATabInUseStaysAndIsReported) {
  TabFacts playing = Tab(2, "https://example.vn/", 5);
  playing.in_use = true;
  std::vector<DuplicateGroup> groups =
      FindDuplicates({Active(Tab(1, "https://example.vn/", 1)), playing,
                      Tab(3, "https://example.vn/", 2)});
  ASSERT_EQ(groups.size(), 1u);
  EXPECT_EQ(groups[0].keep, Id(1));
  EXPECT_EQ(groups[0].close, std::vector<SessionID>{Id(3)});
  EXPECT_EQ(groups[0].in_use, std::vector<SessionID>{Id(2)});
  EXPECT_EQ(TabsToClose(groups), 1);
  EXPECT_EQ(TabsInUse(groups), 1);

  // Nothing to close but a tab in use: the group is reported.
  groups = FindDuplicates({Active(Tab(1, "https://example.vn/", 1)), playing});
  ASSERT_EQ(groups.size(), 1u);
  EXPECT_TRUE(groups[0].close.empty());
  EXPECT_EQ(TabsToClose(groups), 0);
  EXPECT_EQ(TabsInUse(groups), 1);
}

TEST(DuplicateTabsTest, OtherwiseTheMostRecentlyUsedStays) {
  const std::vector<DuplicateGroup> groups =
      FindDuplicates({Tab(1, "https://example.vn/", 30),
                      Tab(2, "https://example.vn/", 2),
                      Tab(3, "https://example.vn/", 10)});
  ASSERT_EQ(groups.size(), 1u);
  EXPECT_EQ(groups[0].keep, Id(2));
  EXPECT_EQ(groups[0].close, (std::vector<SessionID>{Id(1), Id(3)}));
}

TEST(DuplicateTabsTest, TheBrowsersOwnPagesNeverCount) {
  const std::vector<TabFacts> tabs = {
      Tab(1, "chrome://newtab/", 1),
      Tab(2, "chrome://newtab/", 2),
      Tab(3, "chrome://vietbrowser-health/", 3),
      Tab(4, "chrome://vietbrowser-health/", 4),
      Tab(5, "about:blank", 5),
      Tab(6, "about:blank", 6),
      Tab(7, "chrome-extension://abcdefghijklmnopabcdefghijklmnop/a.html", 7),
      Tab(8, "chrome-extension://abcdefghijklmnopabcdefghijklmnop/a.html", 8),
      Tab(9, "data:text/html,a", 9),
      Tab(10, "data:text/html,a", 10),
      Tab(11, "", 11),
      Tab(12, "", 12),
  };
  EXPECT_TRUE(FindDuplicates(tabs).empty());

  // Local files count.
  const std::vector<DuplicateGroup> files =
      FindDuplicates({Tab(1, "file:///home/user/report.pdf", 1),
                      Tab(2, "file:///home/user/report.pdf", 2)});
  ASSERT_EQ(files.size(), 1u);
  EXPECT_EQ(files[0].close, std::vector<SessionID>{Id(2)});
}

}  // namespace
}  // namespace vietbrowser::health

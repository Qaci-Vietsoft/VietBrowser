// Unit tests for the sites remembered for page summaries
// (add-ai-page-summary, task 2.2, design D8).

#include "vietbrowser/browser/ai_summary/consent_store.h"

#include "components/prefs/testing_pref_service.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace vietbrowser::ai_summary {
namespace {

using ::testing::ElementsAre;
using ::testing::IsEmpty;

class ConsentStoreTest : public testing::Test {
 protected:
  ConsentStoreTest() { RegisterProfilePrefs(*prefs_.registry()); }

  TestingPrefServiceSimple prefs_;
};

TEST_F(ConsentStoreTest, SiteKeyIsTheSchemefulSite) {
  EXPECT_EQ(
      "https://tin-tuc.test",
      ConsentStore::SiteKey(GURL("https://www.tin-tuc.test/bai-viet?id=1")));
  EXPECT_EQ("http://tin-tuc.test",
            ConsentStore::SiteKey(GURL("http://tin-tuc.test:8080/")));
  EXPECT_EQ("https://example.vn",
            ConsentStore::SiteKey(GURL("https://tin.example.vn/")));
  EXPECT_EQ("", ConsentStore::SiteKey(GURL("chrome://settings")));
  EXPECT_EQ("", ConsentStore::SiteKey(GURL("file:///tmp/a.html")));
  EXPECT_EQ("", ConsentStore::SiteKey(GURL("data:text/html,x")));
  EXPECT_EQ("", ConsentStore::SiteKey(GURL()));
}

// covers (store part): ai-page-summary/consent-per-site-naming-the-provider#remembered-for-the-site
TEST_F(ConsentStoreTest, RememberedForTheSiteAndItsSubdomains) {
  ConsentStore store(prefs_);
  EXPECT_FALSE(store.IsRemembered(GURL("https://tin-tuc.test/a")));
  store.Remember(GURL("https://tin-tuc.test/a"));
  EXPECT_TRUE(store.IsRemembered(GURL("https://tin-tuc.test/b?x=1")));
  EXPECT_TRUE(store.IsRemembered(GURL("https://the-thao.tin-tuc.test/")));
  EXPECT_FALSE(store.IsRemembered(GURL("https://khac.test/")));
  // Another scheme is another site.
  EXPECT_FALSE(store.IsRemembered(GURL("http://tin-tuc.test/a")));
  EXPECT_THAT(store.RememberedSites(), ElementsAre("https://tin-tuc.test"));
}

TEST_F(ConsentStoreTest, RememberedOnceInOrder) {
  ConsentStore store(prefs_);
  store.Remember(GURL("https://tin-tuc.test/a"));
  store.Remember(GURL("https://khac.test/"));
  store.Remember(GURL("https://www.tin-tuc.test/b"));
  store.Remember(GURL("chrome://settings"));
  EXPECT_THAT(store.RememberedSites(),
              ElementsAre("https://tin-tuc.test", "https://khac.test"));
}

// covers (store part): ai-page-summary/consent-per-site-naming-the-provider#removed-in-settings
TEST_F(ConsentStoreTest, Forget) {
  ConsentStore store(prefs_);
  store.Remember(GURL("https://tin-tuc.test/a"));
  store.Remember(GURL("https://khac.test/"));
  store.Forget("https://tin-tuc.test");
  EXPECT_FALSE(store.IsRemembered(GURL("https://tin-tuc.test/a")));
  EXPECT_TRUE(store.IsRemembered(GURL("https://khac.test/")));
  store.Forget("https://khac.test");
  store.Forget("https://never.test");
  EXPECT_THAT(store.RememberedSites(), IsEmpty());
}

TEST_F(ConsentStoreTest, KeptInThePreference) {
  ConsentStore(prefs_).Remember(GURL("https://tin-tuc.test/a"));
  // A new store, as after a restart, reads the same preference.
  EXPECT_TRUE(ConsentStore(prefs_).IsRemembered(GURL("https://tin-tuc.test/")));
  EXPECT_EQ(1u, prefs_.GetList(kAllowedSitesPref).size());
}

}  // namespace
}  // namespace vietbrowser::ai_summary

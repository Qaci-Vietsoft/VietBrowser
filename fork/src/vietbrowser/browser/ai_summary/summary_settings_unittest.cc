#include "vietbrowser/browser/ai_summary/summary_settings.h"

#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser::ai_summary {
namespace {

TEST(SummarySiteLabelTest, HttpsSiteIsItsHost) {
  EXPECT_EQ(SiteLabel("https://tin-tuc.test"), u"tin-tuc.test");
}

TEST(SummarySiteLabelTest, HttpSiteKeepsItsScheme) {
  // A site remembered over http is a different site from its https one.
  EXPECT_EQ(SiteLabel("http://tin-tuc.test"), u"http://tin-tuc.test");
}

TEST(SummarySiteLabelTest, VietnameseDomainInUnicode) {
  EXPECT_EQ(SiteLabel("https://xn--tintc-ye2b.vn"), u"tintức.vn");
}

TEST(SummarySiteLabelTest, KeyThatIsNotAnAddressShownAsItIs) {
  EXPECT_EQ(SiteLabel("not a site"), u"not a site");
}

}  // namespace
}  // namespace vietbrowser::ai_summary

#include "vietbrowser/common/addresses.h"

#include <cstring>
#include <optional>
#include <string>

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace vietbrowser::addresses {
namespace {

// The scheme both ways, keeping host, port, path, query and fragment, with
// mixed case (design D2).
TEST(AddressesTest, TypedSchemeBecomesChrome) {
  EXPECT_EQ(TypedToInternal("vietbrowser://settings"), "chrome://settings");
  EXPECT_EQ(TypedToInternal("vietbrowser://settings/privacy"),
            "chrome://settings/privacy");
  EXPECT_EQ(TypedToInternal("  VietBrowser://Extensions?id=abc#top  "),
            "chrome://Extensions?id=abc#top");
  EXPECT_EQ(TypedToInternal("VIETBROWSER://device-log/?refresh=5"),
            "chrome://device-log/?refresh=5");
  EXPECT_EQ(TypedToInternal("vietbrowser://inspect:9222/x"),
            "chrome://inspect:9222/x");
}

TEST(AddressesTest, TypedWithoutOrWithExtraSlashes) {
  EXPECT_EQ(TypedToInternal("vietbrowser:settings"), "chrome://settings");
  EXPECT_EQ(TypedToInternal("vietbrowser:/settings"), "chrome://settings");
  EXPECT_EQ(TypedToInternal("vietbrowser:///settings"), "chrome://settings");
  EXPECT_EQ(TypedToInternal("vietbrowser:"), "chrome://");
}

TEST(AddressesTest, TypedShortNames) {
  EXPECT_EQ(TypedToInternal("vietbrowser://health"),
            "chrome://vietbrowser-health");
  EXPECT_EQ(TypedToInternal("vietbrowser://Health/"),
            "chrome://vietbrowser-health/");
  EXPECT_EQ(TypedToInternal("vietbrowser:summary?x=1"),
            "chrome://vietbrowser-summary?x=1");
  // A short name is an alias in Chromium's forms too.
  EXPECT_EQ(TypedToInternal("chrome://health"), "chrome://vietbrowser-health");
  EXPECT_EQ(TypedToInternal("about:health"), "chrome://vietbrowser-health");
  // The long host is passed through as typed.
  EXPECT_EQ(TypedToInternal("vietbrowser://vietbrowser-health"),
            "chrome://vietbrowser-health");
}

// Unknown hosts pass through, so they reach Chromium's "not found" page.
TEST(AddressesTest, TypedUnknownHost) {
  EXPECT_EQ(TypedToInternal("vietbrowser://no-such-page"),
            "chrome://no-such-page");
  EXPECT_EQ(TypedToInternal("vietbrowser://healthy"), "chrome://healthy");
}

// Other text is Chromium's to fix up.
TEST(AddressesTest, OtherTypedTextIsLeft) {
  EXPECT_EQ(TypedToInternal("chrome://settings"), std::nullopt);
  EXPECT_EQ(TypedToInternal("about:blank"), std::nullopt);
  EXPECT_EQ(TypedToInternal("about:history"), std::nullopt);
  EXPECT_EQ(TypedToInternal("https://vnexpress.net/"), std::nullopt);
  EXPECT_EQ(TypedToInternal("vietbrowser"), std::nullopt);
  EXPECT_EQ(TypedToInternal("vietbrowser.vn"), std::nullopt);
  EXPECT_EQ(TypedToInternal("vietbrowser.vn:8080/a"), std::nullopt);
  EXPECT_EQ(TypedToInternal("tin tức vietbrowser: hôm nay"), std::nullopt);
  EXPECT_EQ(TypedToInternal(""), std::nullopt);
}

TEST(AddressesTest, InternalURLOfShortName) {
  EXPECT_EQ(ToInternalURL(GURL("chrome://health/")),
            GURL("chrome://vietbrowser-health/"));
  EXPECT_EQ(ToInternalURL(GURL("chrome://summary/?a=b#c")),
            GURL("chrome://vietbrowser-summary/?a=b#c"));
  EXPECT_EQ(ToInternalURL(GURL("chrome://settings/")),
            GURL("chrome://settings/"));
  EXPECT_EQ(ToInternalURL(GURL("https://health/")), GURL("https://health/"));
}

TEST(AddressesTest, ShownScheme) {
  EXPECT_EQ(ToShownText(u"chrome://settings"), u"vietbrowser://settings");
  EXPECT_EQ(ToShownText(u"chrome://settings/privacy?search=x#y"),
            u"vietbrowser://settings/privacy?search=x#y");
  EXPECT_EQ(ToShownText(u"CHROME://extensions"), u"vietbrowser://extensions");
  EXPECT_EQ(ToShownText(u"chrome://inspect:9222/x"),
            u"vietbrowser://inspect:9222/x");
  EXPECT_EQ(ToShown(GURL("chrome://settings/")), u"vietbrowser://settings/");
}

TEST(AddressesTest, ShownShortNames) {
  EXPECT_EQ(ToShownText(u"chrome://vietbrowser-health"),
            u"vietbrowser://health");
  EXPECT_EQ(ToShownText(u"chrome://vietbrowser-health/"),
            u"vietbrowser://health/");
  EXPECT_EQ(ToShownText(u"chrome://Vietbrowser-Summary/?x=1"),
            u"vietbrowser://summary/?x=1");
  // Not a short name: kept as written.
  EXPECT_EQ(ToShownText(u"chrome://vietbrowser-new-tab/"),
            u"vietbrowser://vietbrowser-new-tab/");
}

// Addresses that are not built-in pages are shown as before.
TEST(AddressesTest, OtherTextIsShownUnchanged) {
  for (const char16_t* text :
       {u"https://vnexpress.net/", u"file:///home/a.html", u"about:blank",
        u"devtools://devtools/bundled/inspector.html",
        u"view-source:chrome://settings", u"chrome:settings", u"chromexyz://a",
        u"", u"Mở chrome://settings"}) {
    EXPECT_EQ(ToShownText(text), text);
  }
  EXPECT_EQ(ToShown(GURL("https://vnexpress.net/")), u"https://vnexpress.net/");
}

TEST(AddressesTest, ShownOffsets) {
  // "chrome://settings" (17) -> "vietbrowser://settings" (22).
  const std::u16string settings = u"chrome://settings";
  EXPECT_EQ(ShownOffset(settings, 0), 0u);
  EXPECT_EQ(ShownOffset(settings, 3), 0u);    // inside "chrome://"
  EXPECT_EQ(ShownOffset(settings, 8), 0u);
  EXPECT_EQ(ShownOffset(settings, 9), 14u);   // start of the host
  EXPECT_EQ(ShownOffset(settings, 13), 18u);  // inside the host
  EXPECT_EQ(ShownOffset(settings, 17), 22u);  // the end
  EXPECT_EQ(ShownOffset(settings, std::u16string::npos), std::u16string::npos);

  // "chrome://vietbrowser-health/x" -> "vietbrowser://health/x".
  const std::u16string health = u"chrome://vietbrowser-health/x";
  EXPECT_EQ(ShownOffset(health, 9), 14u);
  EXPECT_EQ(ShownOffset(health, 20), 20u);  // inside the long host: clamped
  EXPECT_EQ(ShownOffset(health, 27), 20u);  // the end of the host
  EXPECT_EQ(ShownOffset(health, 28), 21u);  // after the "/"
  EXPECT_EQ(ToShownText(health).size(), ShownOffset(health, health.size()));

  // Unchanged text: unchanged offsets.
  EXPECT_EQ(ShownOffset(u"https://a.vn/", 8), 8u);
}

TEST(AddressesTest, OwnPages) {
  ASSERT_EQ(OwnPages().size(), 2u);
  for (const OwnPage& page : OwnPages()) {
    // Every long host keeps the prefix that keeps it clear of Chromium's.
    EXPECT_TRUE(page.host.starts_with("vietbrowser-")) << page.host;
    EXPECT_EQ(page.host.substr(strlen("vietbrowser-")), page.short_name);
  }
}

}  // namespace
}  // namespace vietbrowser::addresses

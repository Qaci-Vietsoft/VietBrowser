// Browser tests of VietBrowser's about page (chrome://settings/help).

#include <string>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/path_service.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/threading/thread_restrictions.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/grit/theme_resources.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/version_info/version_info.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_rep.h"
#include "url/gurl.h"
#include "vietbrowser/common/version.h"

namespace vietbrowser {
namespace {

// Waits for the about page to render and returns what it shows, as JSON.
// The about page sits in the shadow roots settings-ui > settings-main >
// settings-about-page.
constexpr char kReadAboutPage[] = R"JS(
(async () => {
  const page = () => {
    const ui = document.querySelector('settings-ui');
    const main = ui && ui.shadowRoot &&
        ui.shadowRoot.querySelector('settings-main');
    const about = main && main.shadowRoot &&
        main.shadowRoot.querySelector('settings-about-page');
    const root = about && about.shadowRoot;
    return root && root.querySelector('.product-title') ? root : null;
  };
  for (let i = 0; i < 400 && !page(); i++) {
    await new Promise(resolve => setTimeout(resolve, 25));
  }
  const root = page();
  if (!root) return JSON.stringify({error: 'about page did not render'});
  const logo = root.querySelector('#productLogo');
  if (!logo.complete) {
    await new Promise(resolve => logo.addEventListener('load', resolve));
  }
  const texts = Array.from(root.querySelectorAll('.secondary'))
      .map(e => e.textContent.trim().replace(/\s+/g, ' '));
  const links = Array.from(root.querySelectorAll('.info-section a'))
      .map(a => ({text: a.textContent.trim(), href: a.href}));
  return JSON.stringify({
    title: root.querySelector('.product-title').textContent.trim(),
    logoWidth: logo.naturalWidth,
    logoSrc: logo.currentSrc,
    texts: texts,
    links: links,
  });
})()
)JS";

class AboutPageTest : public InProcessBrowserTest {
 protected:
  base::DictValue ReadAboutPage() {
    EXPECT_TRUE(ui_test_utils::NavigateToURL(
        browser(), GURL("chrome://settings/help")));
    content::WebContents* contents =
        browser()->tab_strip_model()->GetActiveWebContents();
    std::string json = content::EvalJs(contents, kReadAboutPage).ExtractString();
    std::optional<base::DictValue> dict =
        base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
    EXPECT_TRUE(dict.has_value()) << json;
    return dict ? std::move(*dict) : base::DictValue();
  }

  static bool AnyTextContains(const base::DictValue& page,
                              const std::string& part) {
    for (const base::Value& text : *page.FindList("texts")) {
      if (text.GetString().find(part) != std::string::npos) {
        return true;
      }
    }
    return false;
  }
};

// covers: browser-identity/product-name-in-the-user-interface#about-page
IN_PROC_BROWSER_TEST_F(AboutPageTest, ShowsNameLogoBasedOnChromiumAndCredits) {
  base::DictValue page = ReadAboutPage();
  ASSERT_EQ(page.FindString("error"), nullptr) << *page.FindString("error");

  EXPECT_EQ(*page.FindString("title"), "VietBrowser");
  EXPECT_EQ(*page.FindInt("logoWidth"), 32) << "the logo did not load";
  EXPECT_TRUE(AnyTextContains(page, "based on Chromium"));

  // The open-source credits are linked; Chromium attribution stays.
  bool credits = false;
  bool chromium_project = false;
  for (const base::Value& link : *page.FindList("links")) {
    const std::string& href = *link.GetDict().FindString("href");
    credits |= base::StartsWith(href, "chrome://credits");
    chromium_project |= *link.GetDict().FindString("text") == "Chromium";
  }
  EXPECT_TRUE(credits) << "no link to chrome://credits on the about page";
  EXPECT_TRUE(chromium_project) << "no Chromium project link on the about page";

  // No Google Chrome naming on the page.
  for (const base::Value& text : *page.FindList("texts")) {
    EXPECT_EQ(text.GetString().find("Google Chrome"), std::string::npos)
        << text.GetString();
  }
}

// covers: browser-identity/product-name-in-the-user-interface#about-page
// The logo the about page shows (chrome://theme/current-channel-logo, which is
// IDR_PRODUCT_LOGO_32) is VietBrowser's, not Chromium's.
IN_PROC_BROWSER_TEST_F(AboutPageTest, ShowsTheVietBrowserLogo) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  base::FilePath src;
  ASSERT_TRUE(base::PathService::Get(base::DIR_SRC_TEST_DATA_ROOT, &src));
  auto decode = [&](const char* path) {
    std::string bytes;
    EXPECT_TRUE(base::ReadFileToString(src.AppendASCII(path), &bytes)) << path;
    return gfx::PNGCodec::Decode(base::as_byte_span(bytes));
  };
  SkBitmap ours = decode(
      "chrome/app/theme/default_100_percent/vietbrowser/product_logo_32.png");
  SkBitmap chromium = decode(
      "chrome/app/theme/default_100_percent/chromium/product_logo_32.png");
  const gfx::ImageSkia* shown =
      ui::ResourceBundle::GetSharedInstance().GetImageSkiaNamed(
          IDR_PRODUCT_LOGO_32);
  ASSERT_TRUE(shown);
  SkBitmap bitmap = shown->GetRepresentation(1.0f).GetBitmap();

  auto same = [](const SkBitmap& a, const SkBitmap& b) {
    if (a.width() != b.width() || a.height() != b.height()) {
      return false;
    }
    for (int y = 0; y < a.height(); ++y) {
      for (int x = 0; x < a.width(); ++x) {
        if (a.getColor(x, y) != b.getColor(x, y)) {
          return false;
        }
      }
    }
    return true;
  };
  EXPECT_TRUE(same(bitmap, ours)) << "the product logo is not VietBrowser's";
  EXPECT_FALSE(same(bitmap, chromium)) << "the product logo is Chromium's";
}

// covers: browser-identity/version-information#versions-on-the-about-page
IN_PROC_BROWSER_TEST_F(AboutPageTest, ShowsBothVersionsAndTheBuildType) {
  base::DictValue page = ReadAboutPage();
  ASSERT_EQ(page.FindString("error"), nullptr) << *page.FindString("error");

  const std::string vietbrowser_version(GetVersionNumber());
  const std::string chromium_version(version_info::GetVersionNumber());
  // Chromium's full version is major.minor.build.patch.
  EXPECT_EQ(std::count(chromium_version.begin(), chromium_version.end(), '.'),
            3);
  EXPECT_TRUE(AnyTextContains(page, "Version " + vietbrowser_version + " ("));
  EXPECT_TRUE(AnyTextContains(page, "based on Chromium " + chromium_version));
  EXPECT_TRUE(AnyTextContains(
      page, IsReleaseBuild() ? "(release)" : "development build"));
}

#if BUILDFLAG(IS_LINUX)
// covers: platform-support/linux-development-builds#linux-build-identifies-itself
IN_PROC_BROWSER_TEST_F(AboutPageTest, LinuxBuildSaysItIsNotForGeneralUse) {
  ASSERT_FALSE(IsReleaseBuild()) << "Linux builds are never releases";
  base::DictValue page = ReadAboutPage();
  ASSERT_EQ(page.FindString("error"), nullptr) << *page.FindString("error");
  EXPECT_TRUE(AnyTextContains(
      page, "(Linux development build, not for general use)"));
}
#endif  // BUILDFLAG(IS_LINUX)

}  // namespace
}  // namespace vietbrowser

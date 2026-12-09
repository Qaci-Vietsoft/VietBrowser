// Interface languages: Vietnamese and English only (task 4.1).
//
// VietBrowser builds only the en-US and vi locale packs (patch 0017 and
// vietbrowser_ui_locales in vietbrowser/build/args.gni). The list of
// interface languages that settings offers comes from the same build list
// (l10n_util::IsUserFacingUILocale, used by languageSettingsPrivate), so it
// holds only these two. verify.py catalogs checks the build's locale packs
// and that the Vietnamese one is complete.

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/environment.h"
#include "chrome/browser/browser_process.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "content/public/test/browser_test.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/strings/grit/ui_strings.h"

namespace vietbrowser {
namespace {

using UiLanguagesTest = InProcessBrowserTest;

// covers: localization/supported-ui-languages#language-list-in-settings
// Every interface language offered is Vietnamese or English. Chromium also
// offers English's regional forms (en-GB, en-AU, ...): they resolve to the
// English pack, so they show the same English interface.
IN_PROC_BROWSER_TEST_F(UiLanguagesTest, OnlyVietnameseAndEnglishAreOffered) {
  const std::vector<std::string>& offered =
      l10n_util::GetUserFacingUILocaleList();
  EXPECT_THAT(offered, testing::IsSupersetOf({"en-US", "vi"}));
  for (const std::string& locale : offered) {
    EXPECT_TRUE(locale == "vi" || locale == "en" || locale.starts_with("en-"))
        << locale << " is offered";
    EXPECT_THAT(l10n_util::CheckAndResolveLocale(locale),
                testing::AnyOf(std::optional<std::string>("vi"),
                               std::optional<std::string>("en-US")))
        << locale;
  }
  EXPECT_FALSE(l10n_util::IsUserFacingUILocale("fr"));
}

// On Linux, Chromium takes the interface language from the environment
// (LANGUAGE, LC_ALL, LC_MESSAGES, LANG, read through GLib); the --lang switch
// has no effect there. Each test sets LANGUAGE before the browser starts.
class UiLanguageFromEnvironmentTest : public InProcessBrowserTest {
 public:
  explicit UiLanguageFromEnvironmentTest(const char* language) {
    environment_->SetVar("LANGUAGE", language);
  }
  ~UiLanguageFromEnvironmentTest() override {
    environment_->UnSetVar("LANGUAGE");
  }

 private:
  std::unique_ptr<base::Environment> environment_ = base::Environment::Create();
};

// The interface comes up in Vietnamese when Vietnamese is asked for.
class VietnameseUiTest : public UiLanguageFromEnvironmentTest {
 public:
  VietnameseUiTest() : UiLanguageFromEnvironmentTest("vi") {}
};

IN_PROC_BROWSER_TEST_F(VietnameseUiTest, InterfaceIsVietnamese) {
  EXPECT_EQ(g_browser_process->GetApplicationLocale(), "vi");
  // Chromium's Vietnamese catalog writes the older tone placement.
  EXPECT_EQ(l10n_util::GetStringUTF16(IDS_APP_CANCEL), u"Hu\u1ef7");
  // The pack is on disk (CheckAndResolveLocale looks for it by default).
  EXPECT_EQ(l10n_util::CheckAndResolveLocale("vi"), "vi");
}

// A language VietBrowser does not ship falls back to English: there is no
// French pack, so the French interface Chromium would show is not available.
// VietnameseUiTest shows that the same environment variable does change the
// interface language when the pack exists.
class FrenchUiTest : public UiLanguageFromEnvironmentTest {
 public:
  FrenchUiTest() : UiLanguageFromEnvironmentTest("fr") {}
};

IN_PROC_BROWSER_TEST_F(FrenchUiTest, FallsBackToEnglish) {
  EXPECT_EQ(g_browser_process->GetApplicationLocale(), "en-US");
  EXPECT_EQ(l10n_util::GetStringUTF16(IDS_APP_CANCEL), u"Cancel");
  EXPECT_EQ(l10n_util::CheckAndResolveLocale("fr"), std::nullopt);
}

}  // namespace
}  // namespace vietbrowser

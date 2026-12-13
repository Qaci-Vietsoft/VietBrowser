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

#include "chrome/browser/browser_process.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "content/public/test/browser_test.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/strings/grit/ui_strings.h"
#include "vietbrowser/test/system_ui_languages.h"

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

// With no interface language chosen in settings, Chromium takes it from the
// system's languages: on Linux the environment (LANGUAGE, LC_ALL,
// LC_MESSAGES, LANG, read through GLib), on Windows the preferred UI
// languages. Each test sets them before the browser starts
// (system_ui_languages.h).
class UiLanguageFromSystemTest : public InProcessBrowserTest {
 public:
  explicit UiLanguageFromSystemTest(const char* language)
      : system_languages_(language) {}

 private:
  ScopedSystemUiLanguages system_languages_;
};

// The interface comes up in Vietnamese when Vietnamese is asked for.
class VietnameseUiTest : public UiLanguageFromSystemTest {
 public:
  VietnameseUiTest() : UiLanguageFromSystemTest("vi") {}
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
// VietnameseUiTest shows that the same setting does change the interface
// language when the pack exists.
class FrenchUiTest : public UiLanguageFromSystemTest {
 public:
  FrenchUiTest() : UiLanguageFromSystemTest("fr") {}
};

IN_PROC_BROWSER_TEST_F(FrenchUiTest, FallsBackToEnglish) {
  EXPECT_EQ(g_browser_process->GetApplicationLocale(), "en-US");
  EXPECT_EQ(l10n_util::GetStringUTF16(IDS_APP_CANCEL), u"Cancel");
  EXPECT_EQ(l10n_util::CheckAndResolveLocale("fr"), std::nullopt);
}

// First-run language from the operating system (task 4.2). On Linux the
// operating system's preferred languages are the LANGUAGE list; on Windows
// they are the preferred UI languages, which the test sets through the
// thread's list (first in the list Chromium reads, before the user's display
// language). With only the vi and en-US packs shipped, Chromium's own choice
// (the first language in the list that has a pack, otherwise en-US) is the
// spec's rule: Vietnamese if listed before English, English otherwise. No
// hook is needed. Each test starts a fresh profile, as on a first run.
struct FirstRunCase {
  const char* language;  // the system's preferred languages, LANGUAGE form
  const char* expected;  // interface language
};

class FirstRunLanguageTest : public InProcessBrowserTest,
                             public testing::WithParamInterface<FirstRunCase> {
 public:
  FirstRunLanguageTest() : system_languages_(GetParam().language) {}

 private:
  ScopedSystemUiLanguages system_languages_;
};

// covers: localization/first-run-language-from-the-operating-system#vietnamese-windows (Linux and Windows forms: Vietnamese system language)
// covers: localization/first-run-language-from-the-operating-system#macos-with-vietnamese-after-french (Linux and Windows forms: French, Vietnamese, English)
// covers: localization/first-run-language-from-the-operating-system#unsupported-operating-system-language (Linux and Windows forms)
IN_PROC_BROWSER_TEST_P(FirstRunLanguageTest, InterfaceLanguage) {
  EXPECT_EQ(g_browser_process->GetApplicationLocale(), GetParam().expected)
      << "system languages " << GetParam().language;
}

INSTANTIATE_TEST_SUITE_P(
    ,
    FirstRunLanguageTest,
    testing::Values(FirstRunCase{"vi", "vi"},
                    FirstRunCase{"vi_VN", "vi"},
                    FirstRunCase{"fr:vi:en", "vi"},
                    FirstRunCase{"en:vi", "en-US"},
                    FirstRunCase{"en_GB:vi", "en-US"},
                    FirstRunCase{"de:fr", "en-US"},
                    FirstRunCase{"de:fr:vi", "vi"}));

}  // namespace
}  // namespace vietbrowser

// Content languages follow the interface language (task 4.4).
//
// Until the user changes the list, websites are asked for the interface
// language first and the other supported language second (Accept-Language).
// The header is captured by a local test server.

#include <memory>
#include <string>
#include <vector>

#include "base/environment.h"
#include "base/strings/string_split.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/language/core/browser/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "vietbrowser/browser/l10n/content_languages.h"

namespace vietbrowser {
namespace {

// The languages in an Accept-Language header, in order, without weights.
std::vector<std::string> Languages(const std::string& header) {
  std::vector<std::string> languages;
  for (const std::string& item : base::SplitString(
           header, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    languages.push_back(item.substr(0, item.find(';')));
  }
  return languages;
}

class ContentLanguagesTest : public InProcessBrowserTest,
                             public testing::WithParamInterface<const char*> {
 public:
  ContentLanguagesTest() { environment_->SetVar("LANGUAGE", GetParam()); }
  ~ContentLanguagesTest() override { environment_->UnSetVar("LANGUAGE"); }

  void SetUpOnMainThread() override {
    ASSERT_TRUE(embedded_test_server()->Start());
  }

 protected:
  // The Accept-Language header of a page request, as the server saw it.
  std::string RequestedLanguages() {
    EXPECT_TRUE(ui_test_utils::NavigateToURL(
        browser(), embedded_test_server()->GetURL("/echoheader?Accept-Language")));
    return content::EvalJs(
               browser()->tab_strip_model()->GetActiveWebContents(),
               "document.body.innerText")
        .ExtractString();
  }

  PrefService* prefs() { return browser()->GetProfile()->GetPrefs(); }

 private:
  std::unique_ptr<base::Environment> environment_ = base::Environment::Create();
};

// covers: localization/content-language-preference#vietnamese-preference
IN_PROC_BROWSER_TEST_P(ContentLanguagesTest, InterfaceLanguageFirst) {
  const std::string header = RequestedLanguages();
  if (std::string(GetParam()) == "vi") {
    EXPECT_THAT(Languages(header),
                testing::ElementsAre("vi-VN", "vi", "en-US", "en"))
        << header;
  } else {
    EXPECT_THAT(Languages(header),
                testing::ElementsAre("en-US", "en", "vi-VN", "vi"))
        << header;
  }
  EXPECT_TRUE(prefs()->FindPreference(language::prefs::kAcceptLanguages)
                  ->IsDefaultValue());
}

// The user can change the list; the header follows it.
IN_PROC_BROWSER_TEST_P(ContentLanguagesTest, UserListIsUsed) {
  prefs()->SetString(language::prefs::kAcceptLanguages, "fr-FR,fr");
  EXPECT_THAT(Languages(RequestedLanguages()),
              testing::ElementsAre("fr-FR", "fr"));
}

INSTANTIATE_TEST_SUITE_P(, ContentLanguagesTest, testing::Values("vi", "en"));

}  // namespace
}  // namespace vietbrowser

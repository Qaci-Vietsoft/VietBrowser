// Changing the interface language in settings, with a relaunch that restores
// the windows and tabs (task 4.3).
//
// On Linux, Chromium takes the interface language only from the environment
// (LANGUAGE, LC_ALL, LC_MESSAGES, LANG): it ignores the language preference
// (intl.app_locale), and settings offers "Display in this language" and its
// Relaunch button only on Windows. Patch 0029 lets the preference win over
// the environment on Linux, and shows those settings controls there. The
// Relaunch button is Chromium's restart, which restores the last session.
// The system's languages come from ScopedSystemUiLanguages: LANGUAGE on
// Linux, the thread's preferred UI languages on Windows.

#include <memory>
#include <string>
#include <vector>

#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/test/run_until.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/first_run/scoped_relaunch_chrome_browser_override.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/pref_names.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/language/core/browser/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/test_launcher.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/strings/grit/ui_strings.h"
#include "url/gurl.h"
#include "vietbrowser/test/system_ui_languages.h"

namespace vietbrowser {
namespace {

using testing::ElementsAre;
using testing::HasSubstr;
using testing::UnorderedElementsAre;

// Finds an element by CSS selector anywhere in the page, inside shadow roots
// too, waiting up to 10 s for it to be shown.
constexpr char kHelpers[] = R"(
  function deepFind(root, selector) {
    const found = root.querySelector(selector);
    if (found) {
      return found;
    }
    for (const element of root.querySelectorAll('*')) {
      if (element.shadowRoot) {
        const inner = deepFind(element.shadowRoot, selector);
        if (inner) {
          return inner;
        }
      }
    }
    return null;
  }
  async function waitFor(selector) {
    const deadline = performance.now() + 10000;
    while (performance.now() < deadline) {
      const element = deepFind(document, selector);
      if (element && element.checkVisibility()) {
        return element;
      }
      await new Promise(resolve => setTimeout(resolve, 50));
    }
    return null;
  }
)";

// In settings > Languages: opens English's menu, ticks "Display VietBrowser in
// this language", and returns the item's label and the Relaunch button's
// text, as the user sees them.
constexpr char kChooseEnglish[] = R"(
  (async () => {
    const more = await waitFor('[id^="more-en"]');
    if (!more) {
      return 'no English entry in the language list';
    }
    more.click();
    const item = await waitFor('#uiLanguageItem');
    if (!item) {
      return 'no "display in this language" item in English\'s menu';
    }
    const label = item.innerText.trim();
    item.click();
    const relaunch = await waitFor('#restartButton');
    if (!relaunch) {
      return 'no relaunch button after choosing English: ' + label;
    }
    return label + ' | ' + relaunch.innerText.trim();
  })()
)";

// A tab, for comparing tabs across the relaunch: the path of a test-server
// page (its port changes between runs), the whole address otherwise.
std::string TabName(content::WebContents* contents) {
  const content::NavigationEntry* entry =
      contents->GetController().GetLastCommittedEntry();
  const GURL url = entry ? entry->GetURL() : contents->GetVisibleURL();
  return url.SchemeIsHTTPOrHTTPS() ? std::string(url.path()) : url.spec();
}

std::vector<std::vector<std::string>> WindowsAndTabs() {
  std::vector<std::vector<std::string>> windows;
  for (BrowserWindowInterface* window : GetAllBrowserWindowInterfaces()) {
    std::vector<std::string> tabs;
    TabStripModel* tab_strip = window->GetTabStripModel();
    for (int i = 0; i < tab_strip->count(); ++i) {
      tabs.push_back(TabName(tab_strip->GetWebContentsAt(i)));
    }
    windows.push_back(std::move(tabs));
  }
  return windows;
}

// The interface starts in Vietnamese: the system's languages ask for it
// (system_ui_languages.h), and they stay the same across the relaunch.
class ChangeInterfaceLanguageTest : public InProcessBrowserTest {
 public:
  ChangeInterfaceLanguageTest() : system_languages_("vi") {
    // The browser opens what the startup settings and the restart say, with
    // no page added by the test harness.
    set_open_about_blank_on_browser_launch(false);
  }

  void SetUpInProcessBrowserTestFixture() override {
    InProcessBrowserTest::SetUpInProcessBrowserTestFixture();
    if (content::IsPreTest()) {
      // The relaunch happens at the end of shutdown. The test launcher fails
      // any test that relaunches; this one records it instead, and the
      // second part of the test plays the relaunched browser.
      relaunch_override_ =
          std::make_unique<upgrade_util::ScopedRelaunchChromeBrowserOverride>(
              base::BindRepeating(
                  [](bool* relaunched, const base::CommandLine&) {
                    *relaunched = true;
                    return true;
                  },
                  &relaunched_));
    }
  }

  void TearDownInProcessBrowserTestFixture() override {
    if (content::IsPreTest()) {
      EXPECT_TRUE(relaunched_) << "the browser did not relaunch";
    }
    relaunch_override_.reset();
    InProcessBrowserTest::TearDownInProcessBrowserTestFixture();
  }

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    ASSERT_TRUE(embedded_test_server()->Start());
  }

 private:
  ScopedSystemUiLanguages system_languages_;
  std::unique_ptr<upgrade_util::ScopedRelaunchChromeBrowserOverride>
      relaunch_override_;
  bool relaunched_ = false;
};

// covers: localization/changing-the-interface-language#switch-to-english (Linux, Windows)
// Before the relaunch: Vietnamese interface, two windows; the user chooses
// English in settings and accepts the relaunch.
IN_PROC_BROWSER_TEST_F(ChangeInterfaceLanguageTest, PRE_SwitchToEnglish) {
  ASSERT_EQ(g_browser_process->GetApplicationLocale(), "vi");
  PrefService* local_state = g_browser_process->local_state();
  ASSERT_EQ(local_state->GetString(language::prefs::kApplicationLocale), "");

  // Window 1: two pages, then settings. Window 2: one page.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/title1.html")));
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), embedded_test_server()->GetURL("/title2.html"),
      WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  BrowserWindowInterface* second = CreateBrowser(browser()->GetProfile());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      second, embedded_test_server()->GetURL("/title3.html")));
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://settings/languages"),
      WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_THAT(WindowsAndTabs(),
              UnorderedElementsAre(
                  ElementsAre("/title1.html", "/title2.html",
                              "chrome://settings/languages"),
                  ElementsAre("/title3.html")));

  content::WebContents* settings =
      browser()->tab_strip_model()->GetActiveWebContents();
  const std::string seen =
      content::EvalJs(settings, std::string(kHelpers) + kChooseEnglish)
          .ExtractString();
  LOG(INFO) << "English's menu item and the relaunch button: " << seen;
  // Chromium's Vietnamese catalog, rebranded: "Hiển thị VietBrowser bằng
  // ngôn ngữ này" and "Chạy lại".
  EXPECT_THAT(seen, HasSubstr("VietBrowser"));
  EXPECT_THAT(seen, HasSubstr("|"));
  EXPECT_THAT(local_state->GetString(language::prefs::kApplicationLocale),
              testing::StartsWith("en"));
  // The interface stays Vietnamese until the relaunch.
  EXPECT_EQ(g_browser_process->GetApplicationLocale(), "vi");

  content::ExecuteScriptAsync(
      settings,
      std::string(kHelpers) + "deepFind(document, '#restartButton').click();");
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return local_state->GetBoolean(prefs::kWasRestarted); }));
  ASSERT_TRUE(base::test::RunUntil(
      [] { return GetAllBrowserWindowInterfaces().empty(); }));
}

// After the relaunch: English, with the same windows and tabs. The system
// still asks for "vi", so the setting is what changed the language.
IN_PROC_BROWSER_TEST_F(ChangeInterfaceLanguageTest, SwitchToEnglish) {
  EXPECT_EQ(g_browser_process->GetApplicationLocale(), "en-US");
  EXPECT_EQ(l10n_util::GetStringUTF16(IDS_APP_CANCEL), u"Cancel");

  EXPECT_THAT(WindowsAndTabs(),
              UnorderedElementsAre(
                  ElementsAre("/title1.html", "/title2.html",
                              "chrome://settings/languages"),
                  ElementsAre("/title3.html")));

  // The restored settings page is in English and names English as the
  // interface language.
  for (BrowserWindowInterface* window : GetAllBrowserWindowInterfaces()) {
    TabStripModel* tab_strip = window->GetTabStripModel();
    for (int i = 0; i < tab_strip->count(); ++i) {
      if (TabName(tab_strip->GetWebContentsAt(i)) !=
          "chrome://settings/languages") {
        continue;
      }
      tab_strip->ActivateTabAt(i);
      content::WebContents* settings = tab_strip->GetWebContentsAt(i);
      // A restored tab loads when it is first shown.
      settings->GetController().LoadIfNecessary();
      ASSERT_TRUE(base::test::RunUntil([settings] {
        return settings->GetPrimaryMainFrame()->IsRenderFrameLive() &&
               !settings->IsLoading();
      }));
      const std::string explained =
          content::EvalJs(settings,
                          std::string(kHelpers) +
                              "(async () => ((await waitFor("
                              "'.explain-selected')) || {}).innerText || '')()")
              .ExtractString();
      LOG(INFO) << "settings after the relaunch: " << explained;
      EXPECT_THAT(explained,
                  HasSubstr("This language is used to display menus"));
      EXPECT_THAT(explained, HasSubstr("VietBrowser"));
    }
  }
}

}  // namespace
}  // namespace vietbrowser

// Copyright 2026 VietSoft. All rights reserved.
//
// "Delete all from this site" on the history page (add-history-site-deletion,
// design D5): the menu item, the dialog, the removal of every visit to a
// site, what the address bar and history search find afterwards, and the
// refusals. Data is synthetic: made-up .test sites and titles.
//
// The history page shows its list only while the page is visible. Under the
// headless platform a tab is never shown to its page, so the tests that use
// the list are skipped there, never passed, and run under X11 (Xvfb). The
// tests that only send the page's request run in both.

#include <string>
#include <vector>

#include "base/json/string_escape.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/test/bind.h"
#include "base/test/run_until.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/autocomplete/chrome_autocomplete_scheme_classifier.h"
#include "chrome/browser/autocomplete/shortcuts_backend_factory.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_types.h"
#include "components/history/core/common/pref_names.h"
#include "components/omnibox/browser/autocomplete_controller.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_match_type.h"
#include "components/omnibox/browser/autocomplete_result.h"
#include "components/omnibox/browser/shortcuts_backend.h"
#include "components/policy/core/browser/browser_policy_connector.h"
#include "components/policy/core/common/mock_configuration_policy_provider.h"
#include "components/policy/core/common/policy_map.h"
#include "components/policy/core/common/policy_types.h"
#include "components/policy/policy_constants.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/metrics_proto/omnibox_event.pb.h"
#include "url/gurl.h"
#include "vietbrowser/test/system_ui_languages.h"

#if BUILDFLAG(IS_OZONE)
#include "ui/ozone/public/ozone_platform.h"
#endif

namespace vietbrowser {
namespace {

#if BUILDFLAG(IS_OZONE)
#define SKIP_UNDER_HEADLESS()                                               \
  if (ui::OzonePlatform::GetPlatformNameForTest() == "headless") {          \
    GTEST_SKIP() << "needs a window system: run under X11 (the headless "   \
                    "platform does not show the history page's list)";      \
  }
#else
// Windows and macOS have no headless platform: these tests run in the
// signed-in desktop session there.
#define SKIP_UNDER_HEADLESS() \
  do {                       \
  } while (false)
#endif  // BUILDFLAG(IS_OZONE)

constexpr char kSite[] = "nhieu-trang.test";
constexpr int kSiteVisits = 200;

// Helpers for the history page, put before each script's own steps:
//   wait(test, what)        resolves with test()'s first truthy value.
//   items()                 the list's rendered entries.
//   openMenu(url)           opens an entry's menu; resolves with the
//                           "Delete all from this site" item.
//   chooseRemoveSite(url)   chooses it; resolves with the open dialog.
//   text(element)           its visible text, spaces collapsed.
//   announced               what the page sent to screen readers.
constexpr char kPageHelpers[] = R"(
  const wait = async (test, what) => {
    for (let i = 0; i < 600; i++) {
      const value = test();
      if (value) return value;
      await new Promise(r => setTimeout(r, 50));
    }
    throw new Error('timed out waiting for ' + what);
  };
  const app = await wait(() => document.querySelector('history-app'), 'app');
  const list = await wait(
      () => app.shadowRoot.querySelector('history-list'), 'the list');
  const items = () => Array.from(
      list.shadowRoot.querySelectorAll('history-item')).filter(i => i.item);
  const hostOf = (item) => new URL(item.item.url).hostname;
  const openMenu = async (url) => {
    const item = await wait(() => items().find(i => i.item.url === url), url);
    item.shadowRoot.querySelector('#menuButton').click();
    await wait(() => {
      const menu = list.shadowRoot.querySelector('cr-action-menu');
      return menu && menu.open;
    }, 'the menu');
    await list.updateComplete;
    return list.shadowRoot.querySelector('#menuRemoveSiteButton');
  };
  const removeSiteDialog = () => {
    const confirm = list.shadowRoot.querySelector('#removeSiteConfirm');
    return confirm && confirm.closest('cr-dialog');
  };
  const chooseRemoveSite = async (url) => {
    const button = await openMenu(url);
    if (!button || button.hidden) {
      throw new Error('"Delete all from this site" is not shown for ' + url);
    }
    button.click();
    return await wait(() => {
      const dialog = removeSiteDialog();
      return dialog && dialog.open && dialog;
    }, 'the dialog');
  };
  const text = (element) => element.textContent.trim().replace(/\s+/g, ' ');
  const announced = [];
  document.body.addEventListener('cr-a11y-announcer-messages-sent',
      e => announced.push(...e.detail.messages));
)";

// The page's own request, as the dialog sends it, with `domain`.
std::string SendRequestScript(const std::string& domain) {
  return base::StringPrintf(R"(
    (async () => {
      const {sendWithPromise} = await import('chrome://resources/js/cr.js');
      return await sendWithPromise('vietbrowserRemoveSiteHistory', %s);
    })())",
                            base::GetQuotedJSONString(domain).c_str());
}

class HistorySiteDeletionTest : public InProcessBrowserTest {
 public:
  explicit HistorySiteDeletionTest(const char* language = "en_US")
      : system_languages_(language) {}

 protected:
  Profile* profile() { return browser()->GetProfile(); }
  content::WebContents* contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }
  history::HistoryService* history() {
    return HistoryServiceFactory::GetForProfile(
        profile(), ServiceAccessType::EXPLICIT_ACCESS);
  }

  // A visit to `url`, `minutes_ago`, with `title`.
  void AddVisit(const GURL& url, int minutes_ago, const std::u16string& title) {
    history()->AddPage(url, base::Time::Now() - base::Minutes(minutes_ago),
                       history::SOURCE_BROWSED);
    history()->SetPageTitle(url, title);
  }

  // 200 visits to 200 pages of kSite, titled "Trang số 0" to "Trang số 199".
  void AddSiteVisits() {
    for (int i = 0; i < kSiteVisits; ++i) {
      AddVisit(GURL(base::StringPrintf("https://%s/trang-%d", kSite, i)), i + 1,
               base::UTF8ToUTF16(base::StringPrintf("Trang số %d", i)));
    }
  }

  // The URLs that history search finds for `text` (all of history if empty).
  std::vector<GURL> SearchHistory(const std::u16string& text) {
    std::vector<GURL> urls;
    base::RunLoop loop;
    base::CancelableTaskTracker tracker;
    history()->QueryHistory(
        text, history::QueryOptions(),
        base::BindLambdaForTesting([&](history::QueryResults results) {
          for (const history::URLResult& result : results) {
            urls.push_back(result.url());
          }
          loop.Quit();
        }),
        &tracker);
    loop.Run();
    return urls;
  }

  // How many pages of `domain` and its subdomains history holds.
  int PagesOf(const std::string& domain) {
    base::RunLoop flushed;
    history()->FlushForTest(flushed.QuitClosure());
    flushed.Run();
    int pages = 0;
    for (const GURL& url : SearchHistory(u"")) {
      if (url.DomainIs(domain)) {
        ++pages;
      }
    }
    return pages;
  }

  // The destinations the address bar suggests for `text`.
  std::vector<GURL> Suggestions(const std::u16string& text) {
    AutocompleteController* controller =
        BrowserView::GetBrowserViewForBrowser(browser())
            ->GetLocationBarView()
            ->GetOmniboxController()
            ->autocomplete_controller();
    AutocompleteInput input(text, metrics::OmniboxEventProto::OTHER,
                            ChromeAutocompleteSchemeClassifier(profile()));
    controller->Start(input);
    ui_test_utils::WaitForAutocompleteDone(browser());
    std::vector<GURL> urls;
    for (const AutocompleteMatch& match : controller->result()) {
      urls.push_back(match.destination_url);
    }
    controller->Stop(AutocompleteStopReason::kClobbered);
    return urls;
  }

  bool SuggestsPageOf(const std::u16string& text, const std::string& domain) {
    for (const GURL& url : Suggestions(text)) {
      if (url.DomainIs(domain)) {
        return true;
      }
    }
    return false;
  }

  // How many learned shortcuts lead to a page of `domain`.
  int ShortcutsTo(ShortcutsBackend& shortcuts, const std::string& domain) {
    int found = 0;
    for (const auto& [text, shortcut] : shortcuts.shortcuts_map()) {
      if (shortcut.match_core.destination_url.DomainIs(domain)) {
        ++found;
      }
    }
    return found;
  }

  void OpenHistoryPage() {
    ASSERT_TRUE(
        ui_test_utils::NavigateToURL(browser(), GURL("chrome://history/")));
  }

  // Runs `steps` on the history page after kPageHelpers; returns their
  // result.
  content::EvalJsResult RunOnPage(const std::string& steps) {
    return content::EvalJs(
        contents(), base::StrCat({"(async () => {", kPageHelpers, steps,
                                  "})()"}));
  }

 private:
  ScopedSystemUiLanguages system_languages_;
};

// covers: history-site-deletion/remove-all-visits-to-a-site-from-the-history-page#more-visits-than-the-page-has-loaded
// covers: history-site-deletion/removed-pages-are-no-longer-suggested-or-found#address-bar-after-removal
// covers: history-site-deletion/removed-pages-are-no-longer-suggested-or-found#history-search-after-removal
// covers: history-site-deletion/removed-pages-are-no-longer-suggested-or-found#the-list-updates
// covers: history-site-deletion/removed-pages-are-no-longer-suggested-or-found#cookies-kept
IN_PROC_BROWSER_TEST_F(HistorySiteDeletionTest,
                       RemoveAllFromSiteWithMoreVisitsThanLoaded) {
  SKIP_UNDER_HEADLESS();
  ui_test_utils::WaitForHistoryToLoad(history());
  AddSiteVisits();
  AddVisit(GURL("https://khac.test/"), 300, u"Trang khác");
  ASSERT_EQ(kSiteVisits, PagesOf(kSite));
  ASSERT_EQ(1, PagesOf("khac.test"));
  ASSERT_EQ(static_cast<size_t>(kSiteVisits),
            SearchHistory(u"Trang số").size());

  // The site set a cookie, and the address bar learned a shortcut to it.
  const GURL site_root(base::StrCat({"https://", kSite, "/"}));
  ASSERT_TRUE(content::SetCookie(profile(), site_root, "giu-lai=1"));
  scoped_refptr<ShortcutsBackend> shortcuts =
      ShortcutsBackendFactory::GetForProfile(profile());
  ASSERT_TRUE(shortcuts);
  ASSERT_TRUE(base::test::RunUntil([&] { return shortcuts->initialized(); }));
  AutocompleteMatch learned(/*provider=*/nullptr, /*relevance=*/1000,
                            /*deletable=*/true,
                            omnibox::AutocompleteMatchType::kHistoryUrl);
  learned.destination_url =
      GURL(base::StrCat({"https://", kSite, "/trang-7"}));
  learned.contents = base::UTF8ToUTF16(learned.destination_url.spec());
  learned.contents_class = {{0, ACMatchClassification::URL}};
  learned.description = u"Trang số 7";
  learned.description_class = {{0, ACMatchClassification::NONE}};
  shortcuts->AddOrUpdateShortcut(u"nhieu-trang", learned);
  ASSERT_EQ(1, ShortcutsTo(*shortcuts, kSite));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return SuggestsPageOf(u"nhieu-trang", kSite); }));

  OpenHistoryPage();
  const std::string result =
      RunOnPage(base::StringPrintf(R"(
    await chooseRemoveSite('https://%s/trang-0');
    const loaded = list.historyData_.length;
    const title = text(list.shadowRoot.querySelector('#removeSiteTitle'));
    const body = text(list.shadowRoot.querySelector('#removeSiteBody'));
    window.vietbrowserNotReloaded = true;
    list.shadowRoot.querySelector('#removeSiteConfirm').click();
    await wait(() => announced.length > 0, 'the announcement');
    await wait(() => !list.pendingDelete && items().length > 0 &&
        !items().some(i => hostOf(i).endsWith('%s')), 'the list to update');
    return JSON.stringify({
      loaded, title, body, announced,
      reloaded: !window.vietbrowserNotReloaded,
      hosts: [...new Set(items().map(hostOf))],
    });
  )",
                                   kSite, kSite))
          .ExtractString();
  LOG(INFO) << "history page: " << result;
  EXPECT_EQ(
      R"({"loaded":150,)"
      R"("title":"Delete all of the history of nhieu-trang.test?",)"
      R"("body":"Every page of nhieu-trang.test and its subdomains will be )"
      R"(deleted from history on this device.",)"
      R"("announced":["History of nhieu-trang.test deleted"],)"
      R"("reloaded":false,"hosts":["khac.test"]})",
      result);

  // Every visit gone, not only the 150 the page had loaded; the other site
  // kept.
  EXPECT_EQ(0, PagesOf(kSite));
  EXPECT_EQ(1, PagesOf("khac.test"));
  // History search, the address bar and its learned shortcuts.
  EXPECT_TRUE(SearchHistory(u"Trang số").empty());
  EXPECT_FALSE(SuggestsPageOf(u"nhieu-trang", kSite));
  EXPECT_EQ(0, ShortcutsTo(*shortcuts, kSite));
  // Other data of the site stays.
  EXPECT_EQ("giu-lai=1", content::GetCookies(profile(), site_root));
}

// covers: history-site-deletion/remove-all-visits-to-a-site-from-the-history-page#subdomains-included
// covers: history-site-deletion/remove-all-visits-to-a-site-from-the-history-page#other-sites-untouched
IN_PROC_BROWSER_TEST_F(HistorySiteDeletionTest,
                       SubdomainsIncludedOtherSitesUntouched) {
  SKIP_UNDER_HEADLESS();
  ui_test_utils::WaitForHistoryToLoad(history());
  AddVisit(GURL("https://www.vi-du.test/a"), 1, u"Trang a");
  AddVisit(GURL("https://tin-tuc.vi-du.test/b"), 2, u"Trang b");
  AddVisit(GURL("https://vi-du.test/c"), 3, u"Trang c");
  AddVisit(GURL("https://vi-du-khac.test/d"), 4, u"Trang d");
  ASSERT_EQ(3, PagesOf("vi-du.test"));

  OpenHistoryPage();
  const std::string result = RunOnPage(R"(
    const entry = await wait(() => items().find(
        i => i.item.url === 'https://www.vi-du.test/a'), 'the entry');
    const shown = entry.item.domain;
    await chooseRemoveSite('https://www.vi-du.test/a');
    const title = text(list.shadowRoot.querySelector('#removeSiteTitle'));
    list.shadowRoot.querySelector('#removeSiteConfirm').click();
    await wait(() => !list.pendingDelete && items().length === 1,
        'the list to update');
    return JSON.stringify({shown, title, hosts: items().map(hostOf)});
  )")
                                   .ExtractString();
  LOG(INFO) << "history page: " << result;
  EXPECT_EQ(R"({"shown":"vi-du.test",)"
            R"("title":"Delete all of the history of vi-du.test?",)"
            R"("hosts":["vi-du-khac.test"]})",
            result);
  EXPECT_EQ(0, PagesOf("vi-du.test"));
  EXPECT_EQ(1, PagesOf("vi-du-khac.test"));
}

// covers: history-site-deletion/confirmation-before-removal#cancelled
IN_PROC_BROWSER_TEST_F(HistorySiteDeletionTest, CancelledRemovesNothing) {
  SKIP_UNDER_HEADLESS();
  ui_test_utils::WaitForHistoryToLoad(history());
  AddSiteVisits();

  OpenHistoryPage();
  const std::string result =
      RunOnPage(base::StringPrintf(R"(
    const dialog = await chooseRemoveSite('https://%s/trang-0');
    dialog.querySelector('.cancel-button').click();
    await wait(() => !dialog.open, 'the dialog to close');
    // Time for a request to have been sent, if one were.
    await new Promise(r => setTimeout(r, 1000));
    return JSON.stringify({
      pending: list.pendingDelete,
      announced,
      shown: items().filter(i => hostOf(i) === '%s').length > 0,
    });
  )",
                                   kSite, kSite))
          .ExtractString();
  LOG(INFO) << "history page: " << result;
  EXPECT_EQ(R"({"pending":false,"announced":[],"shown":true})", result);
  EXPECT_EQ(kSiteVisits, PagesOf(kSite));
}

// covers: history-site-deletion/only-where-deleting-history-is-allowed#entry-without-a-domain
IN_PROC_BROWSER_TEST_F(HistorySiteDeletionTest, EntryWithoutDomainHasNoAction) {
  SKIP_UNDER_HEADLESS();
  ui_test_utils::WaitForHistoryToLoad(history());
  AddVisit(GURL("file:///tmp/vietbrowser-trang.html"), 1, u"Tệp trên máy");
  AddVisit(GURL("https://co-ten-mien.test/"), 2, u"Trang có tên miền");

  OpenHistoryPage();
  const std::string result = RunOnPage(R"(
    const shown = async (url) => {
      const button = await openMenu(url);
      const visible = !!button && !button.hidden;
      list.shadowRoot.querySelector('cr-action-menu').close();
      await wait(() => !list.shadowRoot.querySelector('cr-action-menu').open,
          'the menu to close');
      return visible;
    };
    return JSON.stringify({
      file: await shown('file:///tmp/vietbrowser-trang.html'),
      web: await shown('https://co-ten-mien.test/'),
    });
  )")
                                   .ExtractString();
  EXPECT_EQ(R"({"file":false,"web":true})", result);
}

// The page's request on its own, without the list: the site of a valid
// domain removed, and the refusals of design D2 (no valid domain, a port).
IN_PROC_BROWSER_TEST_F(HistorySiteDeletionTest, RequestFromThePage) {
  ui_test_utils::WaitForHistoryToLoad(history());
  AddVisit(GURL("https://www.vi-du.test/a"), 1, u"Trang a");
  AddVisit(GURL("https://tin-tuc.vi-du.test/b"), 2, u"Trang b");
  AddVisit(GURL("https://vi-du-khac.test/d"), 3, u"Trang d");
  AddVisit(GURL("file:///tmp/vietbrowser-trang.html"), 4, u"Tệp trên máy");

  OpenHistoryPage();
  for (const char* refused :
       {"", "file:", "vi-du.test:443", "vi du.test", "vi-du.test/a",
        "a@vi-du.test"}) {
    SCOPED_TRACE(refused);
    EXPECT_EQ(false, content::EvalJs(contents(), SendRequestScript(refused)));
  }
  EXPECT_EQ(2, PagesOf("vi-du.test"));
  EXPECT_EQ(1, PagesOf("vi-du-khac.test"));

  // Upper case, as a user could type it, names the same site.
  EXPECT_EQ(true, content::EvalJs(contents(), SendRequestScript("VI-DU.test")));
  EXPECT_EQ(0, PagesOf("vi-du.test"));
  EXPECT_EQ(1, PagesOf("vi-du-khac.test"));
  EXPECT_EQ(2u, SearchHistory(u"").size());
}

class HistorySiteDeletionVietnameseTest : public HistorySiteDeletionTest {
 public:
  HistorySiteDeletionVietnameseTest() : HistorySiteDeletionTest("vi") {}
};

// covers: history-site-deletion/confirmation-before-removal#dialog-in-vietnamese
IN_PROC_BROWSER_TEST_F(HistorySiteDeletionVietnameseTest, DialogInVietnamese) {
  SKIP_UNDER_HEADLESS();
  ASSERT_EQ("vi", g_browser_process->GetApplicationLocale());
  ui_test_utils::WaitForHistoryToLoad(history());
  AddVisit(GURL(base::StrCat({"https://", kSite, "/trang-0"})), 1,
           u"Trang số 0");
  AddVisit(GURL("https://khac.test/"), 2, u"Trang khác");

  OpenHistoryPage();
  const std::string result =
      RunOnPage(base::StringPrintf(R"(
    const item = text(await openMenu('https://%s/trang-0'));
    list.shadowRoot.querySelector('cr-action-menu').close();
    const dialog = await chooseRemoveSite('https://%s/trang-0');
    const lines = [
      item,
      text(list.shadowRoot.querySelector('#removeSiteTitle')),
      text(list.shadowRoot.querySelector('#removeSiteBody')),
      text(dialog.querySelector('.cancel-button')),
      text(list.shadowRoot.querySelector('#removeSiteConfirm')),
    ];
    list.shadowRoot.querySelector('#removeSiteConfirm').click();
    await wait(() => announced.length > 0, 'the announcement');
    lines.push(...announced);
    return lines.join('\n');
  )",
                                   kSite, kSite))
          .ExtractString();
  LOG(INFO) << "history page:\n" << result;
  EXPECT_EQ(
      "Xoá mọi lượt truy cập trang web này\n"
      "Xoá toàn bộ nhật ký của nhieu-trang.test?\n"
      "Mọi trang của nhieu-trang.test và các tên miền con sẽ bị xoá khỏi "
      "nhật ký trên thiết bị này.\n"
      "Huỷ\n"
      "Xoá\n"
      "Đã xoá nhật ký của nhieu-trang.test",
      result);
  EXPECT_EQ(0, PagesOf(kSite));
  EXPECT_EQ(1, PagesOf("khac.test"));
}

// AllowDeletingBrowserHistory set to false by policy.
class HistorySiteDeletionPolicyTest : public HistorySiteDeletionTest {
 protected:
  void SetUpInProcessBrowserTestFixture() override {
    HistorySiteDeletionTest::SetUpInProcessBrowserTestFixture();
    provider_.SetDefaultReturns(
        /*is_initialization_complete_return=*/true,
        /*is_first_policy_load_complete_return=*/true);
    policy::PolicyMap policies;
    policies.Set(policy::key::kAllowDeletingBrowserHistory,
                 policy::POLICY_LEVEL_MANDATORY, policy::POLICY_SCOPE_USER,
                 policy::POLICY_SOURCE_PLATFORM, base::Value(false),
                 /*external_data_fetcher=*/nullptr);
    provider_.UpdateChromePolicy(policies);
    policy::BrowserPolicyConnector::SetPolicyProviderForTesting(&provider_);
  }

  testing::NiceMock<policy::MockConfigurationPolicyProvider> provider_;
};

// covers: history-site-deletion/only-where-deleting-history-is-allowed#policy-forbids-deleting-history
IN_PROC_BROWSER_TEST_F(HistorySiteDeletionPolicyTest, ActionNotShown) {
  SKIP_UNDER_HEADLESS();
  ASSERT_FALSE(
      profile()->GetPrefs()->GetBoolean(prefs::kAllowDeletingBrowserHistory));
  ui_test_utils::WaitForHistoryToLoad(history());
  AddVisit(GURL(base::StrCat({"https://", kSite, "/trang-0"})), 1,
           u"Trang số 0");

  OpenHistoryPage();
  const std::string result =
      RunOnPage(base::StringPrintf(R"(
    const button = await openMenu('https://%s/trang-0');
    const more = list.shadowRoot.querySelector('#menuMoreButton');
    return JSON.stringify({
      removeSite: !!button && !button.hidden,
      moreFromSite: !!more && !more.hidden,
    });
  )",
                                   kSite))
          .ExtractString();
  // The menu is open for the entry ("More from this site" is in it), and
  // the action is not.
  EXPECT_EQ(R"({"removeSite":false,"moreFromSite":true})", result);
}

// covers: history-site-deletion/only-where-deleting-history-is-allowed#policy-forbids-deleting-history
IN_PROC_BROWSER_TEST_F(HistorySiteDeletionPolicyTest, RequestRemovesNothing) {
  ASSERT_FALSE(
      profile()->GetPrefs()->GetBoolean(prefs::kAllowDeletingBrowserHistory));
  ui_test_utils::WaitForHistoryToLoad(history());
  AddSiteVisits();

  OpenHistoryPage();
  EXPECT_EQ(false, content::EvalJs(contents(), SendRequestScript(kSite)));
  EXPECT_EQ(kSiteVisits, PagesOf(kSite));
}

}  // namespace
}  // namespace vietbrowser

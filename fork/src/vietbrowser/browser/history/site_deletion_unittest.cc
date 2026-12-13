// Unit tests for removing a site's history (add-history-site-deletion,
// task 1.1): the domain check, and the deletion on a real history service
// with a database in a temporary folder. The browser tests drive the history
// page itself.

#include "vietbrowser/browser/history/site_deletion.h"

#include <memory>
#include <string>
#include <vector>

#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "base/run_loop.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/test/task_environment.h"
#include "base/time/time.h"
#include "components/history/core/browser/history_backend.h"
#include "components/history/core/browser/history_database.h"
#include "components/history/core/browser/history_db_task.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_types.h"
#include "components/history/core/browser/url_row.h"
#include "components/history/core/test/history_service_test_util.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"

namespace vietbrowser {
namespace {

TEST(SiteDomainForDeletionTest, PlainDomainsAreKept) {
  EXPECT_EQ("vi-du.test", SiteDomainForDeletion("vi-du.test"));
  EXPECT_EQ("tin-tuc.vi-du.test", SiteDomainForDeletion("tin-tuc.vi-du.test"));
  EXPECT_EQ("192.168.0.1", SiteDomainForDeletion("192.168.0.1"));
}

TEST(SiteDomainForDeletionTest, CanonicalForm) {
  EXPECT_EQ("vi-du.test", SiteDomainForDeletion("VI-DU.Test"));
  // The page shows internationalized names in Unicode; history stores them in
  // ASCII.
  EXPECT_EQ("xn--nng-8ka8v493n.vn", SiteDomainForDeletion("đànẵng.vn"));
}

TEST(SiteDomainForDeletionTest, NotAHostIsRefused) {
  for (const char* domain :
       {"", "file:", "chrome:", "vi-du.test:8080", "vi-du.test/a",
        "user@vi-du.test", "vi du.test", "vi-du.test?q", "vi-du.test#x",
        "[::1]", "%76i-du.test"}) {
    EXPECT_EQ("", SiteDomainForDeletion(domain)) << domain;
  }
}

// Runs `task` on the history database's thread and waits for it.
class CallbackTask : public history::HistoryDBTask {
 public:
  using Callback =
      base::OnceCallback<void(history::HistoryBackend*, history::HistoryDatabase*)>;
  CallbackTask(Callback task, base::OnceClosure done)
      : task_(std::move(task)), done_(std::move(done)) {}
  bool RunOnDBThread(history::HistoryBackend* backend,
                     history::HistoryDatabase* db) override {
    std::move(task_).Run(backend, db);
    return true;
  }
  void DoneRunOnMainThread() override { std::move(done_).Run(); }

 private:
  Callback task_;
  base::OnceClosure done_;
};

class SiteDeletionTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(dir_.CreateUniqueTempDir());
    history_ = history::CreateHistoryService(dir_.GetPath(), true);
    ASSERT_TRUE(history_);
  }

  void TearDown() override {
    history_->Shutdown();
    history_.reset();
    task_environment_.RunUntilIdle();
  }

  void Visit(const std::string& url,
             ui::PageTransition transition = ui::PAGE_TRANSITION_LINK) {
    history_->AddPage(GURL(url), base::Time::Now(), /*context_id=*/0,
                      /*nav_entry_id=*/0, GURL(), history::RedirectList(),
                      transition, history::SOURCE_BROWSED,
                      history::VisitResponseCodeCategory::kNot404,
                      /*did_replace_entry=*/false);
  }

  void RunOnDB(CallbackTask::Callback task) {
    base::RunLoop loop;
    history_->ScheduleDBTask(
        FROM_HERE,
        std::make_unique<CallbackTask>(std::move(task), loop.QuitClosure()),
        &tracker_);
    loop.Run();
  }

  std::vector<GURL> UrlsOf(const std::string& domain) {
    std::vector<GURL> urls;
    RunOnDB(base::BindOnce(
        [](const std::string& domain, std::vector<GURL>* urls,
           history::HistoryBackend*, history::HistoryDatabase* db) {
          *urls = FindUrlsOfSite(*db, domain);
        },
        domain, &urls));
    return urls;
  }

  bool IsHidden(const GURL& url) {
    bool hidden = false;
    RunOnDB(base::BindOnce(
        [](const GURL& url, bool* hidden, history::HistoryBackend*,
           history::HistoryDatabase* db) {
          history::URLRow row;
          *hidden = db->GetRowForURL(url, &row) && row.hidden();
        },
        url, &hidden));
    return hidden;
  }

  size_t DeleteSite(const std::string& domain) {
    size_t deleted = 0;
    base::RunLoop loop;
    DeleteAllHistoryForSite(*history_, domain,
                            base::BindOnce(
                                [](size_t* deleted, base::OnceClosure quit,
                                   size_t pages) {
                                  *deleted = pages;
                                  std::move(quit).Run();
                                },
                                &deleted, loop.QuitClosure()),
                            tracker_);
    loop.Run();
    return deleted;
  }

  base::test::TaskEnvironment task_environment_;
  base::ScopedTempDir dir_;
  std::unique_ptr<history::HistoryService> history_;
  base::CancelableTaskTracker tracker_;
};

// covers: history-site-deletion/remove-all-visits-to-a-site-from-the-history-page#subdomains-included
//         #other-sites-untouched
TEST_F(SiteDeletionTest, DomainAndSubdomainsHiddenRowsIncluded) {
  Visit("https://vi-du.test/c");
  Visit("https://www.vi-du.test/a");
  Visit("https://tin-tuc.vi-du.test/b");
  Visit("http://vi-du.test:8080/cong-khac");
  // A page seen only in a frame: its row is hidden, and the history page never
  // lists it.
  Visit("https://vi-du.test/khung", ui::PAGE_TRANSITION_MANUAL_SUBFRAME);
  // A row without a visit, as a bookmark leaves.
  history_->AddPageNoVisitForBookmark(GURL("https://vi-du.test/dau-trang"),
                                      u"Dấu trang");
  Visit("https://vi-du-khac.test/");
  Visit("https://khac.test/vi-du.test");
  Visit("https://vi-du.test.khac.test/");

  ASSERT_TRUE(IsHidden(GURL("https://vi-du.test/khung")));
  ASSERT_EQ(6u, UrlsOf("vi-du.test").size());

  EXPECT_EQ(6u, DeleteSite("vi-du.test"));

  EXPECT_TRUE(UrlsOf("vi-du.test").empty());
  EXPECT_EQ(1u, UrlsOf("vi-du-khac.test").size());
  EXPECT_EQ(2u, UrlsOf("khac.test").size());
}

TEST_F(SiteDeletionTest, SubdomainLeavesItsParent) {
  Visit("https://vi-du.test/");
  Visit("https://tin-tuc.vi-du.test/");
  Visit("https://the-thao.tin-tuc.vi-du.test/");

  EXPECT_EQ(2u, DeleteSite("tin-tuc.vi-du.test"));

  const std::vector<GURL> left = UrlsOf("vi-du.test");
  ASSERT_EQ(1u, left.size());
  EXPECT_EQ(GURL("https://vi-du.test/"), left[0]);
}

TEST_F(SiteDeletionTest, NothingToDelete) {
  Visit("https://khac.test/");
  EXPECT_EQ(0u, DeleteSite("vi-du.test"));
  EXPECT_EQ(1u, UrlsOf("khac.test").size());
}

TEST_F(SiteDeletionTest, ManyPages) {
  for (int i = 0; i < 400; ++i) {
    Visit("https://nhieu-trang.test/trang-" + base::NumberToString(i));
  }
  Visit("https://khac.test/");
  EXPECT_EQ(400u, DeleteSite("nhieu-trang.test"));
  EXPECT_TRUE(UrlsOf("nhieu-trang.test").empty());
  EXPECT_EQ(1u, UrlsOf("khac.test").size());
}

}  // namespace
}  // namespace vietbrowser

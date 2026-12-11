#include "vietbrowser/browser/history/site_deletion.h"

#include <memory>
#include <utility>

#include "base/functional/callback.h"
#include "base/location.h"
#include "base/task/cancelable_task_tracker.h"
#include "components/history/core/browser/history_backend.h"
#include "components/history/core/browser/history_database.h"
#include "components/history/core/browser/history_db_task.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/url_database.h"
#include "components/history/core/browser/url_row.h"
#include "url/gurl.h"

namespace vietbrowser {

namespace {

class DeleteSiteTask : public history::HistoryDBTask {
 public:
  DeleteSiteTask(std::string domain, base::OnceCallback<void(size_t)> done)
      : domain_(std::move(domain)), done_(std::move(done)) {}

  bool RunOnDBThread(history::HistoryBackend* backend,
                     history::HistoryDatabase* db) override {
    if (!backend || !db) {
      return true;
    }
    const std::vector<GURL> urls = FindUrlsOfSite(*db, domain_);
    deleted_ = urls.size();
    if (!urls.empty()) {
      backend->DeleteURLs(urls);
    }
    return true;
  }

  void DoneRunOnMainThread() override { std::move(done_).Run(deleted_); }

 private:
  const std::string domain_;
  base::OnceCallback<void(size_t)> done_;
  size_t deleted_ = 0;
};

}  // namespace

std::string SiteDomainForDeletion(std::string_view domain) {
  // The page's fallback for addresses without a host is the scheme and a
  // colon ("file:"); a host never holds these characters.
  if (domain.empty() || domain.find_first_of(":/\\@?#% \t\r\n") !=
                            std::string_view::npos) {
    return std::string();
  }
  const GURL url("https://" + std::string(domain) + "/");
  if (!url.is_valid() || !url.has_host() || url.has_port() ||
      url.has_username() || url.path() != "/") {
    return std::string();
  }
  return std::string(url.GetHost());
}

std::vector<GURL> FindUrlsOfSite(history::URLDatabase& db,
                                 std::string_view domain) {
  std::vector<GURL> urls;
  if (domain.empty()) {
    return urls;
  }
  history::URLDatabase::URLEnumerator rows;
  if (!db.InitURLEnumeratorForEverything(&rows)) {
    return urls;
  }
  history::URLRow row;
  while (rows.GetNextURL(&row)) {
    if (row.url().is_valid() && row.url().DomainIs(domain)) {
      urls.push_back(row.url());
    }
  }
  return urls;
}

void DeleteAllHistoryForSite(history::HistoryService& history,
                             std::string domain,
                             base::OnceCallback<void(size_t)> done,
                             base::CancelableTaskTracker& tracker) {
  history.ScheduleDBTask(
      FROM_HERE,
      std::make_unique<DeleteSiteTask>(std::move(domain), std::move(done)),
      &tracker);
}

}  // namespace vietbrowser

// Removing every visit to one site from the browsing history
// (add-history-site-deletion, design D1).
//
// Chromium's history page removes only the entries it has loaded, at most 150
// at a time. This finds every page of the site in the history database, on the
// database's thread, and deletes those pages with all their visits through
// HistoryBackend::DeleteURLs, the path Chromium's other URL deletions take, so
// the address bar's index, its learned shortcuts and the history page update
// as they already do.

#ifndef VIETBROWSER_BROWSER_HISTORY_SITE_DELETION_H_
#define VIETBROWSER_BROWSER_HISTORY_SITE_DELETION_H_

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback_forward.h"

class GURL;

namespace base {
class CancelableTaskTracker;
}

namespace history {
class HistoryService;
class URLDatabase;
}  // namespace history

namespace vietbrowser {

// The canonical form of a domain the history page shows for an entry (its
// "domain", as "More from this site" uses it): lowercase, and in ASCII
// (punycode) for an internationalized name. Returns an empty string when
// `domain` is not a plain host name or IP address, for example the page's
// "file:" fallback for addresses without a host.
std::string SiteDomainForDeletion(std::string_view domain);

// Every URL row of the history database whose URL is `domain` or one of its
// subdomains, hidden rows included: the rule of HistoryBackend's host query
// behind "More from this site". `domain` must come from
// SiteDomainForDeletion(). Runs on the history database's thread.
std::vector<GURL> FindUrlsOfSite(history::URLDatabase& db,
                                 std::string_view domain);

// Deletes every page FindUrlsOfSite() returns, with all its visits, on the
// history database's thread. `done` runs on the calling thread with the number
// of pages deleted, unless `tracker` cancels the task first. `domain` must come
// from SiteDomainForDeletion().
void DeleteAllHistoryForSite(history::HistoryService& history,
                             std::string domain,
                             base::OnceCallback<void(size_t)> done,
                             base::CancelableTaskTracker& tracker);

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_HISTORY_SITE_DELETION_H_

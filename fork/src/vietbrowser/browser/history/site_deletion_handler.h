// The history page's "Delete all from this site" action
// (add-history-site-deletion, design D2, D3): its strings, and the chrome.send
// handler that removes a site's history. Both are added to chrome://history by
// fork/patches/0031-history-remove-all-visits-to-a-site.patch.

#ifndef VIETBROWSER_BROWSER_HISTORY_SITE_DELETION_HANDLER_H_
#define VIETBROWSER_BROWSER_HISTORY_SITE_DELETION_HANDLER_H_

#include <cstddef>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/values.h"
#include "content/public/browser/web_ui_message_handler.h"

class PrefService;

namespace content {
class WebUIDataSource;
}

namespace history {
class HistoryService;
}

namespace vietbrowser {

// The message the page sends, with the entry's domain. It resolves with true
// once the site's pages are deleted, and with false when the request is
// refused and nothing is deleted.
inline constexpr char kRemoveSiteHistoryMessage[] =
    "vietbrowserRemoveSiteHistory";

// Adds the action's strings to the history page's data source. The page shows
// the action only where these strings exist, so the history side panel, which
// reuses the history list, never shows it.
void AddSiteDeletionStrings(content::WebUIDataSource* source);

class SiteDeletionHandler : public content::WebUIMessageHandler {
 public:
  // `history` may be null (no history service); every request is then
  // refused. `prefs` must outlive the handler.
  SiteDeletionHandler(history::HistoryService* history, PrefService* prefs);
  SiteDeletionHandler(const SiteDeletionHandler&) = delete;
  SiteDeletionHandler& operator=(const SiteDeletionHandler&) = delete;
  ~SiteDeletionHandler() override;

  // content::WebUIMessageHandler:
  void RegisterMessages() override;
  void OnJavascriptDisallowed() override;

 private:
  void HandleRemoveSiteHistory(const base::ListValue& args);
  void OnSiteDeleted(base::Value callback_id, size_t pages);

  raw_ptr<history::HistoryService> history_;
  raw_ptr<PrefService> prefs_;
  bool pending_ = false;
  base::CancelableTaskTracker tracker_;
  base::WeakPtrFactory<SiteDeletionHandler> weak_factory_{this};
};

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_HISTORY_SITE_DELETION_HANDLER_H_

#include "vietbrowser/browser/history/site_deletion_handler.h"

#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/history/site_deletion.h"

namespace vietbrowser {

void AddSiteDeletionStrings(content::WebUIDataSource* source) {
  source->AddLocalizedString("vietbrowserRemoveSite",
                             IDS_VIETBROWSER_HISTORY_REMOVE_SITE);
  source->AddLocalizedString("vietbrowserRemoveSiteTitle",
                             IDS_VIETBROWSER_HISTORY_REMOVE_SITE_TITLE);
  source->AddLocalizedString("vietbrowserRemoveSiteText",
                             IDS_VIETBROWSER_HISTORY_REMOVE_SITE_TEXT);
  source->AddLocalizedString("vietbrowserRemoveSiteDone",
                             IDS_VIETBROWSER_HISTORY_REMOVE_SITE_DONE);
}

SiteDeletionHandler::SiteDeletionHandler(history::HistoryService* history,
                                         PrefService* prefs)
    : history_(history), prefs_(prefs) {}

SiteDeletionHandler::~SiteDeletionHandler() = default;

void SiteDeletionHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      kRemoveSiteHistoryMessage,
      base::BindRepeating(&SiteDeletionHandler::HandleRemoveSiteHistory,
                          base::Unretained(this)));
}

void SiteDeletionHandler::OnJavascriptDisallowed() {
  // A removal already scheduled still runs; only its answer to the page,
  // which is gone, is dropped.
  weak_factory_.InvalidateWeakPtrs();
  pending_ = false;
}

void SiteDeletionHandler::HandleRemoveSiteHistory(
    const base::ListValue& args) {
  CHECK_GE(args.size(), 1u);
  const base::Value& callback_id = args[0];
  AllowJavascript();

  std::string domain;
  if (args.size() == 2 && args[1].is_string()) {
    domain = SiteDomainForDeletion(args[1].GetString());
  }
  // The same preference the page reads for "allowDeletingHistory", and that
  // Chromium's own deletions check; the AllowDeletingBrowserHistory policy
  // sets it.
  const bool allowed =
      prefs_->GetBoolean(prefs::kAllowDeletingBrowserHistory);
  if (!allowed || domain.empty() || !history_ || pending_) {
    ResolveJavascriptCallback(callback_id, base::Value(false));
    return;
  }

  pending_ = true;
  DeleteAllHistoryForSite(
      *history_, std::move(domain),
      base::BindOnce(&SiteDeletionHandler::OnSiteDeleted,
                     weak_factory_.GetWeakPtr(), callback_id.Clone()),
      tracker_);
}

void SiteDeletionHandler::OnSiteDeleted(base::Value callback_id,
                                        size_t pages) {
  pending_ = false;
  if (IsJavascriptAllowed()) {
    ResolveJavascriptCallback(callback_id, base::Value(true));
  }
}

}  // namespace vietbrowser

#include "vietbrowser/browser/safe_browsing/list_freshness.h"

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/safe_browsing/core/browser/db/database_manager.h"

namespace vietbrowser {

void RegisterPhishingListPrefs(PrefRegistrySimple* registry) {
  registry->RegisterTimePref(kPhishingListsLastUpdatedPref, base::Time());
}

base::CallbackListSubscription RecordPhishingListUpdates(
    safe_browsing::SafeBrowsingDatabaseManager& database_manager,
    PrefService* local_state) {
  return database_manager.RegisterDatabaseUpdatedCallback(base::BindRepeating(
      [](PrefService* local_state) {
        local_state->SetTime(kPhishingListsLastUpdatedPref, base::Time::Now());
      },
      base::Unretained(local_state)));
}

std::optional<base::Time> PhishingListsOutOfDateSince(
    const PrefService& local_state,
    base::Time now) {
  const base::Time last_update =
      local_state.GetTime(kPhishingListsLastUpdatedPref);
  if (last_update.is_null() ||
      now - last_update <= kPhishingListsOutOfDateAfter) {
    return std::nullopt;
  }
  return last_update;
}

}  // namespace vietbrowser

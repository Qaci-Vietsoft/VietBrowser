#ifndef VIETBROWSER_BROWSER_SAFE_BROWSING_LIST_FRESHNESS_H_
#define VIETBROWSER_BROWSER_SAFE_BROWSING_LIST_FRESHNESS_H_

#include <optional>

#include "base/callback_list.h"
#include "base/time/time.h"

class PrefRegistrySimple;
class PrefService;

namespace safe_browsing {
class SafeBrowsingDatabaseManager;
}

namespace vietbrowser {

// How fresh the on-device phishing lists are
// (add-scam-and-login-protection, task 4.3, spec phishing-protection
// "Lists kept current"). The lists are browser-wide, so the time of the last
// update is kept in Local State, where it outlasts a restart: Chromium keeps
// its own in memory only.

// Local State: when a list update from the security server last completed,
// whether or not it changed any list.
inline constexpr char kPhishingListsLastUpdatedPref[] =
    "vietbrowser.safe_browsing.lists_last_updated";

// After how long without an update the security settings say that phishing
// protection is out of date.
inline constexpr base::TimeDelta kPhishingListsOutOfDateAfter = base::Hours(24);

void RegisterPhishingListPrefs(PrefRegistrySimple* registry);

// Writes the time of every completed list update of `database_manager` to
// `local_state`, for as long as the returned subscription lives. A failed
// update, for example with the security server out of reach, writes nothing.
[[nodiscard]] base::CallbackListSubscription RecordPhishingListUpdates(
    safe_browsing::SafeBrowsingDatabaseManager& database_manager,
    PrefService* local_state);

// The time of the last list update when, at `now`, it is more than
// kPhishingListsOutOfDateAfter ago. Nothing when the lists are current, or
// when no update has been recorded yet.
std::optional<base::Time> PhishingListsOutOfDateSince(
    const PrefService& local_state,
    base::Time now);

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_SAFE_BROWSING_LIST_FRESHNESS_H_

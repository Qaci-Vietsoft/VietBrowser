// Duplicate tabs (add-health-center, design D8): which tabs show the same
// page, and which of them stays. A pure function over facts about the
// tabs, so that vietbrowser_unittests can test it; the adapter that reads
// the tab strips and closes the tabs is task 3.3.

#ifndef VIETBROWSER_BROWSER_HEALTH_DUPLICATE_TABS_H_
#define VIETBROWSER_BROWSER_HEALTH_DUPLICATE_TABS_H_

#include <vector>

#include "base/time/time.h"
#include "components/sessions/core/session_id.h"
#include "url/gurl.h"

namespace vietbrowser::health {

// One tab of the profile's normal windows, as the finder needs to know it.
struct TabFacts {
  TabFacts();
  TabFacts(const TabFacts&);
  TabFacts& operator=(const TabFacts&);
  ~TabFacts();

  SessionID tab_id = SessionID::InvalidValue();
  // The page's committed address.
  GURL url;
  bool pinned = false;
  // The tab shown in the window in use.
  bool active_in_active_window = false;
  base::TimeTicks last_active;
  // In use for one of design D7's reasons, such as playing audio, unsaved
  // input or being shown in its window: never closed, and reported.
  bool in_use = false;
};

// Tabs that show the same page: the one that stays, and the others, which
// "Close duplicate tabs" closes. A pinned tab is never among them.
struct DuplicateGroup {
  DuplicateGroup();
  DuplicateGroup(const DuplicateGroup&);
  DuplicateGroup& operator=(const DuplicateGroup&);
  ~DuplicateGroup();

  SessionID keep = SessionID::InvalidValue();
  std::vector<SessionID> close;
  // The others that are in use, which stay.
  std::vector<SessionID> in_use;
};

// Whether a tab's page can count as a duplicate: web pages and local files,
// not the browser's own pages.
bool CanBeDuplicate(const GURL& url);

// The groups of tabs whose addresses are identical, the part after "#"
// included, in the order their first tab comes in `tabs`. In each group the
// tab that stays is the active tab of the window in use if it is in the
// group, otherwise a pinned tab, otherwise the one used most recently. The
// others close, except pinned tabs and tabs in use. A group whose other
// tabs are all pinned is left out.
std::vector<DuplicateGroup> FindDuplicates(const std::vector<TabFacts>& tabs);

// How many tabs "Close duplicate tabs" would close.
int TabsToClose(const std::vector<DuplicateGroup>& groups);

// How many duplicate tabs stay because they are in use.
int TabsInUse(const std::vector<DuplicateGroup>& groups);

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_DUPLICATE_TABS_H_

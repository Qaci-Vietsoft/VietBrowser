// Closing duplicate tabs, and reopening them (add-health-center, design
// D8): the duplicate finder over the profile's normal windows, the tab
// strip's normal close path, and the tab-restore entries for Undo.

#ifndef VIETBROWSER_BROWSER_HEALTH_CLOSE_DUPLICATES_H_
#define VIETBROWSER_BROWSER_HEALTH_CLOSE_DUPLICATES_H_

#include <vector>

#include "components/sessions/core/session_id.h"
#include "vietbrowser/browser/health/duplicate_tabs.h"
#include "vietbrowser/browser/health/health_values.h"

class BrowserWindowInterface;
class Profile;

namespace vietbrowser::health {

// Whether a tab in `state` is in use, and so never closed as a duplicate:
// shown in its window, playing audio, using the camera, microphone or a
// device, sharing the screen, in picture-in-picture, holding unsaved input,
// showing a PDF or with developer tools open (design D7's reasons). Memory
// Saver's other reasons, such as notifications, keep a page running; the
// duplicate that stays keeps it running.
bool InUse(SleepState state);

// The duplicate tabs of `profile`'s normal windows. `window_in_use` is the
// window of the panel or the page, whose active tab stays.
std::vector<DuplicateGroup> DuplicateTabsOf(
    Profile* profile,
    BrowserWindowInterface* window_in_use);

// What "Close duplicate tabs" did.
struct CloseDuplicatesResult {
  CloseDuplicatesResult();
  CloseDuplicatesResult(const CloseDuplicatesResult&);
  CloseDuplicatesResult& operator=(const CloseDuplicatesResult&);
  ~CloseDuplicatesResult();

  int closed = 0;
  // Tabs in use, left open.
  int in_use = 0;
  // Tabs whose page runs its own steps before closing, such as a "leave
  // site?" prompt: they close when it is done, and stay if the user stays.
  int waiting = 0;
  // The tab-restore entries of the tabs closed, in the order they closed.
  std::vector<SessionID> entries;
};

// Closes the duplicate tabs that DuplicateTabsOf() finds, through the tab
// strip's normal close path, which records them in Recently closed.
CloseDuplicatesResult CloseDuplicateTabs(Profile* profile,
                                         BrowserWindowInterface* window_in_use);

// Reopens the tabs of `entries`, the last closed first, each in its window
// at its position, behind the tab in front, and removes them from Recently
// closed. Returns how many reopened.
int ReopenClosedTabs(Profile* profile,
                     BrowserWindowInterface* window_in_use,
                     const std::vector<SessionID>& entries);

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_CLOSE_DUPLICATES_H_

// Putting tabs to sleep (add-health-center, design D7): Chromium's own
// discard, asked for by the user, for tabs that Chromium's rules for Memory
// Saver would let it discard. A sleeping tab stays in the tab strip and
// reloads when it is selected.

#ifndef VIETBROWSER_BROWSER_HEALTH_TAB_SLEEP_H_
#define VIETBROWSER_BROWSER_HEALTH_TAB_SLEEP_H_

#include <cstdint>
#include <vector>

#include "components/sessions/core/session_id.h"
#include "vietbrowser/browser/health/health_values.h"

class Profile;

namespace content {
class WebContents;
}

namespace vietbrowser::health {

// Whether the tab showing `contents` can sleep, and if not, why. Chromium's
// rules for Memory Saver, without their wait of 10 minutes after a tab was
// last seen: here the user asks.
SleepState SleepStateOf(content::WebContents* contents);

// Whether the tab showing `contents` is asleep, or restored and not loaded
// yet: either reloads when it is selected.
bool IsAsleep(content::WebContents* contents);

// The tabs of every window, of every profile, that are asleep. Chromium
// measures nothing for them, so they have no reading of their own.
std::vector<content::WebContents*> AsleepTabs();

// What putting tabs to sleep did.
struct SleepResult {
  int tabs = 0;
  // The memory the tabs used, as Chromium estimates it when it discards.
  uint64_t memory_bytes = 0;
};

// Puts the tab with `tab_id` to sleep, if it is a tab of `profile`'s own
// windows, not incognito ones, and it can sleep.
SleepResult SleepTab(Profile* profile, SessionID tab_id);

// Puts to sleep every tab of `profile`'s own windows that can sleep.
SleepResult SleepInactiveTabs(Profile* profile);

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_TAB_SLEEP_H_

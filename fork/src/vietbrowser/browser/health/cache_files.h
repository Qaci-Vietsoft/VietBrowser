// The browser's cached images and files (add-health-center, design D9): their
// size, and clearing them as Delete browsing data's "Cached images and
// files" does, keeping everything else.

#ifndef VIETBROWSER_BROWSER_HEALTH_CACHE_FILES_H_
#define VIETBROWSER_BROWSER_HEALTH_CACHE_FILES_H_

#include <cstdint>
#include <optional>

#include "base/functional/callback_forward.h"

class Profile;

namespace vietbrowser::health {

struct CacheSize {
  // Absent when the cache could not be counted.
  std::optional<uint64_t> bytes;
  // Whether `bytes` is an upper limit rather than the size: some cache
  // backends give no exact size. The panel shows "about" either way.
  bool upper_limit = false;
};

// Counts `profile`'s cached images and files, as Delete browsing data's
// counter does, for all time.
void CountCachedFiles(Profile* profile,
                      base::OnceCallback<void(CacheSize)> done);

// Clears `profile`'s cached images and files, for all time, through the
// same call as Delete browsing data, and nothing else: sign-ins, history,
// passwords and site data are kept. `done` receives whether everything was
// cleared.
void ClearCachedFiles(Profile* profile, base::OnceCallback<void(bool)> done);

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_CACHE_FILES_H_

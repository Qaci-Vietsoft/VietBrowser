#ifndef VIETBROWSER_BROWSER_FRAME_FRAME_DEFAULTS_H_
#define VIETBROWSER_BROWSER_FRAME_FRAME_DEFAULTS_H_

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace vietbrowser {

// Chromium's prefs::kPinnedActions (chrome/browser/ui/toolbar/
// toolbar_pref_names.h), named here because the target that declares it
// depends on most of the browser; the browser tests check that the two are
// the same.
inline constexpr char kPinnedActionsPref[] = "toolbar.pinned_actions";

// Pins the bookmarks and download buttons to the toolbar by default
// (add-vietbrowser-frame, design D5; spec browser-frame, "Bookmarks and
// download buttons shown by default"), and the Health button while the
// Health Center is on (add-health-center, design D1): appends the side
// panel's bookmarks action, the downloads action and the Health action to
// the registered default of the pinned actions, unless already there. A profile that has changed its pins keeps
// its own list, so an unpin is kept. Called from OverrideProfilePrefDefaults
// (vietbrowser/browser/services), after Chromium has registered the pref.
void OverrideFramePrefDefaults(user_prefs::PrefRegistrySyncable* registry);

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_FRAME_FRAME_DEFAULTS_H_

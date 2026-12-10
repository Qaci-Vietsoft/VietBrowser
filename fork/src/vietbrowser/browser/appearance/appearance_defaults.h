#ifndef VIETBROWSER_BROWSER_APPEARANCE_APPEARANCE_DEFAULTS_H_
#define VIETBROWSER_BROWSER_APPEARANCE_APPEARANCE_DEFAULTS_H_

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace vietbrowser {

// Sets the appearance defaults of a profile (add-vietsoft-visual-identity,
// design D4; spec visual-identity, "Default browser colour"):
// - the browser colour is VietSoft indigo, with Chromium's tonal-spot
//   variant;
// - on Linux, Chromium's own theme rather than the desktop's GTK or Qt
//   theme, which would replace the colour.
// These are defaults, not user values: a colour the user picks is kept,
// resetting the appearance returns to these, and a theme colour set by policy
// takes precedence, as Chromium's ThemeService already does.
void OverrideAppearancePrefDefaults(user_prefs::PrefRegistrySyncable* registry);

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_APPEARANCE_APPEARANCE_DEFAULTS_H_

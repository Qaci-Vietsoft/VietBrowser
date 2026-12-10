#include "vietbrowser/browser/appearance/appearance_defaults.h"

#include "base/values.h"
#include "build/build_config.h"
#include "chrome/common/pref_names.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "ui/base/mojom/themes.mojom.h"
#include "vietbrowser/browser/appearance/vietsoft_colors.h"

#if BUILDFLAG(IS_LINUX)
#include "ui/color/system_theme.h"
#endif

namespace vietbrowser {

void OverrideAppearancePrefDefaults(
    user_prefs::PrefRegistrySyncable* registry) {
  // ThemeService stores the colour as an integer pref (an SkColor), and
  // treats SK_ColorTRANSPARENT, Chromium's default, as "no colour".
  registry->SetDefaultPrefValue(
      prefs::kUserColor, base::Value(static_cast<int>(kVietSoftIndigo)));
  registry->SetDefaultPrefValue(
      prefs::kBrowserColorVariant,
      base::Value(static_cast<int>(ui::mojom::BrowserColorVariant::kTonalSpot)));
#if BUILDFLAG(IS_LINUX)
  // Linux builds are development builds: show testers the same colours as on
  // Windows and macOS. The user can still choose GTK or Qt in the appearance
  // settings.
  registry->SetDefaultPrefValue(
      prefs::kSystemTheme,
      base::Value(static_cast<int>(ui::SystemTheme::kDefault)));
#endif
}

}  // namespace vietbrowser

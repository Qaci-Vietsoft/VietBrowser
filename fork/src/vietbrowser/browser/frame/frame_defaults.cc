#include "vietbrowser/browser/frame/frame_defaults.h"

#include <optional>
#include <string>

#include "base/values.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_store.h"
#include "ui/actions/actions.h"

namespace vietbrowser {

void OverrideFramePrefDefaults(user_prefs::PrefRegistrySyncable* registry) {
  const base::Value* registered = nullptr;
  if (!registry->defaults()->GetValue(kPinnedActionsPref, &registered) ||
      !registered->is_list()) {
    return;  // Not registered in this kind of profile.
  }
  base::ListValue pinned = registered->GetList().Clone();
  for (actions::ActionId id :
       {kActionSidePanelShowBookmarks, kActionShowDownloads}) {
    // The names Chromium stores in the pref. The map is filled before
    // profile preferences are registered (toolbar::RegisterProfilePrefs
    // relies on it too); unit tests without it get Chromium's default.
    const std::optional<std::string> name =
        actions::ActionIdMap::ActionIdToString(id);
    if (name.has_value() && !pinned.contains(*name)) {
      pinned.Append(*name);
    }
  }
  registry->SetDefaultPrefValue(kPinnedActionsPref,
                                base::Value(std::move(pinned)));
}

}  // namespace vietbrowser

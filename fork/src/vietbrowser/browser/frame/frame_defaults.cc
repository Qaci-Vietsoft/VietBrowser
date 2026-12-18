#include "vietbrowser/browser/frame/frame_defaults.h"

#include <optional>
#include <string>
#include <vector>

#include "base/values.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_store.h"
#include "ui/actions/actions.h"
#include "vietbrowser/browser/ai_panel/features.h"
#include "vietbrowser/browser/health/features.h"

namespace vietbrowser {

void OverrideFramePrefDefaults(user_prefs::PrefRegistrySyncable* registry) {
  const base::Value* registered = nullptr;
  if (!registry->defaults()->GetValue(kPinnedActionsPref, &registered) ||
      !registered->is_list()) {
    return;  // Not registered in this kind of profile.
  }
  base::ListValue pinned = registered->GetList().Clone();
  std::vector<actions::ActionId> ids = {kActionSidePanelShowBookmarks,
                                        kActionShowDownloads};
  // The Health button, after the download button (add-health-center,
  // design D1).
  if (health::IsHealthCenterEnabled()) {
    ids.push_back(kActionShowVietBrowserHealth);
  }
  // The Tiện ích AI button, after the Health button (add-ai-side-panel,
  // design D9). Incognito and guest windows have no such action, and the
  // toolbar shows no button for a pinned action a window lacks.
  if (ai_panel::IsAiPanelEnabled()) {
    ids.push_back(kActionShowVietBrowserAiPanel);
  }
  for (actions::ActionId id : ids) {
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

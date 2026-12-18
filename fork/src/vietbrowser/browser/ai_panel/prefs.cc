// What the Tiện ích AI panel remembers in the profile (add-ai-side-panel,
// design D7 and D8). See prefs.h.

#include "vietbrowser/browser/ai_panel/prefs.h"

#include "base/values.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "vietbrowser/browser/ai_agent/prefs.h"

namespace vietbrowser::ai_panel {

void RegisterProfilePrefs(PrefRegistrySimple& registry) {
  registry.RegisterStringPref(kChosenProviderPref, std::string());
  registry.RegisterDictionaryPref(kConsentPref);
  // The AI agent's setting (add-ai-agent, design D9), which lives in the
  // same AI section of settings and in the panel.
  ai_agent::RegisterProfilePrefs(registry);
}

std::string GetChosenProvider(const PrefService& prefs) {
  return prefs.GetString(kChosenProviderPref);
}

void SetChosenProvider(PrefService& prefs, std::string_view id) {
  prefs.SetString(kChosenProviderPref, std::string(id));
}

bool HasRememberedConsent(const PrefService& prefs, std::string_view id) {
  return prefs.GetDict(kConsentPref).FindBool(id).value_or(false);
}

void RememberConsent(PrefService& prefs, std::string_view id) {
  ScopedDictPrefUpdate(&prefs, kConsentPref)->Set(id, true);
}

void ForgetConsent(PrefService& prefs, std::string_view id) {
  ScopedDictPrefUpdate(&prefs, kConsentPref)->Remove(id);
}

std::vector<std::string> ProvidersWithRememberedConsent(
    const PrefService& prefs) {
  std::vector<std::string> ids;
  for (const auto [id, value] : prefs.GetDict(kConsentPref)) {
    if (value.is_bool() && value.GetBool()) {
      ids.push_back(id);
    }
  }
  return ids;
}

}  // namespace vietbrowser::ai_panel

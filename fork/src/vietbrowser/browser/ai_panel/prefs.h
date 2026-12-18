// What the Tiện ích AI panel remembers in the profile (add-ai-side-panel,
// design D7 and D8): the chosen provider, and the providers the user agreed
// to send page content to.

#ifndef VIETBROWSER_BROWSER_AI_PANEL_PREFS_H_
#define VIETBROWSER_BROWSER_AI_PANEL_PREFS_H_

#include <string>
#include <string_view>
#include <vector>

class PrefRegistrySimple;
class PrefService;

namespace vietbrowser::ai_panel {

// The id of the chosen provider (provider_list.h), or "vietbrowser" for the
// development summary; empty until the user chooses.
inline constexpr char kChosenProviderPref[] = "vietbrowser.ai_panel.provider";
// A dictionary from provider id to true, for the providers whose consent is
// remembered.
inline constexpr char kConsentPref[] = "vietbrowser.ai_panel.consent";

// Registered through fork/patches/0043-ai-panel-entry-point.patch.
void RegisterProfilePrefs(PrefRegistrySimple& registry);

std::string GetChosenProvider(const PrefService& prefs);
void SetChosenProvider(PrefService& prefs, std::string_view id);

bool HasRememberedConsent(const PrefService& prefs, std::string_view id);
void RememberConsent(PrefService& prefs, std::string_view id);
void ForgetConsent(PrefService& prefs, std::string_view id);
// The ids with remembered consent, in the dictionary's order.
std::vector<std::string> ProvidersWithRememberedConsent(
    const PrefService& prefs);

}  // namespace vietbrowser::ai_panel

#endif  // VIETBROWSER_BROWSER_AI_PANEL_PREFS_H_

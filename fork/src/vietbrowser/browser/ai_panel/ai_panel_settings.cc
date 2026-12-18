#include "vietbrowser/browser/ai_panel/ai_panel_settings.h"

#include <memory>
#include <string>

#include "base/functional/bind.h"
#include "base/memory/raw_ref.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "ui/base/webui/web_ui_util.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_agent/agent_settings.h"
#include "vietbrowser/browser/ai_panel/features.h"
#include "vietbrowser/browser/ai_panel/prefs.h"
#include "vietbrowser/browser/ai_panel/provider_list.h"

namespace vietbrowser::ai_panel {

namespace {

// The messages of the AI extension's part; the page's side is
// chrome/browser/resources/settings/ai_page/vietbrowser_summary_section.ts.
class AiPanelSettingsHandler : public content::WebUIMessageHandler {
 public:
  explicit AiPanelSettingsHandler(PrefService& prefs) : prefs_(prefs) {}
  AiPanelSettingsHandler(const AiPanelSettingsHandler&) = delete;
  AiPanelSettingsHandler& operator=(const AiPanelSettingsHandler&) = delete;
  ~AiPanelSettingsHandler() override = default;

  // content::WebUIMessageHandler:
  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "vietbrowserAiPanelGetProviders",
        base::BindRepeating(&AiPanelSettingsHandler::HandleGetProviders,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "vietbrowserAiPanelForgetProvider",
        base::BindRepeating(&AiPanelSettingsHandler::HandleForgetProvider,
                            base::Unretained(this)));
  }

  void OnJavascriptAllowed() override {
    registrar_.Init(&*prefs_);
    // Also when a panel remembers a provider while settings are open.
    registrar_.Add(
        kConsentPref,
        base::BindRepeating(&AiPanelSettingsHandler::OnProvidersChanged,
                            base::Unretained(this)));
  }

  void OnJavascriptDisallowed() override { registrar_.Reset(); }

 private:
  void HandleGetProviders(const base::ListValue& args) {
    if (args.size() != 1) {
      return;
    }
    AllowJavascript();
    ResolveJavascriptCallback(args[0], ProvidersValue());
  }

  void HandleForgetProvider(const base::ListValue& args) {
    if (args.size() == 1 && args[0].is_string()) {
      ForgetConsent(*prefs_, args[0].GetString());
    }
  }

  void OnProvidersChanged() {
    FireWebUIListener("vietbrowser-ai-panel-providers-changed",
                      ProvidersValue());
  }

  // The providers with a remembered answer, in the preference's order. An
  // id the build's list no longer has is shown as it is, so that it can
  // still be removed.
  base::ListValue ProvidersValue() const {
    base::ListValue providers;
    for (const std::string& id : ProvidersWithRememberedConsent(*prefs_)) {
      const Provider* const provider = FindProvider(id);
      providers.Append(base::DictValue().Set("id", id).Set(
          "label",
          provider ? ProviderLabel(*provider) : base::UTF8ToUTF16(id)));
    }
    return providers;
  }

  const raw_ref<PrefService> prefs_;
  PrefChangeRegistrar registrar_;
};

}  // namespace

void AddAiPanelSettings(content::WebUI& web_ui,
                        content::WebUIDataSource& source,
                        Profile& profile) {
  const bool enabled = IsAiPanelEnabled() && profile.IsRegularProfile();
  source.AddBoolean("vietbrowserAiPanelEnabled", enabled);
  static constexpr webui::LocalizedString kStrings[] = {
      {"vietbrowserAiPanelTitle", IDS_VIETBROWSER_AI_PANEL_TITLE},
      {"vietbrowserAiPanelDescription",
       IDS_VIETBROWSER_AI_PANEL_SETTINGS_DESCRIPTION},
      {"vietbrowserAiPanelProviders",
       IDS_VIETBROWSER_AI_PANEL_SETTINGS_PROVIDERS},
      {"vietbrowserAiPanelNoProviders",
       IDS_VIETBROWSER_AI_PANEL_SETTINGS_NO_PROVIDERS},
      {"vietbrowserAiPanelRemove", IDS_VIETBROWSER_AI_SUMMARY_SETTINGS_REMOVE},
      {"vietbrowserAiPanelForgetProvider",
       IDS_VIETBROWSER_AI_PANEL_SETTINGS_FORGET_PROVIDER},
  };
  source.AddLocalizedStrings(kStrings);
  if (enabled) {
    web_ui.AddMessageHandler(
        std::make_unique<AiPanelSettingsHandler>(*profile.GetPrefs()));
  }
  // The agent's setting, below the providers (add-ai-agent, design D9).
  ai_agent::AddAiAgentSettings(web_ui, source, profile);
}

std::u16string ProviderLabel(const Provider& provider) {
  return base::UTF8ToUTF16(
      base::StrCat({provider.name, " (", provider.company, ")"}));
}

}  // namespace vietbrowser::ai_panel

// The setting "Claude điều khiển trình duyệt" (add-ai-agent, design D9).
// See agent_settings.h.

#include "vietbrowser/browser/ai_agent/agent_settings.h"

#include <memory>

#include "base/functional/bind.h"
#include "base/memory/raw_ref.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "ui/base/webui/web_ui_util.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_agent/offered.h"
#include "vietbrowser/browser/ai_agent/prefs.h"

namespace vietbrowser::ai_agent {

namespace {

class AiAgentSettingsHandler : public content::WebUIMessageHandler {
 public:
  explicit AiAgentSettingsHandler(Profile& profile) : profile_(profile) {}
  AiAgentSettingsHandler(const AiAgentSettingsHandler&) = delete;
  AiAgentSettingsHandler& operator=(const AiAgentSettingsHandler&) = delete;
  ~AiAgentSettingsHandler() override = default;

  // content::WebUIMessageHandler:
  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "vietbrowserAiAgentGetEnabled",
        base::BindRepeating(&AiAgentSettingsHandler::HandleGetEnabled,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "vietbrowserAiAgentSetEnabled",
        base::BindRepeating(&AiAgentSettingsHandler::HandleSetEnabled,
                            base::Unretained(this)));
  }

  void OnJavascriptAllowed() override {
    registrar_.Init(profile_->GetPrefs());
    // Also when the panel turns it on, or a policy changes it.
    registrar_.Add(kAiAgentEnabledPref,
                   base::BindRepeating(&AiAgentSettingsHandler::OnChanged,
                                       base::Unretained(this)));
  }

  void OnJavascriptDisallowed() override { registrar_.Reset(); }

 private:
  bool Enabled() const {
    return profile_->GetPrefs()->GetBoolean(kAiAgentEnabledPref);
  }

  void HandleGetEnabled(const base::ListValue& args) {
    if (args.size() != 1) {
      return;
    }
    AllowJavascript();
    ResolveJavascriptCallback(args[0], base::Value(Enabled()));
  }

  void HandleSetEnabled(const base::ListValue& args) {
    if (args.size() != 1 || !args[0].is_bool()) {
      return;
    }
    // The profile's AgentService, made with its first browser window
    // (ai_panel/ai_panel.cc), follows the setting: it opens or closes the
    // channel.
    profile_->GetPrefs()->SetBoolean(kAiAgentEnabledPref, args[0].GetBool());
  }

  void OnChanged() {
    FireWebUIListener("vietbrowser-ai-agent-enabled-changed",
                      base::Value(Enabled()));
  }

  const raw_ref<Profile> profile_;
  PrefChangeRegistrar registrar_;
};

}  // namespace

void AddAiAgentSettings(content::WebUI& web_ui,
                        content::WebUIDataSource& source,
                        Profile& profile) {
  const bool shown = IsAiAgentOfferedFor(&profile);
  source.AddBoolean("vietbrowserAiAgentShown", shown);
  static constexpr webui::LocalizedString kStrings[] = {
      {"vietbrowserAiAgentSetting", IDS_VIETBROWSER_AI_AGENT_SETTING},
      {"vietbrowserAiAgentSettingDescription",
       IDS_VIETBROWSER_AI_AGENT_SETTING_DESCRIPTION},
  };
  source.AddLocalizedStrings(kStrings);
  if (shown) {
    web_ui.AddMessageHandler(std::make_unique<AiAgentSettingsHandler>(profile));
  }
}

}  // namespace vietbrowser::ai_agent

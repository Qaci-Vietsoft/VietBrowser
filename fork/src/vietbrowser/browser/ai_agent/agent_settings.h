// The setting "Claude điều khiển trình duyệt" in the AI page of
// chrome://settings (add-ai-agent, design D9 and D10; spec "Off until the
// user turns it on"). The page's side is VietBrowser's AI section of
// settings (chrome/browser/resources/settings/ai_page/
// vietbrowser_summary_section.ts, fork/patches/0037-ai-page-summary-
// settings.patch); ai_panel's AddAiPanelSettings() calls
// AddAiAgentSettings(), so that Chromium's settings page needs no other
// call.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_AGENT_SETTINGS_H_
#define VIETBROWSER_BROWSER_AI_AGENT_AGENT_SETTINGS_H_

class Profile;

namespace content {
class WebUI;
class WebUIDataSource;
}  // namespace content

namespace vietbrowser::ai_agent {

// Adds to the settings page:
//   boolean  vietbrowserAiAgentShown: the feature is on and the profile is a
//            regular one (not incognito, not guest);
//   strings  vietbrowserAiAgentSetting and ...SettingDescription;
//   the handler of vietbrowserAiAgentGetEnabled (answers with the setting)
//   and vietbrowserAiAgentSetEnabled (a boolean), which sends
//   "vietbrowser-ai-agent-enabled-changed" with the setting whenever it
//   changes.
void AddAiAgentSettings(content::WebUI& web_ui,
                        content::WebUIDataSource& source,
                        Profile& profile);

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_AGENT_SETTINGS_H_

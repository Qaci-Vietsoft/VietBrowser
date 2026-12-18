// The AI extension's part of the AI page of chrome://settings
// (add-ai-side-panel, task 3.5, design D7; spec ai-side-panel, "Consent
// before page content goes to a provider"): the providers for which the user
// chose "don't ask again", each with a button that forgets the answer.
//
// The page's side is in VietBrowser's AI section of settings
// (chrome/browser/resources/settings/ai_page/vietbrowser_summary_section.ts,
// fork/patches/0037-ai-page-summary-settings.patch), which shows it above the
// page summaries' part. ai_summary's AddSummarySettings() calls
// AddAiPanelSettings(), so that Chromium's settings page needs no other call.

#ifndef VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_SETTINGS_H_
#define VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_SETTINGS_H_

#include <string>

class Profile;

namespace content {
class WebUI;
class WebUIDataSource;
}  // namespace content

namespace vietbrowser::ai_panel {

struct Provider;

// Adds to the settings page:
//   boolean  vietbrowserAiPanelEnabled: the feature is on and the profile is
//            a regular one, the profiles whose windows have the panel;
//   strings  vietbrowserAiPanelTitle, ...Description, ...Providers,
//            ...NoProviders, ...Remove and ...ForgetProvider (with the
//            provider as $1);
//   the handler of the messages vietbrowserAiPanelGetProviders (answers with
//   the list) and vietbrowserAiPanelForgetProvider (a provider's id), which
//   sends "vietbrowser-ai-panel-providers-changed" with the new list
//   whenever it changes. Each provider in a list is {id, label};
// and the agent's setting (ai_agent/agent_settings.h).
void AddAiPanelSettings(content::WebUI& web_ui,
                        content::WebUIDataSource& source,
                        Profile& profile);

// How settings show a provider: its name and its company, such as
// "Claude (Anthropic)".
std::u16string ProviderLabel(const Provider& provider);

}  // namespace vietbrowser::ai_panel

#endif  // VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_SETTINGS_H_

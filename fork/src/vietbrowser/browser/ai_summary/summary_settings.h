// The page summaries section of chrome://settings (add-ai-page-summary,
// task 3.2, design D8; spec ai-page-summary, "Shown as unavailable without a
// gateway" and "Consent per site, naming the provider").
//
// VietBrowser offers none of Google's AI features, so Chromium's AI page
// holds this section in place of its card about them
// (fork/patches/0037-ai-page-summary-settings.patch). The section says that
// summaries are unavailable, with the reason, or lists the sites where the
// user chose "Don't ask again", each with a button that removes it.

#ifndef VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_SETTINGS_H_
#define VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_SETTINGS_H_

#include <string>
#include <string_view>

class Profile;

namespace content {
class WebUI;
class WebUIDataSource;
}  // namespace content

namespace vietbrowser::ai_summary {

// Adds the section to the settings page. Call it in SettingsUI's constructor,
// after Chromium sets "showAiPage". It adds:
//   boolean  showAiPage, always true: the AI page holds this section;
//   boolean  vietbrowserSummaryAvailable;
//   strings  vietbrowserSummaryTitle, ...Description, ...Sites, ...NoSites,
//            ...Remove, ...RemoveSite (with the site as $1), and
//            ...UnavailableReason (empty while summaries are available);
//   the handler of the messages vietbrowserSummaryGetSites (answers with the
//   list) and vietbrowserSummaryRemoveSite (a site's key), which sends
//   "vietbrowser-summary-sites-changed" with the new list whenever it
//   changes. Each site in a list is {key, label}.
void AddSummarySettings(content::WebUI& web_ui,
                        content::WebUIDataSource& source,
                        Profile& profile);

// How a remembered site is shown: its host in Unicode, with "http://" in
// front when the site is not https. `site_key` is a ConsentStore key.
std::u16string SiteLabel(std::string_view site_key);

}  // namespace vietbrowser::ai_summary

#endif  // VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_SETTINGS_H_

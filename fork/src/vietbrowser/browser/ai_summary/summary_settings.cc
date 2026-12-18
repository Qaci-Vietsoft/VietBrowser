#include "vietbrowser/browser/ai_summary/summary_settings.h"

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
#include "components/url_formatter/url_formatter.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/webui/web_ui_util.h"
#include "url/gurl.h"
#include "url/url_constants.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_panel/ai_panel_settings.h"
#include "vietbrowser/browser/ai_summary/availability.h"
#include "vietbrowser/browser/ai_summary/consent_store.h"

namespace vietbrowser::ai_summary {

namespace {

// The messages of the section; the page's side is
// chrome/browser/resources/settings/ai_page/vietbrowser_summary_section.ts.
class SummarySettingsHandler : public content::WebUIMessageHandler {
 public:
  explicit SummarySettingsHandler(PrefService& prefs) : prefs_(prefs) {}
  SummarySettingsHandler(const SummarySettingsHandler&) = delete;
  SummarySettingsHandler& operator=(const SummarySettingsHandler&) = delete;
  ~SummarySettingsHandler() override = default;

  // content::WebUIMessageHandler:
  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "vietbrowserSummaryGetSites",
        base::BindRepeating(&SummarySettingsHandler::HandleGetSites,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "vietbrowserSummaryRemoveSite",
        base::BindRepeating(&SummarySettingsHandler::HandleRemoveSite,
                            base::Unretained(this)));
  }

  void OnJavascriptAllowed() override {
    registrar_.Init(&*prefs_);
    // Also when a panel remembers a site while settings are open.
    registrar_.Add(kAllowedSitesPref,
                   base::BindRepeating(&SummarySettingsHandler::OnSitesChanged,
                                       base::Unretained(this)));
  }

  void OnJavascriptDisallowed() override { registrar_.Reset(); }

 private:
  void HandleGetSites(const base::ListValue& args) {
    if (args.size() != 1) {
      return;
    }
    AllowJavascript();
    ResolveJavascriptCallback(args[0], SitesValue());
  }

  void HandleRemoveSite(const base::ListValue& args) {
    if (args.size() == 1 && args[0].is_string()) {
      ConsentStore(*prefs_).Forget(args[0].GetString());
    }
  }

  void OnSitesChanged() {
    FireWebUIListener("vietbrowser-summary-sites-changed", SitesValue());
  }

  base::ListValue SitesValue() const {
    base::ListValue sites;
    for (const std::string& key : ConsentStore(*prefs_).RememberedSites()) {
      sites.Append(
          base::DictValue().Set("key", key).Set("label", SiteLabel(key)));
    }
    return sites;
  }

  const raw_ref<PrefService> prefs_;
  PrefChangeRegistrar registrar_;
};

}  // namespace

void AddSummarySettings(content::WebUI& web_ui,
                        content::WebUIDataSource& source,
                        Profile& profile) {
  source.AddBoolean("showAiPage", true);

  const Availability availability = AvailabilityForProfile(profile);
  source.AddBoolean("vietbrowserSummaryAvailable",
                    availability == Availability::kAvailable);
  std::u16string reason;
  if (availability == Availability::kNoGateway) {
    reason = l10n_util::GetStringUTF16(
        IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_NO_SERVICE);
  } else if (availability == Availability::kNotRegularProfile) {
    reason = l10n_util::GetStringUTF16(
        IDS_VIETBROWSER_AI_SUMMARY_UNAVAILABLE_PROFILE);
  }
  source.AddString("vietbrowserSummaryUnavailableReason", reason);

  static constexpr webui::LocalizedString kStrings[] = {
      {"vietbrowserSummaryTitle", IDS_VIETBROWSER_AI_SUMMARY_SETTINGS_TITLE},
      {"vietbrowserSummaryDescription",
       IDS_VIETBROWSER_AI_SUMMARY_SETTINGS_DESCRIPTION},
      {"vietbrowserSummarySites", IDS_VIETBROWSER_AI_SUMMARY_SETTINGS_SITES},
      {"vietbrowserSummaryNoSites",
       IDS_VIETBROWSER_AI_SUMMARY_SETTINGS_NO_SITES},
      {"vietbrowserSummaryRemove", IDS_VIETBROWSER_AI_SUMMARY_SETTINGS_REMOVE},
      {"vietbrowserSummaryRemoveSite",
       IDS_VIETBROWSER_AI_SUMMARY_SETTINGS_REMOVE_SITE},
  };
  source.AddLocalizedStrings(kStrings);

  web_ui.AddMessageHandler(
      std::make_unique<SummarySettingsHandler>(*profile.GetPrefs()));

  // The AI extension's part of the same section (add-ai-side-panel).
  ai_panel::AddAiPanelSettings(web_ui, source, profile);
}

std::u16string SiteLabel(std::string_view site_key) {
  const GURL url(site_key);
  if (!url.is_valid() || !url.has_host()) {
    return base::UTF8ToUTF16(site_key);
  }
  std::u16string host = url_formatter::IDNToUnicode(url.host());
  if (url.SchemeIs(url::kHttpsScheme)) {
    return host;
  }
  return base::StrCat({base::ASCIIToUTF16(url.scheme()), u"://", host});
}

}  // namespace vietbrowser::ai_summary

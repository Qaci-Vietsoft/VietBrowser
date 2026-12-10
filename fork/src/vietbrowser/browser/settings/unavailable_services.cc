#include "vietbrowser/browser/settings/unavailable_services.h"

#include "content/public/browser/web_ui_data_source.h"
#include "ui/base/webui/web_ui_util.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/services/google_services.h"

namespace vietbrowser {

void AddUnavailableServicesStrings(content::WebUIDataSource* html_source) {
  html_source->AddBoolean("vietbrowserPhishingProtectionUnavailable",
                          !IsPhishingProtectionAvailable());
  html_source->AddBoolean("vietbrowserTranslationUnavailable",
                          !IsTranslationAvailable());
  html_source->AddBoolean("vietbrowserSyncUnavailable", !IsSyncAvailable());
  html_source->AddBoolean("vietbrowserPasswordLeakDetectionUnavailable",
                          !IsPasswordLeakDetectionAvailable());
  // Enhanced protection sends visited addresses to Google in real time, so
  // VietBrowser never offers it (add-scam-and-login-protection, design D2).
  html_source->AddBoolean("vietbrowserEnhancedProtectionUnavailable", true);

  static constexpr webui::LocalizedString kStrings[] = {
      {"vietbrowserPhishingProtectionUnavailableLabel",
       IDS_VIETBROWSER_PHISHING_PROTECTION_UNAVAILABLE},
      {"vietbrowserPhishingProtectionUnavailableReason",
       IDS_VIETBROWSER_PHISHING_PROTECTION_UNAVAILABLE_REASON},
      {"vietbrowserTranslationUnavailableLabel",
       IDS_VIETBROWSER_TRANSLATION_UNAVAILABLE},
      {"vietbrowserTranslationUnavailableReason",
       IDS_VIETBROWSER_TRANSLATION_UNAVAILABLE_REASON},
      {"vietbrowserSyncUnavailableLabel", IDS_VIETBROWSER_SYNC_UNAVAILABLE},
      {"vietbrowserSyncUnavailableReason",
       IDS_VIETBROWSER_SYNC_UNAVAILABLE_REASON},
      {"vietbrowserPasswordLeakDetectionUnavailableLabel",
       IDS_VIETBROWSER_PASSWORD_LEAK_DETECTION_UNAVAILABLE},
      {"vietbrowserPasswordLeakDetectionUnavailableReason",
       IDS_VIETBROWSER_PASSWORD_LEAK_DETECTION_UNAVAILABLE_REASON},
  };
  html_source->AddLocalizedStrings(kStrings);
}

}  // namespace vietbrowser

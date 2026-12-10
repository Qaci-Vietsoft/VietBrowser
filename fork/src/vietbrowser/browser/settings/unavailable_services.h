#ifndef VIETBROWSER_BROWSER_SETTINGS_UNAVAILABLE_SERVICES_H_
#define VIETBROWSER_BROWSER_SETTINGS_UNAVAILABLE_SERVICES_H_

namespace content {
class WebUIDataSource;
}

namespace vietbrowser {

// Adds what chrome://settings needs to show phishing protection, translation,
// sync and password breach warnings as unavailable when their service is not
// configured (design D4, tasks 3.2 and 3.7; see
// vietbrowser/browser/services/google_services.h):
//   booleans  vietbrowserPhishingProtectionUnavailable,
//             vietbrowserTranslationUnavailable, vietbrowserSyncUnavailable,
//             vietbrowserPasswordLeakDetectionUnavailable,
//             vietbrowserEnhancedProtectionUnavailable (always true);
//   strings   the same names with "Label" and "Reason" appended.
void AddUnavailableServicesStrings(content::WebUIDataSource* html_source);

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_SETTINGS_UNAVAILABLE_SERVICES_H_

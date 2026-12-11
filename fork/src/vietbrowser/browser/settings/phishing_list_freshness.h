#ifndef VIETBROWSER_BROWSER_SETTINGS_PHISHING_LIST_FRESHNESS_H_
#define VIETBROWSER_BROWSER_SETTINGS_PHISHING_LIST_FRESHNESS_H_

class PrefService;

namespace content {
class WebUIDataSource;
}

namespace vietbrowser {

// Adds what the security settings need to say that phishing protection is
// out of date, and when the lists were last updated
// (add-scam-and-login-protection, task 4.3; see
// vietbrowser/browser/safe_browsing/list_freshness.h):
//   boolean  vietbrowserPhishingListsOutOfDate, read from `local_state` when
//            the settings page opens;
//   strings  vietbrowserPhishingListsOutOfDateLabel and
//            vietbrowserPhishingListsOutOfDateReason, the reason giving the
//            time of the last update (empty while the lists are current).
void AddPhishingListFreshnessStrings(content::WebUIDataSource* html_source,
                                     const PrefService& local_state);

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_SETTINGS_PHISHING_LIST_FRESHNESS_H_

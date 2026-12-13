#include "vietbrowser/browser/settings/phishing_list_freshness.h"

#include <optional>
#include <string>

#include "base/i18n/time_formatting.h"
#include "base/time/time.h"
#include "content/public/browser/web_ui_data_source.h"
#include "ui/base/l10n/l10n_util.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/safe_browsing/list_freshness.h"

namespace vietbrowser {

void AddPhishingListFreshnessStrings(content::WebUIDataSource* html_source,
                                     const PrefService& local_state) {
  const std::optional<base::Time> last_update =
      PhishingListsOutOfDateSince(local_state, base::Time::Now());
  html_source->AddBoolean("vietbrowserPhishingListsOutOfDate",
                          last_update.has_value());
  html_source->AddLocalizedString("vietbrowserPhishingListsOutOfDateLabel",
                                  IDS_VIETBROWSER_PHISHING_LISTS_OUT_OF_DATE);
  html_source->AddString(
      "vietbrowserPhishingListsOutOfDateReason",
      last_update ? l10n_util::GetStringFUTF16(
                        IDS_VIETBROWSER_PHISHING_LISTS_OUT_OF_DATE_REASON,
                        base::TimeFormatShortDateAndTime(*last_update))
                  : std::u16string());
}

}  // namespace vietbrowser

#include "vietbrowser/common/new_tab_page.h"

namespace vietbrowser {

BASE_FEATURE(kVietBrowserNewTabPage, base::FEATURE_ENABLED_BY_DEFAULT);

bool UseVietBrowserNewTabPage() {
  return base::FeatureList::IsEnabled(kVietBrowserNewTabPage);
}

}  // namespace vietbrowser

// VietBrowser's new-tab page: its address and the feature that turns it on
// (change add-new-tab-page, design D1). Depends on //base only, so that
// Chromium's search code can use it
// (fork/patches/0022-ntp-vietbrowser-new-tab-page.patch).

#ifndef VIETBROWSER_COMMON_NEW_TAB_PAGE_H_
#define VIETBROWSER_COMMON_NEW_TAB_PAGE_H_

#include "base/feature_list.h"

namespace vietbrowser {

// On: a new tab in a regular profile opens chrome://vietbrowser-new-tab/
// instead of Chromium's new-tab page. Off (for example with
// --disable-features=VietBrowserNewTabPage) brings back Chromium's page.
BASE_DECLARE_FEATURE(kVietBrowserNewTabPage);

inline constexpr char kNewTabPageHost[] = "vietbrowser-new-tab";
inline constexpr char kNewTabPageURL[] = "chrome://vietbrowser-new-tab/";

// Whether new tabs open VietBrowser's page.
bool UseVietBrowserNewTabPage();

}  // namespace vietbrowser

#endif  // VIETBROWSER_COMMON_NEW_TAB_PAGE_H_

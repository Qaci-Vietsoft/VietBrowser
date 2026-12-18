// The Health Center's feature switch (add-health-center, design D1).

#ifndef VIETBROWSER_BROWSER_HEALTH_FEATURES_H_
#define VIETBROWSER_BROWSER_HEALTH_FEATURES_H_

#include "base/feature_list.h"

namespace vietbrowser::health {

// On by default. Off, VietBrowser has no Health button, menu item, panel or
// page, and its toolbar is Chromium's with the frame's default pins.
BASE_DECLARE_FEATURE(kVietBrowserHealthCenter);

bool IsHealthCenterEnabled();

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_FEATURES_H_

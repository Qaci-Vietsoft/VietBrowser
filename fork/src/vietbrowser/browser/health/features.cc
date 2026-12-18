#include "vietbrowser/browser/health/features.h"

namespace vietbrowser::health {

BASE_FEATURE(kVietBrowserHealthCenter, base::FEATURE_ENABLED_BY_DEFAULT);

bool IsHealthCenterEnabled() {
  return base::FeatureList::IsEnabled(kVietBrowserHealthCenter);
}

}  // namespace vietbrowser::health

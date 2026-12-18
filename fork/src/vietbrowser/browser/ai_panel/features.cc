#include "vietbrowser/browser/ai_panel/features.h"

namespace vietbrowser::ai_panel {

BASE_FEATURE(kVietBrowserAiPanel, base::FEATURE_ENABLED_BY_DEFAULT);

bool IsAiPanelEnabled() {
  return base::FeatureList::IsEnabled(kVietBrowserAiPanel);
}

}  // namespace vietbrowser::ai_panel

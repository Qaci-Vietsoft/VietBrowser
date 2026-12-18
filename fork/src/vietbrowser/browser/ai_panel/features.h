// The Tiện ích AI feature switch (add-ai-side-panel, design D9).

#ifndef VIETBROWSER_BROWSER_AI_PANEL_FEATURES_H_
#define VIETBROWSER_BROWSER_AI_PANEL_FEATURES_H_

#include "base/feature_list.h"

namespace vietbrowser::ai_panel {

// On by default. Off, VietBrowser has no Tiện ích AI button, menu item, panel
// or selection menu item, and the page summary is offered in the app menu
// and the page's context menu again (fork/patches/0036), as before this
// change. This is the change's rollback.
BASE_DECLARE_FEATURE(kVietBrowserAiPanel);

bool IsAiPanelEnabled();

}  // namespace vietbrowser::ai_panel

#endif  // VIETBROWSER_BROWSER_AI_PANEL_FEATURES_H_

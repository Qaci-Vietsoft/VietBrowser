// Where the Tiện ích AI panel's page may go (add-ai-side-panel, design D3;
// spec ai-side-panel, "Sign-in through another company" and "Other sites
// open in a tab"). Pure functions, for unit tests; the panel's navigation
// throttle and its web contents delegate apply them.

#ifndef VIETBROWSER_BROWSER_AI_PANEL_NAVIGATION_RULES_H_
#define VIETBROWSER_BROWSER_AI_PANEL_NAVIGATION_RULES_H_

#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

namespace vietbrowser::ai_panel {

struct Provider;

enum class PanelNavigation {
  // The panel's page goes there: the provider's own sites and its sign-in
  // pages, over https, and about:blank.
  kStay,
  // Another web address, or a blob: address of the provider's own sites (a
  // file the page made): it opens in a new tab and the panel stays where it
  // is.
  kOpenInTab,
  // Anything else (javascript:, data:, file:, chrome: and the like): nothing
  // happens.
  kRefuse,
};

// A navigation of the panel page's main frame to `url`, including each of
// its redirects.
PanelNavigation DecideNavigation(const Provider& provider, const GURL& url);

enum class NewWindow {
  // A pop-up window that keeps its opener: a sign-in page the provider
  // opens, or an empty pop-up it fills in itself.
  kPopup,
  // A new tab of the window.
  kTab,
};

// A new window the panel's page opens, with `disposition`, for `url` (empty
// or about:blank when the page fills it in itself).
NewWindow DecideNewWindow(const Provider& provider,
                          const GURL& url,
                          WindowOpenDisposition disposition);

}  // namespace vietbrowser::ai_panel

#endif  // VIETBROWSER_BROWSER_AI_PANEL_NAVIGATION_RULES_H_

// Where the Tiện ích AI panel's page may go (add-ai-side-panel, design D3).
// See navigation_rules.h.

#include "vietbrowser/browser/ai_panel/navigation_rules.h"

#include "url/origin.h"
#include "url/url_constants.h"
#include "vietbrowser/browser/ai_panel/provider_list.h"

namespace vietbrowser::ai_panel {

namespace {

bool IsBlank(const GURL& url) {
  return url.is_empty() || url.IsAboutBlank();
}

}  // namespace

PanelNavigation DecideNavigation(const Provider& provider, const GURL& url) {
  if (IsBlank(url) || IsProviderAddress(provider, url) ||
      IsSignInAddress(provider, url)) {
    return PanelNavigation::kStay;
  }
  if (url.SchemeIsHTTPOrHTTPS()) {
    return PanelNavigation::kOpenInTab;
  }
  if (url.SchemeIsBlob()) {
    // The origin of a blob: address is the one inside it.
    if (IsProviderAddress(provider, url::Origin::Create(url).GetURL())) {
      return PanelNavigation::kOpenInTab;
    }
  }
  return PanelNavigation::kRefuse;
}

NewWindow DecideNewWindow(const Provider& provider,
                          const GURL& url,
                          WindowOpenDisposition disposition) {
  if (disposition == WindowOpenDisposition::NEW_POPUP &&
      (IsBlank(url) || IsSignInAddress(provider, url) ||
       IsProviderAddress(provider, url))) {
    return NewWindow::kPopup;
  }
  return NewWindow::kTab;
}

}  // namespace vietbrowser::ai_panel

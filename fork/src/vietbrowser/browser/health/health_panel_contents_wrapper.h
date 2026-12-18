// The Health panel's WebContents holder (add-health-center, design D2).
//
// Chromium's generic WebUIContentsWrapperT accepts only the WebUI names
// listed in its histograms (tools/metrics/histograms), which are Chromium's
// own. This specialization gives the Health panel the same behaviour without
// a patch there: Esc closes the panel, the bubble takes the page's height,
// and the panel's controller learns its embedder, which shows and closes it.
// Include it before WebUIBubbleManager::Create<HealthPanelUI>.

#ifndef VIETBROWSER_BROWSER_HEALTH_HEALTH_PANEL_CONTENTS_WRAPPER_H_
#define VIETBROWSER_BROWSER_HEALTH_HEALTH_PANEL_CONTENTS_WRAPPER_H_

#include <string>
#include <utility>

#include "base/check.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/top_chrome/webui_contents_wrapper.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "content/public/common/referrer.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"
#include "vietbrowser/browser/health/health_ui.h"

template <>
class WebUIContentsWrapperT<vietbrowser::health::HealthPanelUI> final
    : public WebUIContentsWrapper {
 public:
  using HealthPanelUI = vietbrowser::health::HealthPanelUI;

  WebUIContentsWrapperT(const GURL& webui_url,
                        Profile* profile,
                        int task_manager_string_id)
      : WebUIContentsWrapper(webui_url,
                             profile,
                             task_manager_string_id,
                             /*webui_resizes_host=*/true,
                             /*esc_closes_ui=*/true,
                             /*supports_draggable_regions=*/false,
                             HealthPanelUI::GetWebUIName()),
        webui_url_(webui_url) {
    HealthPanelUI* const controller = GetWebUIController();
    CHECK(controller);
    controller->set_embedder(weak_ptr_factory_.GetWeakPtr());
  }

  void ReloadWebContents() override {
    web_contents()->GetController().LoadURL(webui_url_, content::Referrer(),
                                            ui::PAGE_TRANSITION_AUTO_TOPLEVEL,
                                            std::string());
    if (HealthPanelUI* const controller = GetWebUIController()) {
      controller->set_embedder(weak_ptr_factory_.GetWeakPtr());
    }
  }

  base::WeakPtr<WebUIContentsWrapper> GetWeakPtr() override {
    return weak_ptr_factory_.GetWeakPtr();
  }

 private:
  // May return null.
  HealthPanelUI* GetWebUIController() {
    content::WebUI* const webui = web_contents()->GetWebUI();
    return webui && webui->GetController()
               ? webui->GetController()->GetAs<HealthPanelUI>()
               : nullptr;
  }

  const GURL webui_url_;
  base::WeakPtrFactory<WebUIContentsWrapper> weak_ptr_factory_{this};
};

#endif  // VIETBROWSER_BROWSER_HEALTH_HEALTH_PANEL_CONTENTS_WRAPPER_H_

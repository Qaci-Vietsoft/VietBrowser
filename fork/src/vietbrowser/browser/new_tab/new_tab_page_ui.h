// VietBrowser's new-tab page, chrome://vietbrowser-new-tab/ (change
// add-new-tab-page, design D2 and D3). A plain WebUI page: its strings, the app
// list and whether search is available reach the page through loadTimeData;
// the page sends two messages back, "search" and "openIncognitoWindow".
// Registered in Chromium's WebUI config map by
// fork/patches/0022-ntp-vietbrowser-new-tab-page.patch.

#ifndef VIETBROWSER_BROWSER_NEW_TAB_NEW_TAB_PAGE_UI_H_
#define VIETBROWSER_BROWSER_NEW_TAB_NEW_TAB_PAGE_UI_H_

#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"

namespace vietbrowser {

class NewTabPageUI;

class NewTabPageUIConfig : public content::DefaultWebUIConfig<NewTabPageUI> {
 public:
  NewTabPageUIConfig();

  // content::WebUIConfig:
  bool IsWebUIEnabled(content::BrowserContext* browser_context) override;
};

class NewTabPageUI : public content::WebUIController {
 public:
  explicit NewTabPageUI(content::WebUI* web_ui);
  NewTabPageUI(const NewTabPageUI&) = delete;
  NewTabPageUI& operator=(const NewTabPageUI&) = delete;
  ~NewTabPageUI() override;

 private:
  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_NEW_TAB_NEW_TAB_PAGE_UI_H_
